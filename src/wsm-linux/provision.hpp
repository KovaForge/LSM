#pragma once
// Unattended macOS setup on Linux (port of wsm-runtime's Provisioner): reims-ctl makes the VM
// and downloads macOS from Apple, then setup drives the installer's Recovery over QMP, installs
// macOS, and prepares the installed system for WSM (account, SSH key, auto-login).
#include <cstdint>
#include <string>
#include <vector>

namespace wsm::lnx {

class Provisioner {
public:
    explicit Provisioner(std::string vm = "wsm-default", int ssh_port = 2222);
    // Runs every step that isn't done yet. Returns true once macOS is ready for WSM.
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
    bool step_finish();

    void say(const std::string& s) const;
    bool fail(const std::string& s) const;

    std::string vm_, vm_dir_, root_;
    int ssh_port_;
};

// The folder holding wsm-guest/ (the scripts that run inside macOS).
std::string guest_scripts_dir();

} // namespace wsm::lnx
