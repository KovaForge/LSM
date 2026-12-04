#pragma once
// The LSM app's setup screen: checks this PC, picks where macOS goes, takes Apple's license, then
// runs `lsm setup` in the background and shows its progress from $LSM_ROOT/setup-status.
#include <gtk/gtk.h>

#include <functional>
#include <string>
#include <vector>

namespace lsm::launcher {

struct SetupHooks {
    // Starts `lsm <args>` detached from the window, its output appended to log. False on failure.
    std::function<bool(const std::vector<std::string>& args, const std::string& log)> spawn;
    std::function<void(const std::string& msg, bool bad)> toast;
    // "Show my apps" after setup finished.
    std::function<void()> finished;
};

GtkWidget* setup_page_new(GtkWindow* parent, SetupHooks hooks);
// Reads setup's status again and shows the matching page. Cheap; the page also polls on its own
// while it is mapped.
void setup_page_update();
// The header's subtitle while the setup screen shows.
std::string setup_page_subtitle();

// $LSM_ROOT/setup.log: `lsm setup`'s output when the app starts it.
std::string setup_log_path();

} // namespace lsm::launcher
