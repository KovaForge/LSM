#include "streamer.hpp"
#include "qmp.hpp"

#include <algorithm>
#include <memory>
#include <set>
#include <sstream>
#include <utility>

namespace lsm::lnx {
namespace {
constexpr char kDisconnected[] = "\x01";

std::string key_event(const std::string& code, bool down) {
    return std::string("{\"type\":\"key\",\"data\":{\"down\":") + (down ? "true" : "false") +
           ",\"key\":{\"type\":\"qcode\",\"data\":\"" + code + "\"}}}";
}

std::string button_event(const std::string& button, bool down) {
    return std::string("{\"type\":\"btn\",\"data\":{\"down\":") + (down ? "true" : "false") +
           ",\"button\":\"" + button + "\"}}";
}
constexpr const char* kButtons[] = {"left", "right", "middle"};
}

std::string Streamer::capture_error() const {
    std::lock_guard lock(mu_);
    return capture_error_;
}

void Streamer::capture_status(const std::string& message, bool rejected) {
    {
        std::lock_guard lock(mu_);
        if (rejected) capture_error_ = message;
        else if (watching()) capture_error_.clear();
        if (capture_status_ == message) return;
        capture_status_ = message;
    }
    log_line("capture", message);
}

void Streamer::independent_watch() {
    capture_status("connecting to LSMCapture in macOS");
    while (running()) {
        CaptureConnection video;
        std::string line, error;
        bool rejected = false;
        if (video.connect(ssh_port_, true) && video.line(line, running_, 5000, 4096) && line == "H 1") {
            watching_.store(true);
            capture_status("independent window capture connected");
            after_connect();
            while (running() && video.line(line, running_, 5000, 2'000'000)) {
                if (line == "K") continue;
                if (line.starts_with("S ")) {
                    int w = 0, h = 0;
                    std::istringstream dims(line.substr(2));
                    if (dims >> w >> h && w > 1 && h > 1) {
                        std::lock_guard lock(mu_);
                        screen_w_ = w;
                        screen_h_ = h;
                    }
                } else if (line.starts_with("W ")) {
                    apply_window_list(line.substr(2));
                } else if (line.starts_with("C ")) {
                    auto clip = b64_decode(line.substr(2));
                    {
                        std::lock_guard lock(clip_mu_);
                        if (clip == last_clip_) continue;
                        last_clip_ = clip;
                    }
                    out_.guest_clipboard(clip);
                } else if (line.starts_with("D ")) {
                    log_line("capture", line.substr(2));
                } else if (line.starts_with("F ")) {
                    CaptureFrame header;
                    std::string bytes;
                    std::vector<uint8_t> pixels;
                    if (!header.parse(line) || !video.payload(bytes, header.size, running_, 5000) ||
                        !header.decode(bytes, pixels)) {
                        error = "invalid independent frame; reconnecting";
                        break;
                    }
                    Win window;
                    if (!lookup(header.wid, window) || !window.presented()) continue;
                    {
                        std::lock_guard lock(mu_);
                        ++wins_.at(header.wid).captured_frames;
                    }
                    if (window.normal()) {
                        std::lock_guard lock(frame_mu_);
                        frames_[header.wid] = {header.w, header.h, pixels};
                    }
                    out_.present(header.wid, header.w, header.h, std::move(pixels));
                } else {
                    error = line.starts_with("E ") ? line.substr(2) : "invalid capture message; reconnecting";
                    break;
                }
            }
            watching_.store(false);
            apply_window_list(kDisconnected);
        } else if (line.starts_with("E ")) {
            rejected = true;
            error = line.substr(2);
        }
        if (running()) {
            capture_status(error.empty() ? "LSMCapture is unavailable; retrying independent capture" : error, rejected);
            for (int i = 0; i < 15 && running(); ++i) sleep_ms(100);
        }
    }
}

void Streamer::resize_window(uint32_t wid, int w, int h) {
    if (mode_ != CaptureMode::Independent || !watching() || w <= 0 || h <= 0) return;
    Win window;
    if (lookup(wid, window) && window.normal()) target_input({Input::Resize, wid, w, h});
}

void Streamer::target_input(Input input) {
    {
        std::lock_guard lock(in_mu_);
        if (input.kind == Input::Resize)
            std::erase_if(target_q_, [&](const Input& queued) { return queued.kind == Input::Resize && queued.wid == input.wid; });
        if (input.kind == Input::Move && !target_q_.empty() && target_q_.back().kind == Input::Move)
            target_q_.back() = std::move(input);
        else
            target_q_.push_back(std::move(input));
    }
    in_cv_.notify_one();
}

void Streamer::independent_input() {
    QmpSession qmp(qmp_socket(vm_, "in"), vm_dir_ + "/qmp.sock");
    std::unique_ptr<CaptureConnection> relay;
    std::set<std::string> keys;
    std::set<int> buttons;

    auto send = [&](const std::string& events) {
        std::string reply;
        return qmp.execute("{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[" + events + "]}}", reply, 1000)
               && reply.find("\"return\"") != std::string::npos;
    };
    auto release = [&] {
        std::string events;
        auto add = [&](const std::string& e) { if (!events.empty()) events += ','; events += e; };
        for (const auto& code : keys) add(key_event(code, false));
        for (int button : buttons) add(button_event(kButtons[button], false));
        if (events.empty() || send(events)) {
            keys.clear();
            buttons.clear();
        }
    };
    auto request = [&](const std::string& command) {
        std::string reply;
        if (!watching()) { relay.reset(); return reply; }
        if (!relay) {
            relay = std::make_unique<CaptureConnection>();
            if (!relay->connect(ssh_port_, false) || !relay->line(reply, running_, 1500, 128) || reply != "H 1") {
                relay.reset();
                return std::string();
            }
        }
        if (!relay->send(command) || !relay->line(reply, running_, 750, 128)) {
            relay.reset();
            return std::string();
        }
        return reply;
    };

    while (running()) {
        Input event{Input::Release};
        {
            std::unique_lock lock(in_mu_);
            in_cv_.wait_for(lock, std::chrono::milliseconds(200), [&] { return !target_q_.empty() || !running(); });
            if (!running()) break;
            if (target_q_.empty()) {
                if (!watching()) { lock.unlock(); relay.reset(); release(); }
                continue;
            }
            event = std::move(target_q_.front());
            target_q_.pop_front();
        }
        const auto id = std::to_string(event.wid);
        auto authorize = [&](const std::string& operation) { return request(operation + " " + id) == "OK"; };
        if (event.kind == Input::Release) { release(); continue; }
        if (event.kind == Input::Resize) {
            request("resize " + id + " " + std::to_string(event.x) + " " + std::to_string(event.y));
            continue;
        }
        if (event.kind == Input::Focus) { authorize("focus"); continue; }
        if (event.kind == Input::Close) {
            Win window;
            if (!authorize("close") && lookup(event.wid, window) && window.kind == WindowKind::Dialog && authorize("key"))
                send(key_event("esc", true) + "," + key_event("esc", false));
            continue;
        }
        if (event.kind == Input::Dismiss) {
            if (authorize("dismiss")) send(key_event("esc", true) + "," + key_event("esc", false));
            continue;
        }
        if (event.kind == Input::Key) {
            if (event.down) {
                if (authorize("key") && send(key_event(event.code, true))) keys.insert(event.code);
            } else if (keys.contains(event.code) && send(key_event(event.code, false))) {
                keys.erase(event.code);
            }
            continue;
        }
        if (event.button < 0 || event.button > 2) continue;
        if (event.kind == Input::Button && !event.down && !buttons.contains(event.button)) continue;

        int gx = 0, gy = 0;
        auto point = [&] {
            std::istringstream answer(request("point " + id + " " + std::to_string(event.x) + " " + std::to_string(event.y)));
            std::string ok;
            return (answer >> ok >> gx >> gy) && ok == "OK";
        };
        bool verified = point();
        if (!verified && event.kind == Input::Button && event.down) {
            authorize("focus");
            for (int i = 0; i < 2 && !verified && watching(); ++i) {
                sleep_ms(25);
                verified = point();
            }
        }
        auto events = verified ? absolute_events(gx, gy) : std::string();
        if (event.kind == Input::Button) {
            if (event.down && events.empty()) continue;
            if (!events.empty()) events += ',';
            events += button_event(kButtons[event.button], event.down);
            if (send(events)) {
                if (event.down) buttons.insert(event.button);
                else buttons.erase(event.button);
            }
        } else if (!events.empty()) {
            if (event.kind == Input::Wheel)
                for (int i = 0; i < event.count; ++i)
                    events += "," + button_event(event.code, true) + "," + button_event(event.code, false);
            send(events);
        }
    }
    release();
}

} // namespace lsm::lnx
