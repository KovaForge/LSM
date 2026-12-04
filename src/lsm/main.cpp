// lsm — LSM, the Linux Subsystem for macOS: macOS apps as Linux desktop windows.
//
//   lsm doctor                     checks this host and the runtime
//   lsm setup --accept-license     downloads macOS from Apple and sets up the runtime (unattended)
//   lsm run [app ...]              starts the runtime and shows its app windows (stays running)
//   lsm open <app>                 opens a Mac app (bundle id, name or /path) in the running session
//   lsm install <file>             installs a .dmg/.pkg/.zip/.app into the runtime
//   lsm desktop <bundle> [name]    adds a launcher entry for a Mac app
//   lsm shell [command]            a shell (or one command) inside the runtime
//   lsm stop                       shuts the runtime down
#include "provision.hpp"
#include "qmp.hpp"
#include "sdl_presenter.hpp"
#include "streamer.hpp"
#include "util.hpp"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;
using namespace lsm::lnx;

namespace {

const std::string kVm = default_vm();
constexpr int kSshPort = 2222;

std::string sock_path() { return lsm_root() + "/lsm.sock"; }

int reims(const std::string& a1, const std::vector<std::string>& rest = {}, std::string* out = nullptr) {
    std::vector<std::string> argv{reims_ctl_bin(), a1};
    for (auto& r : rest) argv.push_back(r);
    return run(argv, out, 600000);
}

bool vm_running() { return QmpClient(vm_dir(kVm) + "/qmp.sock").alive(); }

bool ssh_ready(int timeout_ms = 15000) {
    auto a = ssh_argv(kSshPort);
    a.push_back("true");
    return run(a, nullptr, timeout_ms) == 0;
}

// LSM's QEMU options: frames pushed by QEMU's VNC server,
// zero writes stored as nothing, two QMP sockets of LSM's own (input, frame capture), and no
// window for macOS's own screen once it is set up.
// The runtime's screen in points, so macOS sizes and places windows for the host's monitor:
// $LSM_RESOLUTION (WxH), else the monitor's usable area plus macOS's (hidden) menu bar.
std::string wanted_resolution(const HostArea& a) {
    if (!env("RESOLUTION").empty()) return env("RESOLUTION");
    if (!a.ok) return {};
    return std::to_string(a.w & ~7) + "x" + std::to_string((a.h + kMenuBarPt) & ~1);
}

std::string current_resolution() {
    std::string toml = read_file(vm_dir(kVm) + "/vm.toml");
    auto p = toml.find("resolution = \"");
    if (p == std::string::npos) return {};
    p += 14;
    return toml.substr(p, toml.find('"', p) - p);
}

void apply_profile() {
    const std::string d = vm_dir(kVm);
    if (std::string want = wanted_resolution(host_area()); !want.empty() && want != current_resolution()) {
        log_line("lsm", "macOS's screen: " + want + " (fits the host monitor)");
        reims("set", {kVm, "--resolution", want});
    }
    std::string toml = read_file(d + "/vm.toml");
    if (fs::exists(lsm_root() + "/runtime-ready") && toml.find("REIMS_VGPU_WINDOW = \"0\"") == std::string::npos)
        reims("set", {kVm, "--env", "REIMS_VGPU_WINDOW=0"});
    const std::string cap = qmp_socket(kVm, "cap");
    if (toml.find(cap) == std::string::npos)
        reims("set", {kVm, "--extra-args", "-vnc 127.0.0.1:15,display=gfx -set drive.disk.detect-zeroes=on -qmp unix:" +
                    qmp_socket(kVm, "in") + ",server=on,wait=off -qmp unix:" + cap + ",server=on,wait=off"});
}

bool ensure_running() {
    if (!fs::exists(vm_dir(kVm) + "/vm.toml")) {
        std::cerr << "The macOS runtime isn't set up yet. Run: lsm setup --accept-license\n";
        return false;
    }
    // A runtime started for another monitor size: start it again at this one's.
    if (vm_running()) {
        std::string want = wanted_resolution(host_area());
        if (!want.empty() && want != current_resolution() && env("KEEP_RESOLUTION").empty()) {
            log_line("lsm", "restarting macOS for this monitor (" + want + "); LSM_KEEP_RESOLUTION=1 skips this");
            std::string r;
            QmpClient(vm_dir(kVm) + "/qmp.sock").execute("{\"execute\":\"cont\"}", r);
            reims("stop", {kVm});
        }
    }
    if (!vm_running()) {
        apply_profile();
        log_line("lsm", "starting the macOS runtime");
        std::string out;
        if (reims("start", {kVm}, &out) != 0) { std::cerr << out << "\nThe macOS runtime didn't start.\n"; return false; }
    } else {
        std::string r;
        QmpClient(vm_dir(kVm) + "/qmp.sock").execute("{\"execute\":\"cont\"}", r);   // paused: resume
    }
    return true;
}

// The running session's control socket: one line per request ("open <app>"), one line back.
void serve(Streamer& st, int lsock) {
    for (;;) {
        int c = accept4(lsock, nullptr, nullptr, SOCK_CLOEXEC);
        if (c < 0) return;
        std::thread([&st, c] {
            std::string req;
            char buf[4096];
            ssize_t n;
            while ((n = read(c, buf, sizeof(buf))) > 0) {
                req.append(buf, static_cast<size_t>(n));
                if (req.find('\n') != std::string::npos) break;
            }
            while (!req.empty() && (req.back() == '\n' || req.back() == '\r')) req.pop_back();
            std::string reply;
            if (req.rfind("open ", 0) == 0) {
                std::string err;
                for (int i = 0; i < 600 && !st.watching(); ++i) sleep_ms(100);
                reply = st.launch_app(req.substr(5), err) ? "ok" : "error " + err;
            } else if (req == "status") {
                reply = st.debug_json();
            } else {
                reply = "error unknown request";
            }
            reply += "\n";
            ssize_t w = write(c, reply.data(), reply.size());
            (void)w;
            close(c);
        }).detach();
    }
}

int listen_control() {
    const std::string p = sock_path();
    fs::create_directories(lsm_root());
    unlink(p.c_str());
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::strncpy(a.sun_path, p.c_str(), sizeof(a.sun_path) - 1);
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0 || listen(s, 8) != 0) { close(s); return -1; }
    return s;
}

