// qmp_socket(): LSM's own QMP sockets are found where the running QEMU made them, whichever LSM
// or session started it. A stand-in process with QEMU's -qmp arguments plays the VM.
#include "util.hpp"

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;
using namespace lsm::lnx;

namespace {

int failures = 0;

void check(const std::string& got, const std::string& want, const std::string& what) {
    if (got != want) { std::fprintf(stderr, "FAIL: %s\n  got:  %s\n  want: %s\n", what.c_str(), got.c_str(), want.c_str()); ++failures; }
}

// A process whose command line carries QEMU's -qmp arguments (sh keeps them as $0, $1, ... while
// it waits); its pid goes to the VM's qemu.pid.
pid_t fake_qemu(const std::string& vm, const std::string& in, const std::string& cap) {
    const std::string a = "unix:" + in + ",server=on,wait=off", b = "unix:" + cap + ",server=on,wait=off";
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0);
        execl("/bin/sh", "sh", "-c", "sleep 30; :", "-qmp", a.c_str(), "-qmp", b.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    write_file(vm_dir(vm) + "/qemu.pid", std::to_string(pid) + "\n");
    usleep(200000);
    return pid;
}

void end(pid_t p) { kill(-p, SIGKILL); waitpid(p, nullptr, 0); }

} // namespace

int main() {
    const fs::path tmp = fs::temp_directory_path() / ("lsm-qmp-socket-test-" + std::to_string(getpid()));
    fs::create_directories(tmp / "data");
    fs::create_directories(tmp / "run");
    fs::create_directories(tmp / "other");
    setenv("XDG_DATA_HOME", (tmp / "data").c_str(), 1);
    setenv("XDG_RUNTIME_DIR", (tmp / "run").c_str(), 1);
    // vm_dir() reads reims-ctl's registry and LSM's config: keep both in tmp too, so a real VM of
    // the same name is never touched.
    fs::create_directories(tmp / "config");
    setenv("XDG_CONFIG_HOME", (tmp / "config").c_str(), 1);
    setenv("HOME", tmp.c_str(), 1);
    unsetenv("LSM_ROOT");
    unsetenv("LSM_VM_DIR");
    const std::string vm = "wsm-default", dir = vm_dir(vm);
    if (dir.rfind(tmp.string(), 0) != 0) {
        std::fprintf(stderr, "FAIL: the VM folder %s is outside the test's %s; not touching it\n", dir.c_str(), tmp.c_str());
        return 1;
    }
    fs::create_directories(dir);
    const std::string here_in = (tmp / "run" / "lsm" / (vm + "-in.sock")).string();

    check(qmp_socket(vm, "in"), here_in, "no QEMU: this session's runtime dir");

    // An older LSM: sockets in the VM folder.
    const std::string old_in = dir + "/wsm-in.sock", old_cap = dir + "/wsm-cap.sock";
    write_file(old_in, ""); write_file(old_cap, "");
    pid_t q = fake_qemu(vm, old_in, old_cap);
    check(qmp_socket(vm, "in"), old_in, "older LSM: the VM folder's in socket");
    check(qmp_socket(vm, "cap"), old_cap, "older LSM: the VM folder's cap socket");
    check(running_qmp_socket(vm, "x"), "", "a channel QEMU doesn't have");
    end(q);

    // Another session's runtime dir (/tmp/lsm-<uid> when XDG_RUNTIME_DIR was unset).
    const std::string other_in = (tmp / "other" / (vm + "-in.sock")).string();
    const std::string other_cap = (tmp / "other" / (vm + "-cap.sock")).string();
    write_file(other_in, ""); write_file(other_cap, "");
    q = fake_qemu(vm, other_in, other_cap);
    check(qmp_socket(vm, "in"), other_in, "another session's runtime dir");
    write_file(here_in, "");
    check(qmp_socket(vm, "in"), here_in, "this session's own socket comes first");
    fs::remove(here_in);
    // A socket QEMU names but that is gone: not used.
    fs::remove(other_cap);
    check(qmp_socket(vm, "cap"), (tmp / "run" / "lsm" / (vm + "-cap.sock")).string(), "a removed socket");
    end(q);

    check(qmp_socket(vm, "in"), here_in, "QEMU gone, stale qemu.pid");
    write_file(dir + "/qemu.pid", "garbage\n");
    check(qmp_socket(vm, "in"), here_in, "unreadable qemu.pid");

    fs::remove_all(tmp);
    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::puts("qmp_socket: all checks passed");
    return 0;
}
