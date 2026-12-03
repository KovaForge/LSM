// wsm — WSM on Linux: macOS apps as Linux desktop windows.
//
//   wsm doctor                     checks this host and the runtime
//   wsm setup --accept-license     downloads macOS from Apple and sets up the runtime (unattended)
//   wsm run [app ...]              starts the runtime and shows its app windows (stays running)
//   wsm open <app>                 opens a Mac app (bundle id, name or /path) in the running session
//   wsm install <file>             installs a .dmg/.pkg/.zip/.app into the runtime
//   wsm desktop <bundle> [name]    adds a launcher entry for a Mac app
//   wsm shell [command]            a shell (or one command) inside the runtime
//   wsm stop                       shuts the runtime down
#include "provision.hpp"
#include "qmp.hpp"
#include "sdl_presenter.hpp"
#include "streamer.hpp"
#include "util.hpp"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <thread>

namespace fs = std::filesystem;
using namespace wsm::lnx;

namespace {

const std::string kVm = "wsm-default";
constexpr int kSshPort = 2222;

std::string sock_path() { return wsm_root() + "/wsm.sock"; }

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

// WSM's QEMU options (port of RuntimeHost::apply_profile): frames pushed by QEMU's VNC server,
// zero writes stored as nothing, two QMP sockets of WSM's own (input, frame capture), and no
// window for macOS's own screen once it is set up.
void apply_profile() {
    const std::string d = vm_dir(kVm);
    std::string toml = read_file(d + "/vm.toml");
    if (fs::exists(wsm_root() + "/runtime-ready") && toml.find("REIMS_VGPU_WINDOW = \"0\"") == std::string::npos)
        reims("set", {kVm, "--env", "REIMS_VGPU_WINDOW=0"});
    if (toml.find("wsm-cap.sock") == std::string::npos)
        reims("set", {kVm, "--extra-args", "-vnc 127.0.0.1:15,display=gfx -set drive.disk.detect-zeroes=on -qmp unix:" + d +
                                               "/wsm-in.sock,server=on,wait=off -qmp unix:" + d + "/wsm-cap.sock,server=on,wait=off"});
}

bool ensure_running() {
    if (!fs::exists(vm_dir(kVm) + "/vm.toml")) {
        std::cerr << "The macOS runtime isn't set up yet. Run: wsm setup --accept-license\n";
        return false;
    }
    if (!vm_running()) {
        apply_profile();
        log_line("wsm", "starting the macOS runtime");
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
    fs::create_directories(wsm_root());
    unlink(p.c_str());
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::strncpy(a.sun_path, p.c_str(), sizeof(a.sun_path) - 1);
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0 || listen(s, 8) != 0) { close(s); return -1; }
    return s;
}

// Sends a request to a running `wsm run`. Returns false when none is running.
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
    if (!fs::exists(guest_key())) { std::cerr << "No runtime key; run: wsm setup --accept-license\n"; return 1; }
    if (!ensure_running()) return 1;
    SdlPresenter view;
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
                if (!st.launch_app(a, e)) log_line("wsm", "couldn't open " + a + ": " + e);
            }
        }).detach();
    }
    log_line("wsm", "waiting for macOS (first start can take a minute); Ctrl+C to quit (the runtime keeps running)");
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
    all &= line(fs::exists(guest_scripts_dir() + "/provision/wsm-offline-setup.sh"), "guest scripts (" + guest_scripts_dir() + ")");
    bool made = fs::exists(vm_dir(kVm) + "/vm.toml");
    line(made, "runtime created (" + vm_dir(kVm) + ")", "wsm setup --accept-license");
    line(fs::exists(wsm_root() + "/runtime-ready"), "macOS installed and set up for WSM", "wsm setup --accept-license");
    bool up = vm_running();
    line(up, "runtime running", "wsm run");
    if (up) line(ssh_ready(), "macOS reachable over SSH", "wait for it to boot, or: wsm setup --repair");
    std::string reply;
    line(request("status", reply), "window session (wsm run) active");
    if (rc) { std::cout << "\nreims-ctl doctor:\n"; run({reims_ctl_bin(), "doctor"}, &out, 60000); std::cout << out; }
    return all ? 0 : 1;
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
    ex("mkdir -p ~/Library/Caches/WSM/inbox ~/Library/Caches/WSM/icons");
    std::string name = fs::path(file).filename().string();
    auto cp = [](const std::string& from, const std::string& to) {
        auto a = scp_argv(kSshPort);
        if (fs::is_directory(from)) a.push_back("-r");
        a.push_back(from);
        a.push_back("wsm@127.0.0.1:" + to);
        return run(a, nullptr, 3600 * 1000) == 0;
    };
    log_line("install", "copying " + name + " into macOS");
    if (!cp(guest_scripts_dir() + "/agent/wsm-install.sh", "Library/Caches/WSM/wsm-install.sh") ||
        !cp(file, "Library/Caches/WSM/inbox/" + name)) {
        std::cerr << "copy failed\n";
        return 1;
    }
    std::string out;
    int rc = ex("zsh ~/Library/Caches/WSM/wsm-install.sh ~/Library/Caches/WSM/inbox/" + sh_quote(name) +
                "; rc=$?; rm -rf ~/Library/Caches/WSM/inbox/" + sh_quote(name) + "; exit $rc", &out, 3600 * 1000);
    std::cout << out;
    return rc;
}

