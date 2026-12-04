#include "setup_status.hpp"
#include "util.hpp"

#include <signal.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <cerrno>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;

namespace lsm::lnx {

const std::vector<SetupStep>& setup_steps() {
    static const std::vector<SetupStep> s = {
        {"download", "Download macOS", "The offline installer from Apple, about 19.7 GB. A stopped download continues where it stopped."},
        {"start-installer", "Start the installer", "macOS's installer starts in the background, and LSM opens its Terminal."},
        {"prepare-disk", "Prepare the disk", "The virtual disk is formatted for macOS."},
        {"copy-installer", "Copy the installer", "The installer is copied onto the disk. This takes a few minutes."},
        {"install", "Install macOS", "macOS installs and restarts a few times. Your PC stays usable."},
        {"configure", "Set up macOS for LSM", "LSM adds its account, its SSH key and automatic sign-in."},
        {"sign-in", "First sign-in", "macOS starts and signs in for the first time."},
        {"finish", "Finish", "LSM hides macOS's own screen. From now on you only see app windows."},
    };
    return s;
}

int setup_step_index(const std::string& id) {
    const auto& s = setup_steps();
    for (size_t i = 0; i < s.size(); ++i)
        if (id == s[i].id) return static_cast<int>(i);
    return -1;
}

std::string setup_status_path() { return lsm_root() + "/setup-status"; }

namespace {

// One line per value, so a newline in a message can't start another key.
std::string one_line(std::string s) {
    for (char& c : s) if (c == '\n' || c == '\r') c = ' ';
    return s;
}

} // namespace

std::string format_setup_status(const SetupStatus& s) {
    std::ostringstream o;
    o << "state=" << one_line(s.state) << "\n"
      << "step=" << (s.step >= 0 && s.step < static_cast<int>(setup_steps().size()) ? setup_steps()[s.step].id : "") << "\n"
      << "pct=" << s.pct << "\n"
      << "done_bytes=" << s.done_bytes << "\n"
      << "total_bytes=" << s.total_bytes << "\n"
      << "detail=" << one_line(s.detail) << "\n"
      << "error=" << one_line(s.error) << "\n"
      << "pid=" << s.pid << "\n"
      << "started_ms=" << s.started_ms << "\n"
      << "updated_ms=" << s.updated_ms << "\n"
      << "vm_dir=" << one_line(s.vm_dir) << "\n"
      << "download_dir=" << one_line(s.download_dir) << "\n";
    return o.str();
}

bool parse_setup_status(const std::string& text, SetupStatus& s) {
    s = SetupStatus{};
    std::istringstream in(text);
    std::string line;
    bool any = false;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        any = true;
        if (k == "state") s.state = v;
        else if (k == "step") s.step = std::max(0, setup_step_index(v));
        else if (k == "pct") s.pct = std::atoi(v.c_str());
        else if (k == "done_bytes") s.done_bytes = std::atoll(v.c_str());
        else if (k == "total_bytes") s.total_bytes = std::atoll(v.c_str());
        else if (k == "detail") s.detail = v;
        else if (k == "error") s.error = v;
        else if (k == "pid") s.pid = std::atoi(v.c_str());
        else if (k == "started_ms") s.started_ms = std::atoll(v.c_str());
        else if (k == "updated_ms") s.updated_ms = std::atoll(v.c_str());
        else if (k == "vm_dir") s.vm_dir = v;
        else if (k == "download_dir") s.download_dir = v;
    }
    return any && !s.state.empty();
}

bool write_setup_status(const SetupStatus& s) {
    std::error_code ec;
    fs::create_directories(lsm_root(), ec);
    const std::string p = setup_status_path(), tmp = p + ".tmp" + std::to_string(getpid());
    if (!write_file(tmp, format_setup_status(s))) return false;
    if (std::rename(tmp.c_str(), p.c_str()) != 0) { std::remove(tmp.c_str()); return false; }
    return true;
}

bool read_setup_status(SetupStatus& s) { return parse_setup_status(read_file(setup_status_path()), s); }

bool setup_alive(const SetupStatus& s) {
    if (s.state != "running" || s.pid <= 0) return false;
    if (kill(s.pid, 0) != 0 && errno == ESRCH) return false;
    // A reused pid: the process must be an lsm whose command line is a setup.
    std::string cmd = read_file("/proc/" + std::to_string(s.pid) + "/cmdline");
    for (char& c : cmd) if (c == '\0') c = ' ';
    return cmd.find(" setup") != std::string::npos;
}

