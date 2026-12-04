// The setup screen's data: the status file round trip, reims-ctl's download lines, sizes.
#include "setup_status.hpp"

#include <cstdio>
#include <string>

using namespace lsm::lnx;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
}
} // namespace

int main() {
    // Download lines as reims-ctl prints them (reims_util.rs: "{step}: {pct}% of {size}").
    int pct = -1;
    int64_t total = -1;
    check(parse_download_progress("downloading macOS 26.6.2 (25G83): 41% of 19.7 GB", pct, total) && pct == 41 &&
          total == 19'700'000'000, "GB line");
    check(parse_download_progress("downloading InstallAssistant.pkg: 100% of 640 MB", pct, total) && pct == 100 &&
          total == 640'000'000, "MB line");
    check(parse_download_progress("downloading macOS 26.6.2 (25G83): 7%", pct, total) && pct == 7 && total == 0,
          "no size yet");
    check(!parse_download_progress("install progress ~40%", pct, total), "not a download");
    check(!parse_download_progress("downloading macOS 26.6.2 (25G83)", pct, total), "a step line, no percent");
    check(!parse_download_progress("Downloading: %", pct, total), "a bare percent sign");
    check(parse_download_progress("Downloading macOS: 250% of 1.0 GB", pct, total) && pct == 100, "clamped to 100");

    // Round trip, with a newline in a message that must not start another key.
    SetupStatus a;
    a.state = "failed";
    a.step = setup_step_index("copy-installer");
    a.pct = 12;
    a.done_bytes = 123;
    a.total_bytes = 456;
    a.detail = "line one\nstate=done";
    a.error = "The disk for macOS couldn't be prepared.";
    a.pid = 42;
    a.started_ms = 1700000000000;
    a.updated_ms = 1700000001000;
    a.vm_dir = "/mnt/big disk/lsm-macos";
    a.download_dir = "/home/x/.local/share/reims-ctl/installers";
    SetupStatus b;
    check(parse_setup_status(format_setup_status(a), b), "parses what it writes");
    check(b.state == "failed" && b.step == a.step && b.pct == 12 && b.done_bytes == 123 && b.total_bytes == 456 &&
          b.error == a.error && b.pid == 42 && b.started_ms == a.started_ms && b.vm_dir == a.vm_dir &&
          b.download_dir == a.download_dir, "every field survives");
    check(b.detail == "line one state=done", "a newline in a message stays in its value");
    check(!parse_setup_status("", b), "empty file: no status");
    check(!parse_setup_status("garbage without keys\n", b), "garbage: no status");
    check(parse_setup_status("state=running\nstep=not-a-step\n", b) && b.step == 0, "unknown step falls back to the first");

    // Step list: ids unique and findable.
    for (size_t i = 0; i < setup_steps().size(); ++i)
        check(setup_step_index(setup_steps()[i].id) == static_cast<int>(i), std::string("step id ") + setup_steps()[i].id);
    check(setup_step_index("nope") == -1, "unknown id");

    check(human_bytes(19'700'000'000) == "19.7 GB" && human_bytes(640'000'000) == "640 MB" && human_bytes(1) == "1 MB" &&
          human_bytes(-1) == "unknown", "human_bytes");

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::puts("setup_status: all checks passed");
    return 0;
}