// Sends a request to a running `lsm run`. Returns false when none is running.
bool request(const std::string& line, std::string& reply) {
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::strncpy(a.sun_path, sock_path().c_str(), sizeof(a.sun_path) - 1);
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

int cmd_run(const std::vector<std::string>& apps) {
    std::string reply;
    if (request("status", reply)) {
        // Already running: hand the apps to that session.
        for (auto& a : apps) { reply.clear(); request("open " + a, reply); std::cout << a << ": " << reply << "\n"; }
        return 0;
    }
    if (!fs::exists(guest_key())) { std::cerr << "No runtime key; run: lsm setup --accept-license\n"; return 1; }
    if (!ensure_running()) return 1;
    SdlPresenter view;
    view.set_area(host_area());
    if (tiling_enabled()) {
        view.set_tiling(true);
        log_line("lsm", "window-mode = tiled (experimental): Hyprland tiles the windows; `lsm config window-mode floating` turns it off");
    }
    std::string err;
    if (!view.init(err)) { std::cerr << "SDL: " << err << "\n"; return 1; }
    Streamer st(view, kVm, kSshPort);
    view.attach(&st);
    st.start();
    int ls = listen_control();
    std::thread srv;
    if (ls >= 0) srv = std::thread(serve, std::ref(st), ls);
    if (!apps.empty()) {
        std::thread([&st, apps] {
            for (int i = 0; i < 3000 && !st.watching(); ++i) sleep_ms(100);
            for (auto& a : apps) {
                std::string e;
                if (!st.launch_app(a, e)) log_line("lsm", "couldn't open " + a + ": " + e);
            }
        }).detach();
    }
    log_line("lsm", "waiting for macOS (first start can take a minute); Ctrl+C to quit (the runtime keeps running)");
    view.loop();
    if (ls >= 0) { shutdown(ls, SHUT_RDWR); close(ls); }
    if (srv.joinable()) srv.detach();
    unlink(sock_path().c_str());
    st.stop();
    return 0;
}

int cmd_open(const std::string& app) {
    std::string reply;
    if (request("open " + app, reply)) {
        std::cout << reply << "\n";
        return reply == "ok" ? 0 : 1;
    }
    // No session yet: become it.
    return cmd_run({app});
}

int cmd_doctor() {
    auto line = [](bool ok, const std::string& what, const std::string& hint = "") {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << (ok || hint.empty() ? "" : "  -> " + hint) << "\n";
        return ok;
    };
    bool all = true;
    all &= line(access("/dev/kvm", R_OK | W_OK) == 0, "/dev/kvm usable", "enable virtualization; sudo usermod -aG kvm $USER");
    all &= line(access("/dev/udmabuf", R_OK | W_OK) == 0, "/dev/udmabuf usable", "join the kvm group and log in again");
    std::string out;
    bool rc = run({reims_ctl_bin(), "--version"}, &out, 10000) == 0;
    all &= line(rc, "reims-ctl (" + reims_ctl_bin() + ")", "install reims-vgpu: scripts/install-ctl.sh");
    all &= line(fs::exists(guest_scripts_dir() + "/provision/lsm-offline-setup.sh"), "guest scripts (" + guest_scripts_dir() + ")");
    bool made = fs::exists(vm_dir(kVm) + "/vm.toml");
    line(made, "runtime created (" + vm_dir(kVm) + ")", "lsm setup --accept-license");
    line(fs::exists(lsm_root() + "/runtime-ready"), "macOS installed and set up for LSM", "lsm setup --accept-license");
    bool up = vm_running();
    line(up, "runtime running", "lsm run");
    if (up) line(ssh_ready(), "macOS reachable over SSH", "wait for it to boot, or: lsm setup --repair");
    std::string reply;
    line(request("status", reply), "window session (lsm run) active");
    if (rc) { std::cout << "\nreims-ctl doctor:\n"; run({reims_ctl_bin(), "doctor"}, &out, 60000); std::cout << out; }
    return all ? 0 : 1;
}

// A bundle id becomes a file name on the host (icon, launcher), so allow only what bundle ids use.
bool valid_bundle_id(const std::string& id) {
    bool ok = !id.empty() && id.size() <= 255 && id[0] != '.';
    for (char c : id) ok &= std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_';
    return ok;
}

int cmd_install(const std::string& file) {
    if (!fs::exists(file)) { std::cerr << file << ": not found\n"; return 1; }
    if (!ensure_running()) return 1;
    for (int i = 0; i < 120 && !ssh_ready(5000); ++i) sleep_ms(2000);
    auto ex = [](const std::string& c, std::string* out = nullptr, int64_t to = 60000) {
        auto a = ssh_argv(kSshPort);
        a.push_back(c);
        return run(a, out, to, [](const std::string& l) { std::cerr << l << "\n"; });
    };
    ex("mkdir -p ~/Library/Caches/LSM/inbox ~/Library/Caches/LSM/icons");
    std::string name = fs::path(file).filename().string();
    auto cp = [](const std::string& from, const std::string& to) {
        auto a = scp_argv(kSshPort);
        if (fs::is_directory(from)) a.push_back("-r");
        a.push_back(from);
        a.push_back("wsm@127.0.0.1:" + to);
        return run(a, nullptr, 3600 * 1000) == 0;
    };
    log_line("install", "copying " + name + " into macOS");
    if (!cp(guest_scripts_dir() + "/agent/lsm-install.sh", "Library/Caches/LSM/lsm-install.sh") ||
        !cp(file, "Library/Caches/LSM/inbox/" + name)) {
        std::cerr << "copy failed\n";
        return 1;
    }
    std::string out;
    int rc = ex("zsh ~/Library/Caches/LSM/lsm-install.sh ~/Library/Caches/LSM/inbox/" + sh_quote(name) +
                "; rc=$?; rm -rf ~/Library/Caches/LSM/inbox/" + sh_quote(name) + "; exit $rc", &out, 3600 * 1000);
    // Every line was already shown on stderr as it came. stdout gets only the
    // "APP <id>\t<name>\t<version>\t<path>\t<icon>" lines, and each app's icon (rendered
    // inside macOS) is copied to the host, where `lsm desktop` looks for it.
    std::istringstream lines(out);
    for (std::string l; std::getline(lines, l);) {
        if (l.rfind("APP ", 0) != 0) continue;
        std::cout << l << "\n";
        std::vector<std::string> f;
        std::istringstream fields(l.substr(4));
        for (std::string part; std::getline(fields, part, '\t');) f.push_back(part);
        if (f.size() < 2 || !valid_bundle_id(f[0])) continue;
        const std::string local = lsm_root() + "/icons/" + f[0] + ".png";
        std::error_code ec;
        fs::create_directories(lsm_root() + "/icons", ec);
        // Build the guest path from the checked id instead of using the path the guest printed.
        auto a = scp_argv(kSshPort);
        a.push_back("wsm@127.0.0.1:Library/Caches/LSM/icons/" + f[0] + ".png");
        a.push_back(local);
        if (run(a, nullptr, 60000) != 0) log_line("install", "couldn't copy the icon of " + f[0]);
        log_line("install", "add it to your launcher: lsm desktop " + f[0] + " " + sh_quote(f[1]));
    }
    return rc;
}

// Quote one Exec argument per the Desktop Entry spec, then escape it as a string value.
std::string desktop_exec_arg(const std::string& s) {
    std::string q = "\"";
    for (char c : s) {
        if (c == '"' || c == '`' || c == '$' || c == '\\') q += '\\';
        q += c;
    }
    q += '"';
    std::string out;
    for (char c : q) {
        if (c == '\\') out += "\\\\";
        else if (c == '%') out += "%%";
        else out += c;
    }
    return out;
}

int cmd_desktop(const std::string& bundle, std::string name) {
    if (name.empty()) name = bundle;
    // The bundle id becomes a file name and the name a desktop entry value. Keep both on one line.
    if (!valid_bundle_id(bundle)) { std::cerr << "Expected a bundle id such as com.apple.Safari, got: " << bundle << "\n"; return 2; }
    for (char c : name)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) { std::cerr << "The name can't contain control characters.\n"; return 2; }
    const char* xdg = std::getenv("XDG_DATA_HOME");
    const char* home = std::getenv("HOME");
    if (!(xdg && *xdg) && !(home && *home)) { std::cerr << "Set HOME or XDG_DATA_HOME.\n"; return 1; }
    std::string apps = (xdg && *xdg ? std::string(xdg) : std::string(home) + "/.local/share") + "/applications";
    char exe[4096];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) return 1;
    exe[n] = 0;
    // Inside an AppImage, /proc/self/exe is in a mount that goes away on exit. Launch the AppImage itself.
    const char* appimage = std::getenv("APPIMAGE");
    const bool in_appimage = appimage && *appimage && fs::exists(appimage);
    const std::string launcher = in_appimage ? std::string(appimage) : std::string(exe);
    // Update existing launchers in place so their pinned desktop IDs still work.
    std::string legacy = apps + "/wsm-" + bundle + ".desktop";
    std::string file = fs::exists(legacy) ? legacy : apps + "/lsm-" + bundle + ".desktop";
    std::string icon = lsm_root() + "/icons/" + bundle + ".png";
    if (!fs::exists(icon)) {
        const fs::path packaged = fs::path(exe).parent_path() / "../share/icons/hicolor/scalable/apps/lsm-mac.svg";
        const std::string source_icon = LSM_SOURCE_DIR "/assets/branding/lsm-mac.svg";
        std::error_code ec;
        if (fs::exists(packaged) && in_appimage) {
            icon = lsm_root() + "/icons/lsm-mac.svg";
            fs::create_directories(lsm_root() + "/icons", ec);
            fs::copy_file(packaged, icon, fs::copy_options::overwrite_existing, ec);
            if (ec) icon = "lsm-mac";
        } else if (fs::exists(packaged)) {
            icon = fs::weakly_canonical(packaged, ec).string();
        } else {
            icon = fs::exists(source_icon) ? source_icon : "lsm-mac";
        }
    }
    if (!write_file(file,
               "[Desktop Entry]\nType=Application\nName=" + name + "\nComment=macOS app (LSM)\nExec=" +
                   desktop_exec_arg(launcher) + " open " + bundle + "\nIcon=" + icon +
                   "\nCategories=Utility;\nStartupWMClass=lsm-mac\n")) {
        std::cerr << "Couldn't write " << file << "\n";
        return 1;
    }
    std::cout << "wrote " << file << "\n";
    return 0;
}

