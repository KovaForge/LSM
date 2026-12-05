// lsm-capture-check: connects to LSMCapture like `lsm run --independent` does (protocol 2), rebuilds
// every window from its full frames and changed regions, and after <seconds> writes each window
// as <outdir>/<wid>.ppm with its guest bounds in <outdir>/windows.tsv. Comparing those with a
// screenshot of the guest shows whether the regions rebuild the window exactly. It also prints
// what the stream carried. Stop `lsm run` first: LSMCapture serves one video connection.
//
//   lsm-capture-check 10 /tmp/check
//
// With "keys N" it measures instead: it types N keys into the focused guest window through QMP
// and prints how long each took until the window's changed pixels reached this process. It
// also times N questions on LSMCapture's input connection, which `lsm` before protocol 2 asked
// before every key and pointer move. The QMP socket is LSM's frame socket (free in independent
// mode): LSM_QMP=<path>.
//
//   lsm-capture-check keys 40
//
// With "open <bundle id>" it times opening a Mac app: from `open -b` over SSH until the first
// frame of a window the stream did not have before.
//
//   lsm-capture-check open com.apple.Calculator
#include "independent_capture.hpp"
#include "util.hpp"

#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <sstream>

using namespace lsm::lnx;

namespace {
struct Window { int x = 0, y = 0, w = 0, h = 0; };
struct Image { int w = 0, h = 0; std::vector<uint8_t> px; };

class Stream {
public:
    bool open(int port) {
        auto argv = ssh_argv(port);
        argv.push_back(R"(/usr/bin/open -g "$HOME/Library/Application Support/LSM/LSMCapture.app"; )"
                       R"(exec /usr/bin/nc -U "$HOME/Library/Caches/LSM/capture/socket")");
        if (!spawn(argv, proc_)) return false;
        const char* proto = std::getenv("LSM_PROTO");   // 1: measure what older LSM got
        const std::string hello = std::string("VIDEO ") + (proto ? proto : "2") + "\n";
        return ::write(proc_.in_w, hello.data(), hello.size()) == ssize_t(hello.size());
    }
    bool line(std::string& out, int64_t deadline) {
        for (;;) {
            if (auto end = buf_.find('\n', off_); end != std::string::npos) {
                out.assign(buf_, off_, end - off_);
                off_ = end + 1;
                bytes_ += out.size() + 1;
                return true;
            }
            if (!fill(deadline)) return false;
        }
    }
    bool payload(std::string& out, size_t size, int64_t deadline) {
        while (buf_.size() - off_ < size)
            if (!fill(deadline)) return false;
        out.assign(buf_, off_, size);
        off_ += size;
        bytes_ += size;
        return true;
    }
    size_t bytes() const { return bytes_; }
    ~Stream() { kill_proc(proc_); }

private:
    bool fill(int64_t deadline) {
        if (off_ > 1 << 20) { buf_.erase(0, off_); off_ = 0; }
        while (now_ms() < deadline) {
            int n = read_some(proc_, buf_, 50);
            if (n != 0) return n > 0;
        }
        return false;
    }
    Proc proc_;
    std::string buf_;
    size_t off_ = 0, bytes_ = 0;
};

void write_ppm(const std::string& path, const Image& img) {
    std::ofstream f(path, std::ios::binary);
    f << "P6\n" << img.w << " " << img.h << "\n255\n";
    for (size_t i = 0; i < img.px.size(); i += 4) f.put(char(img.px[i + 2])).put(char(img.px[i + 1])).put(char(img.px[i]));
}
} // namespace

