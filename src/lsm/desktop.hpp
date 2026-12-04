#pragma once
// How a Mac app becomes a normal program on this Linux desktop: an entry in the app menu
// (every desktop reads ~/.local/share/applications), plus what this desktop adds on top:
// GNOME's dash (Ubuntu Dock), launchers on the desktop (KDE, Xfce, Cinnamon, MATE, Ubuntu),
// and keyboard shortcuts (Hyprland, Omarchy). Opening at login uses XDG autostart where the
// session runs it, else Hyprland's own start hook.
#include "library.hpp"

#include <string>
#include <vector>

namespace lsm::lnx {

enum class DesktopKind { Omarchy, Hyprland, Gnome, Kde, Xfce, Cinnamon, Mate, Other };

struct HostDesktop {
    std::string distro_id;       // os-release ID (omarchy, ubuntu, fedora, …)
    std::string distro_like;     // os-release ID_LIKE
    std::string distro_name;     // os-release PRETTY_NAME
    std::string desktop;         // $XDG_CURRENT_DESKTOP
    DesktopKind kind = DesktopKind::Other;
    bool hypr_lua = false;       // Hyprland reads hyprland.lua (else hyprland.conf)
    bool xdg_autostart = true;   // the session starts ~/.config/autostart entries
    bool can_pin = false;        // GNOME Shell favorites (the dash, Ubuntu Dock)
    bool can_desktop_icon = false;
    bool can_shortcut = false;   // Hyprland key bindings
    std::string apps_dir;        // where menu entries go
    std::string desktop_dir;     // the desktop folder (XDG_DESKTOP_DIR)
    std::string hypr_file;       // the Hyprland file LSM manages (lsm.lua or lsm.conf)
    std::string launcher_keys;   // Hyprland: the keys bound to the app launcher ("Super+Alt+Space")

    std::string kind_name() const;     // "Omarchy", "GNOME", …
    std::string menu_name() const;     // what users call the app menu here ("Walker", "Activities", …)
    std::string pin_name() const;      // "the dash" or "Ubuntu Dock"
};

HostDesktop detect_desktop();

// What LSM set up for one app.
struct AppIntegration {
    bool menu = false;
    bool pinned = false;
    bool desktop_icon = false;
    bool login = false;            // opens when you log in
    std::string shortcut;          // "SUPER + ALT + X", or empty
};

AppIntegration integration(const HostDesktop& d, const std::string& id);

// Each returns false with *err set when it can't. A null app (not in the catalog) uses the id
// as its name.
bool set_menu(const HostDesktop& d, const std::string& id, const MacApp* app, bool on, std::string& err);
bool set_pinned(const HostDesktop& d, const std::string& id, const MacApp* app, bool on, std::string& err);
bool set_desktop_icon(const HostDesktop& d, const std::string& id, const MacApp* app, bool on, std::string& err);
bool set_login(const HostDesktop& d, const std::string& id, bool on, std::string& err);
// keys: "SUPER + ALT + X" (modifiers SUPER, SHIFT, CTRL, ALT, then one key), empty to remove.
bool set_shortcut(const HostDesktop& d, const std::string& id, const MacApp* app, const std::string& keys, std::string& err);
// Normalizes a shortcut ("super+shift+x" -> "SUPER + ALT + X"); empty when it isn't one.
std::string normalize_shortcut(const std::string& keys);
// Another Hyprland binding on the same keys (its description or command), or empty. Bindings
// that open ignore_id don't count.
std::string shortcut_conflict(const std::string& keys, const std::string& ignore_id = "");
// Rewrites the menu and desktop entries that exist with the apps' current names and icons, and
// the command that runs this LSM. Returns how many it rewrote.
int update_entries(const HostDesktop& d, const std::vector<MacApp>& apps);

// Start macOS (with no app) when you log in, so apps open in seconds.
bool start_at_login();
bool set_start_at_login(const HostDesktop& d, bool on, std::string& err);

// The command that launchers run: the AppImage when running from one, else the lsm next to
// this binary, else lsm on PATH.
std::string lsm_command();

} // namespace lsm::lnx
