#pragma once
// Small POSIX helpers for the Linux host: time, processes with pipes, paths, base64.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace wsm::lnx {

int64_t now_ms();
void sleep_ms(int64_t ms);

std::string b64_encode(const std::string& in);
std::string b64_decode(const std::string& in);

// Single-quotes s for /bin/sh.
std::string sh_quote(const std::string& s);

// WSM's own files: $WSM_ROOT, else $XDG_DATA_HOME/wsm (~/.local/share/wsm).
std::string wsm_root();
// reims-ctl's binary: $REIMS_CTL, else ~/.cargo/bin/reims-ctl, else reims-ctl on PATH.
std::string reims_ctl_bin();
// The runtime's VM folder: ~/.local/share/reims-ctl/vms/<vm>.
std::string vm_dir(const std::string& vm = "wsm-default");
std::string guest_key();      // the runtime's SSH key (made by setup)

// A child process with its stdin/stdout (stderr merged into stdout) as pipes.
struct Proc {
    int pid = -1;
    int in_w = -1;    // write end of the child's stdin (-1 once closed)
    int out_r = -1;   // read end of the child's stdout+stderr
};
// argv[0] is looked up on PATH.
bool spawn(const std::vector<std::string>& argv, Proc& p);
void close_in(Proc& p);
// Reads what is available within wait_ms. Returns bytes read, 0 on timeout, -1 on EOF.
int read_some(Proc& p, std::string& into, int wait_ms);
// Waits for exit (up to timeout_ms; then kills). Returns exit code, 255 when killed.
int wait_exit(Proc& p, int64_t timeout_ms);
bool alive(const Proc& p);
void kill_proc(Proc& p);

// Runs argv to completion; output (stdout+stderr) into *out. Lines go to on_line as they come.
int run(const std::vector<std::string>& argv, std::string* out = nullptr, int64_t timeout_ms = 120000,
        const std::function<void(const std::string&)>& on_line = {});

// ssh/scp into the runtime (wsm@127.0.0.1:port, the setup's key).
std::vector<std::string> ssh_argv(int port = 2222);
std::vector<std::string> scp_argv(int port = 2222);

std::string read_file(const std::string& path);
bool write_file(const std::string& path, const std::string& data, int mode = 0644);

void log_line(const std::string& tag, const std::string& msg);

} // namespace wsm::lnx
