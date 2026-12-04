#include "library.hpp"

#include "qmp.hpp"
#include "util.hpp"

#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <regex>
#include <set>
#include <sstream>

namespace lsm::lnx {

namespace fs = std::filesystem;

bool valid_bundle_id(const std::string& id) {
    bool ok = !id.empty() && id.size() <= 255 && id[0] != '.';
    for (char c : id) ok &= std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_';
    return ok;
}

std::string icon_file(const std::string& id) { return lsm_root() + "/icons/" + id + ".png"; }

static std::string catalog_file() { return lsm_root() + "/apps.tsv"; }

static std::vector<std::string> split_tabs(const std::string& line) {
    std::vector<std::string> f;
    std::istringstream in(line);
    for (std::string part; std::getline(in, part, '\t');) f.push_back(part);
    if (!line.empty() && line.back() == '\t') f.emplace_back();
    return f;
}

static bool one_line(const std::string& s) {
    return std::none_of(s.begin(), s.end(), [](char c) { return c == '\t' || c == '\n' || c == '\r'; });
}

// "id\tname\tversion\tpath\tsystem\tcategory", one app per line.
std::vector<MacApp> load_catalog() {
    std::vector<MacApp> apps;
    std::istringstream in(read_file(catalog_file()));
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        auto f = split_tabs(line);
        if (f.size() < 5 || !valid_bundle_id(f[0])) continue;
        apps.push_back({f[0], f[1], f[2], f[3], f.size() > 5 ? f[5] : "", f[4] == "1"});
    }
    return apps;
}

bool save_catalog(const std::vector<MacApp>& apps) {
    std::string out = "# LSM's list of the Mac apps in the runtime (lsm apps --refresh rewrites it)\n";
    for (auto& a : apps) {
        if (!valid_bundle_id(a.id) || !one_line(a.name + a.version + a.path + a.category)) continue;
        out += a.id + "\t" + a.name + "\t" + a.version + "\t" + a.path + "\t" + (a.system ? "1" : "0") + "\t" + a.category + "\n";
    }
    const std::string tmp = catalog_file() + ".tmp";
    if (!write_file(tmp, out)) return false;
    std::error_code ec;
    fs::rename(tmp, catalog_file(), ec);
    return !ec;
}

const MacApp* find_app(const std::vector<MacApp>& apps, const std::string& id) {
    for (auto& a : apps)
        if (a.id == id) return &a;
    return nullptr;
}

bool refresh_catalog(std::vector<MacApp>& apps, std::string& err) {
    if (!fs::exists(guest_key())) { err = "macOS isn't set up yet"; return false; }
    auto ssh = [](const std::string& cmd, std::string* out, int64_t timeout) {
        auto a = ssh_argv(kSshPort);
        a.push_back(cmd);
        return run(a, out, timeout);
    };
    std::string out;
    if (ssh("mkdir -p ~/Library/Caches/LSM/icons", &out, 20000) != 0) { err = "macOS isn't reachable yet"; return false; }
    auto cp = scp_argv(kSshPort);
    cp.push_back(guest_scripts_dir() + "/agent/lsm-apps.sh");
    cp.push_back("wsm@127.0.0.1:Library/Caches/LSM/lsm-apps.sh");
    if (run(cp, &out, 30000) != 0) { err = "couldn't copy the app lister into macOS: " + out; return false; }
    // The first run draws every icon (~12 s for macOS's own 67 apps).
    if (ssh("zsh ~/Library/Caches/LSM/lsm-apps.sh", &out, 180000) != 0) { err = "macOS couldn't list its apps: " + out; return false; }

    std::vector<MacApp> found;
    std::vector<std::string> fetch;
    std::istringstream lines(out);
    for (std::string l; std::getline(lines, l);) {
        if (l.rfind("APP ", 0) != 0) continue;
        auto f = split_tabs(l.substr(4));
        if (f.size() < 6 || !valid_bundle_id(f[0])) continue;
        found.push_back({f[0], f[1], f[2], f[3], f.size() > 6 ? f[6] : "", f[4] == "1"});
        if (f[5] == "1" || !fs::exists(icon_file(f[0]))) fetch.push_back(f[0]);
    }
    if (found.empty()) { err = "macOS listed no apps: " + out; return false; }

    // New and redrawn icons in one stream. The names come from checked bundle ids.
    if (!fetch.empty()) {
        std::error_code ec;
        fs::create_directories(lsm_root() + "/icons", ec);
        std::string remote = "cd ~/Library/Caches/LSM/icons && tar -cf -";
        for (auto& id : fetch) remote += " " + sh_quote(id + ".png");
        remote += " 2>/dev/null";
        std::string ssh_cmd;
        for (auto& a : ssh_argv(kSshPort)) ssh_cmd += sh_quote(a) + " ";
        std::string tar_out;
        if (run({"sh", "-c", ssh_cmd + sh_quote(remote) + " | tar -xf - -C " + sh_quote(lsm_root() + "/icons")}, &tar_out, 120000) != 0)
            log_line("apps", "couldn't copy every icon: " + tar_out);
    }
    if (!save_catalog(found)) { err = "couldn't save " + catalog_file(); return false; }
    apps = std::move(found);
    return true;
}

bool runtime_set_up() {
    return fs::exists(vm_dir(default_vm()) + "/vm.toml") && fs::exists(lsm_root() + "/runtime-ready");
}

bool runtime_running() {
    const std::string sock = vm_dir(default_vm()) + "/qmp.sock";
    return fs::exists(sock) && QmpClient(sock).alive();
}

std::string session_socket() { return lsm_root() + "/lsm.sock"; }

bool session_request(const std::string& line, std::string& reply, int timeout_ms) {
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0) return false;
    timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::strncpy(a.sun_path, session_socket().c_str(), sizeof(a.sun_path) - 1);
    if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) { close(s); return false; }
    std::string l = line + "\n";
    if (write(s, l.data(), l.size()) < 0) { close(s); return false; }
    char buf[65536];
    ssize_t n;
    while ((n = read(s, buf, sizeof(buf))) > 0) reply.append(buf, static_cast<size_t>(n));
    close(s);
    while (!reply.empty() && reply.back() == '\n') reply.pop_back();
    return true;
}

std::vector<std::string> open_bundles(const std::string& status_json) {
    std::set<std::string> ids;
    static const std::regex re("\"bundle\":\"([A-Za-z0-9._-]+)\"");
    for (auto it = std::sregex_iterator(status_json.begin(), status_json.end(), re); it != std::sregex_iterator(); ++it)
        ids.insert((*it)[1]);
    return {ids.begin(), ids.end()};
}

} // namespace lsm::lnx