int keys(int n);
int open_app(const std::string& bundle);

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "keys") return keys(std::atoi(argv[2]));
    if (argc == 3 && std::string(argv[1]) == "open") return open_app(argv[2]);
    if (argc != 3) { std::cerr << "usage: lsm-capture-check <seconds> <outdir>\n"; return 2; }
    const int64_t seconds = std::atoll(argv[1]);
    const std::string dir = argv[2];
    std::filesystem::create_directories(dir);
    Stream s;
    std::string line;
    const int64_t t0 = now_ms(), end = t0 + seconds * 1000;
    if (!s.open(2222) || !s.line(line, t0 + 10000) || line != "H 1") { std::cerr << "no LSMCapture: " << line << "\n"; return 1; }
    std::map<uint32_t, Window> windows;
    std::map<uint32_t, Image> images;
    size_t full = 0, partial = 0, regions = 0, area = 0, unknown_base = 0, focus_lines = 0;
    std::string bytes;
    while (now_ms() < end && s.line(line, end)) {
        if (line.starts_with("W ")) {
            windows.clear();
            std::stringstream list(line.substr(2));
            for (std::string item; std::getline(list, item, ';');) {
                std::vector<std::string> f;
                std::stringstream fields(item);
                for (std::string part; std::getline(fields, part, '|');) f.push_back(part);
                if (f.size() >= 7) windows[std::stoul(f[0])] = {std::stoi(f[3]), std::stoi(f[4]), std::stoi(f[5]), std::stoi(f[6])};
            }
        } else if (line.starts_with("P ")) {
            ++focus_lines;
        } else if (line.starts_with("F ")) {
            CaptureFrame frame;
            std::vector<uint8_t> px;
            if (!frame.parse(line) || !s.payload(bytes, frame.size, end + 5000) || !frame.decode(bytes, px)) { std::cerr << "bad F\n"; return 1; }
            images[frame.wid] = {frame.w, frame.h, std::move(px)};
            ++full;
        } else if (line.starts_with("R ")) {
            RegionFrame frame;
            if (!frame.parse(line)) { std::cerr << "bad R: " << line << "\n"; return 1; }
            auto it = images.find(frame.wid);
            const bool base = it != images.end() && it->second.w == frame.w && it->second.h == frame.h;
            if (!base) ++unknown_base;
            for (int i = 0; i < frame.count; ++i) {
                CaptureRegion r;
                std::vector<uint8_t> px;
                if (!s.line(line, end + 5000) || !r.parse(line, frame.w, frame.h) || !s.payload(bytes, r.size, end + 5000)) {
                    std::cerr << "bad region: " << line << "\n";
                    return 1;
                }
                px.resize(size_t(r.w) * r.h * 4);
                if (!r.decode(bytes, px.data())) { std::cerr << "bad region data\n"; return 1; }
                if (base)
                    for (int y = 0; y < r.h; ++y)
                        std::memcpy(&it->second.px[(size_t(r.y + y) * frame.w + r.x) * 4], &px[size_t(y) * r.w * 4], size_t(r.w) * 4);
                ++regions;
                area += size_t(r.w) * r.h;
            }
            ++partial;
        }
    }
    const double secs = (now_ms() - t0) / 1000.0;
    std::ofstream tsv(dir + "/windows.tsv");
    for (auto& [wid, img] : images) {
        write_ppm(dir + "/" + std::to_string(wid) + ".ppm", img);
        if (auto w = windows.find(wid); w != windows.end())
            tsv << wid << "\t" << w->second.x << "\t" << w->second.y << "\t" << w->second.w << "\t" << w->second.h << "\t"
                << img.w << "\t" << img.h << "\n";
    }
    std::printf("%.1f s: %.2f MiB (%.2f MiB/s), %zu full frames, %zu region frames with %zu regions "
                "(%.0f px each), %zu without a base, %zu focus lines\n",
                secs, s.bytes() / 1048576.0, s.bytes() / 1048576.0 / secs, full, partial, regions,
                regions ? double(area) / regions : 0.0, unknown_base, focus_lines);
}

#include "qmp.hpp"

namespace {
std::string key_events(const char* code) {
    return std::string("{\"execute\":\"input-send-event\",\"arguments\":{\"events\":[") +
           "{\"type\":\"key\",\"data\":{\"down\":true,\"key\":{\"type\":\"qcode\",\"data\":\"" + code + "\"}}}," +
           "{\"type\":\"key\",\"data\":{\"down\":false,\"key\":{\"type\":\"qcode\",\"data\":\"" + code + "\"}}}]}}";
}
void stats(const char* what, std::vector<double> v) {
    if (v.empty()) { std::printf("%s: no samples\n", what); return; }
    std::sort(v.begin(), v.end());
    auto at = [&](double q) { return v[std::min(v.size() - 1, size_t(q * v.size()))]; };
    std::printf("%s: n=%zu p50 %.1f ms, p90 %.1f ms, max %.1f ms\n", what, v.size(), at(0.5), at(0.9), v.back());
}
} // namespace