// Settings that live in ~/.config/lsm/config. Each can be overridden by its LSM_* variable.
int cmd_config(const std::vector<std::string>& rest) {
    struct Key { const char* name; std::vector<std::string> values; const char* about; };
    static const std::vector<Key> keys = {
        {"window-mode", {"floating", "tiled"},
         "floating (default): windows keep macOS's sizes. tiled (experimental, Hyprland): windows tile\n"
         "    like any other app and macOS follows their size; small and fixed-size windows float.\n"
         "    Takes effect at the next `lsm run`."},
    };
    auto find = [&](const std::string& k) -> const Key* {
        for (auto& key : keys) if (k == key.name) return &key;
        return nullptr;
    };
    if (rest.empty()) {
        for (auto& k : keys) {
            std::string v = setting(k.name);
            std::cout << k.name << " = " << (v.empty() ? k.values.front() + " (default)" : v) << "\n    " << k.about << "\n";
        }
        std::cout << "(" << config_path() << ")\n";
        return 0;
    }
    const Key* k = find(rest[0]);
    if (!k) { std::cerr << "Unknown setting: " << rest[0] << "\n"; return 2; }
    if (rest.size() == 1) { std::string v = setting(k->name); std::cout << (v.empty() ? k->values.front() : v) << "\n"; return 0; }
    if (std::find(k->values.begin(), k->values.end(), rest[1]) == k->values.end()) {
        std::cerr << k->name << " is one of:";
        for (auto& v : k->values) std::cerr << " " << v;
        std::cerr << "\n";
        return 2;
    }
    if (!set_setting(k->name, rest[1] == k->values.front() ? "" : rest[1])) { std::cerr << "Can't write " << config_path() << "\n"; return 1; }
    std::cout << k->name << " = " << rest[1] << "\n";
    std::string reply;
    if (request("status", reply)) std::cout << "Restart the running `lsm run` session to apply it.\n";
    return 0;
}

