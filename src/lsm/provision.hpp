#pragma once
// Unattended macOS setup on Linux: reims-ctl makes the VM
// and downloads macOS from Apple, then setup drives the installer's Recovery over QMP, installs
// macOS, and prepares the installed system for LSM (account, SSH key, auto-login).
#include "setup_status.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace lsm::lnx {

class Provisioner {
public:
    explicit Provisioner(std::string vm, int ssh_port);
    // Runs every step that isn't done yet. Returns true once macOS is ready for LSM.
    bool run();
    // Only the account / key / auto-login step (on an installed macOS).
    bool repair_first_boot();
    bool ready() const;

private:
    int reims(const std::string& args, std::string* out = nullptr) const;
    bool vm_running() const;
    uint64_t disk_bytes() const;
    bool screen(std::vector<uint8_t>& rgb, int& w, int& h) const;
    double lit_fraction() const;
    bool terminal_visible() const;
    bool ui_signature(uint64_t& sig) const;
    bool guest_shell(const std::string& cmd);
    enum class Verdict { None, Green, Red };
    Verdict wait_verdict(int timeout_s) const;
    bool open_recovery_terminal();
    bool restart_vm();
    bool boot_into_recovery();
    bool ssh_ok(int timeout_ms) const;
    bool click_blue_button();
    bool make_payload(std::string& dir, std::string& err);

    bool step_create();
    bool step_boot_recovery();
    bool step_install();
    bool step_wait_first_boot(bool resumed = false);
    bool step_first_boot_setup();
    bool first_sign_in();
    bool step_finish();

    void say(const std::string& s) const;
    bool fail(const std::string& s) const;
    // The setup screen's view of this run (setup_status.hpp).
    void begin(const char* step) const;
    void progress(int pct, int64_t done_bytes = 0, int64_t total_bytes = 0) const;
    void publish() const;

    std::string vm_, vm_dir_, root_;
    int ssh_port_;
    mutable SetupStatus st_;
    mutable std::string reims_err_;   // the last failed reims-ctl call's last line
};

} // namespace lsm::lnx