int cmd_desktop(const std::string& bundle, std::string name) {
    if (name.empty()) name = bundle;
    const char* xdg = std::getenv("XDG_DATA_HOME");
    std::string apps = (xdg && *xdg ? std::string(xdg) : std::string(std::getenv("HOME")) + "/.local/share") + "/applications";
    char exe[4096];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) return 1;
    exe[n] = 0;
    std::string file = apps + "/wsm-" + bundle + ".desktop";
    write_file(file,
               "[Desktop Entry]\nType=Application\nName=" + name + "\nComment=macOS app (WSM)\nExec=" + std::string(exe) +
                   " open " + bundle + "\nIcon=" + wsm_root() + "/icons/" + bundle + ".png\nCategories=Utility;\nStartupWMClass=wsm-mac\n");
    std::cout << "wrote " << file << "\n";
    return 0;
}

void usage() {
    std::cout <<
        "wsm — macOS apps as Linux desktop windows\n\n"
        "  wsm doctor                     check this host and the runtime\n"
        "  wsm setup --accept-license     download macOS from Apple and set it up (unattended, ~1-2 h)\n"
        "  wsm setup --repair             only redo the account/SSH/auto-login step\n"
        "  wsm run [app ...]              start the runtime and show its app windows\n"
        "  wsm open <app>                 open a Mac app: bundle id (com.apple.Safari), name, or /path\n"
        "  wsm install <file>             install a .dmg/.pkg/.zip/.app into the runtime\n"
        "  wsm desktop <bundle> [name]    add a launcher entry for a Mac app\n"
        "  wsm shell [command]            shell (or one command) inside the runtime\n"
        "  wsm stop                       shut the runtime down\n\n"
        "By using `wsm setup --accept-license` you accept Apple's macOS Software License Agreement\n"
        "(https://www.apple.com/legal/sla/). Run macOS only on hardware its license allows.\n";
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty() || args[0] == "-h" || args[0] == "--help" || args[0] == "help") { usage(); return args.empty() ? 1 : 0; }
    const std::string cmd = args[0];
    std::vector<std::string> rest(args.begin() + 1, args.end());
    if (cmd == "doctor") return cmd_doctor();
    if (cmd == "setup") {
        Provisioner p(kVm, kSshPort);
        if (!rest.empty() && rest[0] == "--repair") return p.repair_first_boot() ? 0 : 1;
        if (rest.empty() || rest[0] != "--accept-license") {
            std::cerr << "Setup downloads macOS from Apple and installs it. Read Apple's macOS Software License\n"
                         "Agreement (https://www.apple.com/legal/sla/) and run: wsm setup --accept-license\n";
            return 2;
        }
        write_file(wsm_root() + "/license-acceptance", "Apple macOS Software License Agreement accepted via `wsm setup --accept-license`\n");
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
    if (cmd == "stop") {
        std::string r;
        QmpClient(vm_dir(kVm) + "/qmp.sock").execute("{\"execute\":\"cont\"}", r);   // a paused guest can't hear the power button
        return reims("stop", {kVm}) == 0 ? 0 : 1;
    }
    usage();
    return 1;
}
