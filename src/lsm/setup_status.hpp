#pragma once
// What `lsm setup` is doing, for the LSM app's setup screen: a small key=value file in
// $LSM_ROOT/setup-status that setup rewrites (atomically) at every step and progress change.
// The app only reads it, so setup keeps going when the window closes, and a new window picks
// it up again.
#include <cstdint>
#include <string>
#include <vector>

namespace lsm::lnx {

struct SetupStep {
    const char* id;
    const char* title;
    const char* about;   // one line for the setup screen
};
// In order. step indexes in SetupStatus point into this list.
const std::vector<SetupStep>& setup_steps();
int setup_step_index(const std::string& id);   // -1 when unknown

struct SetupStatus {
    std::string state;          // "running", "failed", "done"; empty when setup never ran
    int step = 0;               // index into setup_steps()
    int pct = -1;               // the step's progress, -1 when it has none
    int64_t done_bytes = 0;     // the download's bytes so far
    int64_t total_bytes = 0;    // the download's size, 0 when not known yet
    std::string detail;         // the last thing setup said
    std::string error;          // why it stopped (state "failed")
    int pid = 0;                // the `lsm setup` process
    int64_t started_ms = 0;     // when this run started (wall clock)
    int64_t updated_ms = 0;     // the last write
    std::string vm_dir;         // where macOS goes
    std::string download_dir;   // where the installer download goes
};

std::string setup_status_path();
bool write_setup_status(const SetupStatus& s);
bool read_setup_status(SetupStatus& s);
std::string format_setup_status(const SetupStatus& s);
bool parse_setup_status(const std::string& text, SetupStatus& s);
// Whether the setup process the status names still runs (a "running" status whose process is
// gone was stopped: killed, cancelled, or the PC restarted).
bool setup_alive(const SetupStatus& s);

// A reims-ctl download line ("downloading macOS 26.6.2 (25G83): 41% of 19.7 GB"): its percent and,
// when given, the total size in bytes. False for any other line.
bool parse_download_progress(const std::string& line, int& pct, int64_t& total_bytes);

// Where reims-ctl keeps downloaded installers ($XDG_DATA_HOME/reims-ctl/installers).
std::string reims_installers_dir();
// Free bytes on the file system holding path (or its nearest existing parent); -1 when unknown.
int64_t free_bytes(const std::string& path);
// Space setup needs: the download (less what's already downloaded) and macOS's disk.
constexpr int64_t kDownloadBytes = 20'000'000'000;
constexpr int64_t kDiskBytes = 60'000'000'000;
int64_t downloaded_bytes();   // installers and partial downloads already in reims_installers_dir()

// Why setup can't fit into vm_dir (and the download folder), or empty when it fits. Both on one
// file system need the sum.
std::string space_problem(const std::string& vm_dir);

// "19.7 GB", "640 MB".
std::string human_bytes(int64_t b);

} // namespace lsm::lnx