int keys(int n) {
    const char* env_qmp = std::getenv("LSM_QMP");
    QmpSession qmp(env_qmp ? env_qmp : "/tmp/lsm-1000/lsm/wsm-default-cap.sock", "");
    Stream s;
    std::string line, bytes;
    if (!s.open(2222) || !s.line(line, now_ms() + 10000) || line != "H 1") { std::cerr << "no LSMCapture\n"; return 1; }
    // Let the first frames and the scene arrive.
    uint32_t focus = 0;
    for (int64_t until = now_ms() + 1500; now_ms() < until && s.line(line, until);) {
        if (line.starts_with("P ")) focus = std::stoul(line.substr(2));
        else if (line.starts_with("F ")) { CaptureFrame f; if (f.parse(line)) s.payload(bytes, f.size, until + 2000); }
        else if (line.starts_with("R ")) {
            RegionFrame f;
            if (!f.parse(line)) return 1;
            for (int i = 0; i < f.count; ++i) { CaptureRegion r; s.line(line, until + 2000); r.parse(line, 4096, 4096); s.payload(bytes, r.size, until + 2000); }
        }
    }
    if (const char* wid = std::getenv("LSM_WID")) focus = std::stoul(wid);   // protocol 1 has no focus lines
    if (!focus) { std::cerr << "no focused window in macOS\n"; return 1; }
    std::vector<double> typed;
    const char* letters[] = {"a", "s", "d", "f"};
    for (int i = 0; i < n; ++i) {
        std::string reply;
        const int64_t t0 = now_ms();
        const auto start = std::chrono::steady_clock::now();
        qmp.execute(key_events(letters[i % 4]), reply, 1000);
        bool seen = false;
        while (!seen && s.line(line, t0 + 2000)) {
            if (line.starts_with("F ")) {
                CaptureFrame f;
                if (!f.parse(line) || !s.payload(bytes, f.size, t0 + 3000)) return 1;
                seen = f.wid == focus;
            } else if (line.starts_with("R ")) {
                RegionFrame f;
                if (!f.parse(line)) return 1;
                for (int k = 0; k < f.count; ++k) {
                    CaptureRegion r;
                    if (!s.line(line, t0 + 3000) || !r.parse(line, f.w, f.h) || !s.payload(bytes, r.size, t0 + 3000)) return 1;
                }
                seen = f.wid == focus;
            }
        }
        if (seen) typed.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        // Let the caret settle so the next key's change is the key's own.
        for (int64_t until = now_ms() + 250; now_ms() < until && s.line(line, until);) {
            if (line.starts_with("F ")) { CaptureFrame f; if (f.parse(line)) s.payload(bytes, f.size, until + 2000); }
            else if (line.starts_with("R ")) {
                RegionFrame f;
                if (!f.parse(line)) return 1;
                for (int k = 0; k < f.count; ++k) { CaptureRegion r; s.line(line, until + 2000); r.parse(line, f.w, f.h); s.payload(bytes, r.size, until + 2000); }
            }
        }
    }
    for (int i = 0; i < n; ++i) { std::string reply; qmp.execute(key_events("backspace"), reply, 1000); sleep_ms(15); }
    stats("key to changed pixels on Linux", typed);

    // The question protocol 1 asked before every key: "key <wid>" on the input connection.
    Proc relay;
    auto argv = ssh_argv(2222);
    argv.push_back(R"(exec /usr/bin/nc -U "$HOME/Library/Caches/LSM/capture/socket")");
    if (!spawn(argv, relay)) return 1;
    const std::string hello = "INPUT 1\n";
    if (::write(relay.in_w, hello.data(), hello.size()) < 0) return 1;
    std::string buf;
    auto answer = [&](int64_t deadline) {
        for (;;) {
            if (auto nl = buf.find('\n'); nl != std::string::npos) { std::string a = buf.substr(0, nl); buf.erase(0, nl + 1); return a; }
            if (now_ms() > deadline || read_some(relay, buf, 50) < 0) return std::string();
        }
    };
    if (answer(now_ms() + 5000) != "H 1") { std::cerr << "no input connection\n"; return 1; }
    std::vector<double> asked;
    for (int i = 0; i < n; ++i) {
        const std::string q = "key " + std::to_string(focus) + "\n";
        const auto start = std::chrono::steady_clock::now();
        if (::write(relay.in_w, q.data(), q.size()) < 0) break;
        if (answer(now_ms() + 2000).empty()) break;
        asked.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        sleep_ms(20);
    }
    kill_proc(relay);
    stats("question to LSMCapture before each key (protocol 1 only)", asked);
    return 0;
}

int open_app(const std::string& bundle) {
    Stream s;
    std::string line, bytes;
    if (!s.open(2222) || !s.line(line, now_ms() + 10000) || line != "H 1") { std::cerr << "no LSMCapture\n"; return 1; }
    std::set<uint32_t> known;
    auto skip_frame = [&](int64_t deadline, uint32_t& wid) {
        wid = 0;
        if (line.starts_with("F ")) {
            CaptureFrame f;
            if (!f.parse(line) || !s.payload(bytes, f.size, deadline)) return false;
            wid = f.wid;
        } else if (line.starts_with("R ")) {
            RegionFrame f;
            if (!f.parse(line)) return false;
            for (int k = 0; k < f.count; ++k) {
                CaptureRegion r;
                if (!s.line(line, deadline) || !r.parse(line, f.w, f.h) || !s.payload(bytes, r.size, deadline)) return false;
            }
            wid = f.wid;
        }
        return true;
    };
    for (int64_t until = now_ms() + 1500; now_ms() < until && s.line(line, until);) {
        uint32_t wid;
        if (!skip_frame(until + 2000, wid)) return 1;
        if (wid) known.insert(wid);
    }
    const auto start = std::chrono::steady_clock::now();
    auto ms = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); };
    auto argv = ssh_argv(2222);
    argv.push_back("open -b " + bundle);
    Proc p;
    if (!spawn(argv, p)) return 1;
    double listed = 0;
    for (int64_t end = now_ms() + 30000; s.line(line, end);) {
        if (line.starts_with("W ") && !listed) {
            std::stringstream list(line.substr(2));
            for (std::string item; std::getline(list, item, ';');)
                if (!known.contains(std::stoul(item.substr(0, item.find('|')))) && !listed) listed = ms();
            continue;
        }
        uint32_t wid;
        if (!skip_frame(end, wid)) return 1;
        if (wid && !known.contains(wid)) {
            std::printf("open -b %s: window listed after %.0f ms, first frame after %.0f ms (ssh returned: %s)\n",
                        bundle.c_str(), listed, ms(), alive(p) ? "no" : "yes");
            return 0;
        }
    }
    std::cerr << "no new window\n";
    return 1;
}
