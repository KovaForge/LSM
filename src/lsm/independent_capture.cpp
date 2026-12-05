#include "independent_capture.hpp"
#include "provision.hpp"

#include <unistd.h>

#include <cerrno>

namespace lsm::lnx {
namespace {
constexpr char kHelper[] = R"("$HOME/Library/Application Support/LSM/LSMCapture.app")";
constexpr char kSocket[] = R"("$HOME/Library/Caches/LSM/capture/socket")";
}

bool CaptureConnection::connect(int port, bool video, int version) {
    auto command = ssh_argv(port);
    std::string remote;
    if (video) {
        remote = std::string("test -x ") + kHelper + R"(/Contents/MacOS/LSMCapture || { echo 'E run lsm capture-setup first'; exit 1; }; )" +
            "/usr/bin/open -g " + kHelper + R"( >/dev/null 2>&1 || { echo 'E could not open LSMCapture in the macOS login session'; exit 1; }; )";
    }
    command.push_back(remote + "exec /usr/bin/nc -U " + kSocket);
    return spawn(command, proc_) && send(video ? "VIDEO " + std::to_string(version) : "INPUT 1");
}

bool CaptureConnection::send(const std::string& line) {
    const std::string bytes = line + "\n";
    size_t pos = 0;
    while (pos < bytes.size()) {
        const auto n = ::write(proc_.in_w, bytes.data() + pos, bytes.size() - pos);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        pos += static_cast<size_t>(n);
    }
    return true;
}

bool CaptureConnection::fill(const std::atomic<bool>& running, int64_t deadline) {
    compact();
    while (running.load() && now_ms() < deadline) {
        const int n = read_some(proc_, buffer_, 100);
        if (n != 0) return n > 0;
    }
    return false;
}

void CaptureConnection::compact() {
    if (offset_ && (offset_ == buffer_.size() || offset_ >= 65536)) {
        buffer_.erase(0, offset_);
        offset_ = 0;
    }
}

bool CaptureConnection::line(std::string& out, const std::atomic<bool>& running, int timeout, size_t max_size) {
    const auto deadline = now_ms() + timeout;
    for (;;) {
        const auto end = buffer_.find('\n', offset_);
        if (end != std::string::npos) {
            if (end - offset_ > max_size) return false;
            out.assign(buffer_, offset_, end - offset_);
            offset_ = end + 1;
            return true;
        }
        if (buffer_.size() - offset_ > max_size || !fill(running, deadline)) return false;
    }
}

bool CaptureConnection::payload(std::string& out, size_t size, const std::atomic<bool>& running, int timeout) {
    const auto deadline = now_ms() + timeout;
    while (buffer_.size() - offset_ < size)
        if (!fill(running, deadline)) return false;
    out.assign(buffer_, offset_, size);
    offset_ += size;
    compact();
    return true;
}

int install_capture_helper(int port) {
    const auto ssh = ssh_argv(port);
    auto command = ssh;
    command.push_back("mktemp -d /tmp/lsm-capture.XXXXXXXX");
    std::string temp;
    if (run(command, &temp, 15000) != 0) {
        log_line("capture", "could not connect to macOS over SSH");
        return 1;
    }
    while (!temp.empty() && (temp.back() == '\n' || temp.back() == '\r')) temp.pop_back();
    if (temp.rfind("/tmp/lsm-capture.", 0) != 0 ||
        temp.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-./") != std::string::npos) {
        log_line("capture", "macOS did not return a build directory");
        return 1;
    }
    auto scp = scp_argv(port);
    scp.insert(scp.end(), {"-r", guest_scripts_dir() + "/capture", "wsm@127.0.0.1:" + temp + "/"});
    int result = run(scp, nullptr, 30000);
    if (result == 0) {
        command = ssh;
        auto identity = env("CAPTURE_SIGN_IDENTITY");
        command.push_back("cd " + sh_quote(temp + "/capture") + " && /bin/sh ./install.sh " + sh_quote(identity));
        result = run(command, nullptr, 240000, [](const std::string& line) { log_line("capture", line); });
    }
    command = ssh;
    command.push_back("rm -rf -- " + sh_quote(temp));
    run(command, nullptr, 15000);
    return result == 0 ? 0 : 1;
}

} // namespace lsm::lnx