bool parse_download_progress(const std::string& line, int& pct, int64_t& total_bytes) {
    // reims-ctl: "<step>: <pct>% of <size>" where size is "<n> MB" or "<n.n> GB"; the step
    // names a download ("downloading ...").
    if (line.find("ownloading") == std::string::npos) return false;
    const auto p = line.find('%');
    if (p == std::string::npos || p == 0) return false;
    size_t b = p;
    while (b > 0 && std::isdigit(static_cast<unsigned char>(line[b - 1]))) --b;
    if (b == p) return false;
    pct = std::min(100, std::atoi(line.c_str() + b));
    total_bytes = 0;
    const auto of = line.find(" of ", p);
    if (of != std::string::npos) {
        char* end = nullptr;
        const double n = std::strtod(line.c_str() + of + 4, &end);
        std::string unit;
        while (end && *end == ' ') ++end;
        while (end && std::isalpha(static_cast<unsigned char>(*end))) unit += *end++;
        if (unit == "GB") total_bytes = static_cast<int64_t>(std::llround(n * 1e9));
        else if (unit == "MB") total_bytes = static_cast<int64_t>(std::llround(n * 1e6));
    }
    return true;
}

std::string reims_installers_dir() {
    const char* x = std::getenv("XDG_DATA_HOME");
    const std::string base = (x && *x) ? x : std::string(std::getenv("HOME") ? std::getenv("HOME") : "") + "/.local/share";
    return base + "/reims-ctl/installers";
}

int64_t free_bytes(const std::string& path) {
    fs::path p = path;
    std::error_code ec;
    while (!p.empty() && !fs::exists(p, ec)) {
        if (p == p.parent_path()) break;
        p = p.parent_path();
    }
    struct statvfs v{};
    if (p.empty() || statvfs(p.c_str(), &v) != 0) return -1;
    return static_cast<int64_t>(v.f_bavail) * static_cast<int64_t>(v.f_frsize);
}

int64_t downloaded_bytes() {
    int64_t n = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(reims_installers_dir(), ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) n += static_cast<int64_t>(it->file_size(ec));
    return n;
}

std::string space_problem(const std::string& vm_dir) {
    if (!env("SKIP_SPACE_CHECK").empty()) return {};   // $LSM_SKIP_SPACE_CHECK: the user knows better
    auto dev = [](std::string p) -> int64_t {
        std::error_code ec;
        fs::path q = p;
        while (!q.empty() && !fs::exists(q, ec) && q != q.parent_path()) q = q.parent_path();
        struct stat st{};
        return ::stat(q.c_str(), &st) == 0 ? static_cast<int64_t>(st.st_dev) : -1;
    };
    const std::string dl = reims_installers_dir();
    const int64_t need_dl = std::max<int64_t>(0, kDownloadBytes - downloaded_bytes());
    const int64_t free_vm = free_bytes(vm_dir), free_dl = free_bytes(dl);
    if (free_vm < 0 || free_dl < 0) return {};   // unknown: let setup try
    if (dev(vm_dir) == dev(dl)) {
        if (free_vm < need_dl + kDiskBytes)
            return "macOS needs about " + human_bytes(need_dl + kDiskBytes) + " free in " + vm_dir + ", and there are " +
                   human_bytes(free_vm) + ".";
        return {};
    }
    if (free_dl < need_dl)
        return "The download needs about " + human_bytes(need_dl) + " free in " + dl + ", and there are " + human_bytes(free_dl) + ".";
    if (free_vm < kDiskBytes)
        return "macOS needs about " + human_bytes(kDiskBytes) + " free in " + vm_dir + ", and there are " + human_bytes(free_vm) + ".";
    return {};
}

std::string human_bytes(int64_t b) {
    char buf[32];
    if (b < 0) return "unknown";
    if (b < 1'000'000'000) std::snprintf(buf, sizeof buf, "%lld MB", static_cast<long long>((b + 999'999) / 1'000'000));
    else std::snprintf(buf, sizeof buf, "%.1f GB", static_cast<double>(b) / 1e9);
    return buf;
}

} // namespace lsm::lnx