void usage() {
    std::cout <<
        "lsm " LSM_VERSION " — Linux Subsystem for macOS: macOS apps as Linux desktop windows (alpha preview)\n\n"
        "  lsm doctor                     check this host and the runtime\n"
        "  lsm setup --accept-license     download macOS from Apple and set it up (unattended, ~1-2 h)\n"
        "  lsm setup --repair             only redo the account/SSH/auto-login step\n"
        "  lsm run [app ...]              start the runtime and show its app windows\n"
        "  lsm open <app>                 open a Mac app: bundle id (com.apple.Safari), name, or /path\n"
        "  lsm install <file>             install a .dmg/.pkg/.zip/.app into the runtime\n"
        "  lsm desktop <bundle> [name]    add a launcher entry for a Mac app\n"
        "  lsm shell [command]            shell (or one command) inside the runtime\n"
        "  lsm stop                       shut the runtime down\n"
        "  lsm config [key [value]]       show or change a setting (window-mode: floating|tiled)\n"
        "  lsm --version                  print the version\n\n"
        "By using `lsm setup --accept-license` you accept Apple's macOS Software License Agreement\n"
        "(https://www.apple.com/legal/sla/). Run macOS only on hardware its license allows.\n";
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty() || args[0] == "-h" || args[0] == "--help" || args[0] == "help") { usage(); return args.empty() ? 1 : 0; }
    if (args[0] == "--version" || args[0] == "version") { std::cout << "lsm " LSM_VERSION "\n"; return 0; }
    const std::string cmd = args[0];
    std::vector<std::string> rest(args.begin() + 1, args.end());
    if (cmd == "doctor") return cmd_doctor();
    if (cmd == "setup") {
        Provisioner p(kVm, kSshPort);
        if (!rest.empty() && rest[0] == "--repair") return p.repair_first_boot() ? 0 : 1;
        if (rest.empty() || rest[0] != "--accept-license") {
            std::cerr << "Setup downloads macOS from Apple and installs it. Read Apple's macOS Software License\n"
                         "Agreement (https://www.apple.com/legal/sla/) and run: lsm setup --accept-license\n";
            return 2;
        }
        write_file(lsm_root() + "/license-acceptance", "Apple macOS Software License Agreement accepted via `lsm setup --accept-license`\n");
        return p.run() ? 0 : 1;
    }
    if (cmd == "run") return cmd_run(rest);
    if (cmd == "open" && rest.size() == 1) return cmd_open(rest[0]);
    if (cmd == "install" && rest.size() == 1) return cmd_install(rest[0]);
    if (cmd == "desktop" && !rest.empty()) return cmd_desktop(rest[0], rest.size() > 1 ? rest[1] : "");
    if (cmd == "status") { std::string r; if (!request("status", r)) { std::cout << "no session\n"; return 1; } std::cout << r << "\n"; return 0; }
    if (cmd == "shell") {
        auto a = ssh_argv(kSshPort);
        a.insert(a.begin() + 1, "-t");
        std::string c;
        for (auto& r : rest) c += (c.empty() ? "" : " ") + r;
        if (!c.empty()) a.push_back(c);
        std::vector<char*> av;
        for (auto& s : a) av.push_back(s.data());
        av.push_back(nullptr);
        execvp(av[0], av.data());
        perror("ssh");
        return 1;
    }
    if (cmd == "config") return cmd_config(rest);
    if (cmd == "stop") {
        std::string r;
        QmpClient(vm_dir(kVm) + "/qmp.sock").execute("{\"execute\":\"cont\"}", r);   // a paused guest can't hear the power button
        return reims("stop", {kVm}) == 0 ? 0 : 1;
    }
    usage();
    return 1;
}
