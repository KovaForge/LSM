#include "setup_page.hpp"

#include "library.hpp"
#include "setup_status.hpp"
#include "util.hpp"

#include <signal.h>
#include <grp.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
using namespace lsm::lnx;

namespace lsm::launcher {

namespace {

int64_t wall_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

struct StepRow {
    GtkWidget* icon = nullptr;
    GtkWidget* spinner = nullptr;
    GtkWidget* title = nullptr;
};

struct Page {
    GtkWindow* parent = nullptr;
    SetupHooks hooks;
    GtkWidget* root = nullptr;
    GtkWidget* stack = nullptr;

    // Check page.
    GtkWidget* checks = nullptr;
    GtkWidget* check_next = nullptr;
    bool checks_blocking = false;

    // Folder and license page.
    std::string vm_dir;
    GtkWidget* vm_path = nullptr;
    GtkWidget* vm_free = nullptr;
    GtkWidget* dl_path = nullptr;
    GtkWidget* dl_free = nullptr;
    GtkWidget* space_warn = nullptr;
    GtkWidget* change_btn = nullptr;
    GtkWidget* license = nullptr;
    GtkWidget* start_btn = nullptr;

    // Progress page.
    GtkWidget* p_title = nullptr;
    GtkWidget* p_sub = nullptr;
    std::vector<StepRow> rows;
    GtkWidget* cur_title = nullptr;
    GtkWidget* cur_about = nullptr;
    GtkWidget* bar = nullptr;
    GtkWidget* bar_text = nullptr;
    GtkWidget* detail = nullptr;
    GtkWidget* error_box = nullptr;
    GtkWidget* error_text = nullptr;
    GtkWidget* retry_btn = nullptr;
    GtkWidget* folder_btn = nullptr;
    GtkWidget* stop_btn = nullptr;
    GtkWidget* done_btn = nullptr;
    GtkWidget* where_vm = nullptr;
    GtkWidget* where_dl = nullptr;
    GtkWidget* log_view = nullptr;
    GtkWidget* note = nullptr;

    int64_t launched_ms = 0;          // when this window started `lsm setup`
    std::deque<std::pair<int64_t, int64_t>> samples;   // (ms, downloaded bytes) for speed and ETA
    std::string subtitle = "macOS isn't set up yet";
    guint timer = 0;
};

Page* P = nullptr;

void fill_checks();
void fill_checks_soon();

GtkWidget* lbl(const std::string& text, const char* css = nullptr, float xalign = 0.0f) {
    GtkWidget* l = gtk_label_new(text.c_str());
    gtk_label_set_xalign(GTK_LABEL(l), xalign);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    if (css) gtk_widget_add_css_class(l, css);
    return l;
}

// A state mark as text, so it looks the same under every icon theme (and with none).
GtkWidget* mark(const char* glyph, const char* css) {
    GtkWidget* l = gtk_label_new(glyph);
    gtk_widget_add_css_class(l, "lsm-mark");
    if (css) gtk_widget_add_css_class(l, css);
    gtk_widget_set_size_request(l, 18, -1);
    return l;
}
void set_mark(GtkWidget* l, const char* glyph, const char* css) {
    gtk_label_set_text(GTK_LABEL(l), glyph);
    for (const char* c : {"lsm-ok", "lsm-bad", "lsm-warn", "lsm-dim"}) gtk_widget_remove_css_class(l, c);
    if (css) gtk_widget_add_css_class(l, css);
}

GtkWidget* vbox(int spacing) { return gtk_box_new(GTK_ORIENTATION_VERTICAL, spacing); }
GtkWidget* hbox(int spacing) { return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing); }

void open_folder(const std::string& path) {
    std::string p = path;
    std::error_code ec;
    while (!p.empty() && !fs::exists(p, ec)) p = fs::path(p).parent_path().string();
    if (p.empty()) return;
    char* uri = g_filename_to_uri(p.c_str(), nullptr, nullptr);
    if (uri) { gtk_show_uri(P->parent, uri, GDK_CURRENT_TIME); g_free(uri); }
}

std::string duration(int64_t s) {
    if (s < 60) return std::to_string(std::max<int64_t>(s, 1)) + " s";
    if (s < 3600) return std::to_string((s + 30) / 60) + " min";
    return std::to_string(s / 3600) + " h " + std::to_string((s % 3600) / 60) + " min";
}

std::string tail_of(const std::string& path, size_t max_bytes) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    f.seekg(0, std::ios::end);
    const std::streamoff size = f.tellg();
    const std::streamoff from = size > static_cast<std::streamoff>(max_bytes) ? size - static_cast<std::streamoff>(max_bytes) : 0;
    f.seekg(from);
    std::string s(static_cast<size_t>(size - from), '\0');
    f.read(s.data(), static_cast<std::streamsize>(s.size()));
    if (from > 0) if (auto nl = s.find('\n'); nl != std::string::npos) s.erase(0, nl + 1);
    return s;
}

std::string last_line(const std::string& text) {
    std::string t = text;
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
    auto nl = t.rfind('\n');
    return nl == std::string::npos ? t : t.substr(nl + 1);
}

// ---------------------------------------------------------------------------------------------
// Page 1: this PC.

struct Check {
    bool ok;
    bool blocking;     // setup can't run without it
    std::string title, sub;
    std::string action = {};   // a button that fixes it: "reims" or "kvm"
    bool busy = false;         // being fixed right now
};

// $LSM_ROOT/prepare-status, written by lsm-prepare.sh.
struct PrepareStatus {
    bool have = false;
    std::string state, text;
    pid_t pid = 0;
};

PrepareStatus read_prepare_status() {
    PrepareStatus ps;
    std::ifstream f(lsm_root() + "/prepare-status");
    for (std::string line; std::getline(f, line);) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "state") ps.state = v;
        else if (k == "text") ps.text = v;
        else if (k == "pid") ps.pid = static_cast<pid_t>(std::atoi(v.c_str()));
        ps.have = true;
    }
    if (ps.state == "running" && (ps.pid <= 0 || kill(ps.pid, 0) != 0)) { ps.state = "failed"; ps.text = "Installing Reims stopped."; }
    return ps;
}

std::string prepare_log_path() { return lsm_root() + "/prepare.log"; }

void install_reims() {
    std::error_code ec;
    fs::create_directories(lsm_root(), ec);
    { std::ofstream log(prepare_log_path(), std::ios::app); log << "\n---- started from the LSM app ----\n"; }
    if (!P->hooks.spawn({"prepare"}, prepare_log_path())) P->hooks.toast("Couldn't start lsm prepare.", true);
    fill_checks_soon();
}

// Adds you to the kvm group. A window asks for the password (polkit); the group counts after the next login.
void fix_kvm() {
    const char* user = g_get_user_name();
    const char* argv[] = {"pkexec", "usermod", "-aG", "kvm", user, nullptr};
    GError* err = nullptr;
    gint status = 0;
    if (!g_spawn_sync(nullptr, const_cast<char**>(argv), nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr, &status, &err) ||
        !g_spawn_check_wait_status(status, nullptr)) {
        P->hooks.toast("Couldn't add you to the kvm group. Run: sudo usermod -aG kvm $USER", true);
        if (err) g_error_free(err);
    } else {
        P->hooks.toast("Done. Log out and back in, then open LSM again.", false);
    }
    fill_checks_soon();
}

std::vector<Check> run_checks() {
    std::vector<Check> c;
    const bool kvm = access("/dev/kvm", R_OK | W_OK) == 0;
    c.push_back({kvm, true, "Virtualization (KVM)",
                 kvm ? "/dev/kvm is usable."
                     : fs::exists("/dev/kvm") ? "/dev/kvm exists, but you can't use it. Add yourself to the kvm group "
                                                "(sudo usermod -aG kvm $USER), then log out and in."
                                              : "/dev/kvm is missing. Turn on virtualization (VT-x or AMD-V) in the "
                                                "firmware settings and load the kvm module.",
                 !kvm && fs::exists("/dev/kvm") && getgrnam("kvm") ? "kvm" : ""});
    struct utsname un{};
    uname(&un);
    int kmaj = 0, kmin = 0;
    std::sscanf(un.release, "%d.%d", &kmaj, &kmin);
    const bool kernel = kmaj > 7 || (kmaj == 7 && kmin >= 2);
    c.push_back({kernel, true, "Linux kernel",
                 kernel ? std::string("Linux ") + un.release + "."
                        : std::string("This PC runs Linux ") + un.release + ". macOS needs Linux 7.2 or newer. "
                          "Update the kernel with your distro's updater, restart, then open LSM again."});
    std::string reims = reims_ctl_bin();
    bool have_reims = reims.find('/') != std::string::npos ? access(reims.c_str(), X_OK) == 0 : false;
    if (!have_reims) {
        if (char* p = g_find_program_in_path(reims.c_str())) { reims = p; have_reims = true; g_free(p); }
    }
    const PrepareStatus ps = read_prepare_status();
    const bool installing = !have_reims && ps.state == "running";
    std::string reims_sub = reims + " runs the macOS VM.";
    if (!have_reims)
        reims_sub = installing ? ps.text + ". You can close this window; it keeps going."
                  : ps.state == "failed" ? "That didn't work: " + ps.text
                  : "LSM runs macOS through Reims, which has to be built on this PC once. It takes 20 to 60 minutes "
                    "and asks for your password.";
    c.push_back({have_reims, true, "Reims (runs macOS)", reims_sub, have_reims || installing ? "" : "reims", installing});
    const std::string guest = guest_scripts_dir() + "/provision/lsm-offline-setup.sh";
    const bool have_guest = fs::exists(guest);
    c.push_back({have_guest, true, "LSM's macOS scripts",
                 have_guest ? guest_scripts_dir() : "Not found next to LSM. Reinstall LSM."});
    long mem_kb = 0;
    {
        std::ifstream f("/proc/meminfo");
        std::string k;
        long v;
        while (f >> k >> v) { if (k == "MemTotal:") { mem_kb = v; break; } f.ignore(256, '\n'); }
    }
    const double gb = mem_kb / 1024.0 / 1024.0;
    char mem[96];
    std::snprintf(mem, sizeof mem, "%.0f GB. macOS takes 6 GB of it while it runs.", gb);
    c.push_back({gb >= 11.5, false, "Memory", gb >= 11.5 ? std::string(mem) : std::string(mem) + " Less than 12 GB makes the PC slow while macOS runs."});
    const unsigned cores = std::thread::hardware_concurrency();
    c.push_back({cores >= 6, false, "Processor", std::to_string(cores) + " threads. macOS takes 4." +
                 (cores >= 6 ? "" : " With fewer than 6, the PC slows down while macOS runs.")});
    const bool ssh = g_find_program_in_path("ssh-keygen") != nullptr;
    c.push_back({ssh, true, "OpenSSH", ssh ? "LSM talks to macOS over SSH." : "Install openssh (ssh and ssh-keygen)."});
    return c;
}

GtkWidget* check_row(const Check& c) {
    GtkWidget* r = hbox(12);
    gtk_widget_add_css_class(r, "lsm-setup-row");
    GtkWidget* icon = mark(c.ok ? "✓" : c.blocking ? "✕" : "!", c.ok ? "lsm-ok" : c.blocking ? "lsm-bad" : "lsm-warn");
    gtk_widget_set_valign(icon, GTK_ALIGN_START);
    gtk_widget_set_margin_top(icon, 2);
    gtk_box_append(GTK_BOX(r), icon);
    GtkWidget* t = vbox(2);
    gtk_widget_set_hexpand(t, TRUE);
    gtk_box_append(GTK_BOX(t), lbl(c.title, "title"));
    gtk_box_append(GTK_BOX(t), lbl(c.sub, "sub"));
    gtk_box_append(GTK_BOX(r), t);
    if (c.busy) {
        GtkWidget* sp = gtk_spinner_new();
        gtk_spinner_start(GTK_SPINNER(sp));
        gtk_widget_set_valign(sp, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(r), sp);
    } else if (!c.action.empty()) {
        const bool again = c.action == "reims" && read_prepare_status().state == "failed";
        GtkWidget* b = gtk_button_new_with_label(c.action == "kvm" ? "Fix it" : again ? "Try again" : "Install");
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        gtk_widget_add_css_class(b, "suggested-action");
        if (c.action == "kvm") g_signal_connect(b, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) { fix_kvm(); }), nullptr);
        else g_signal_connect(b, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) { install_reims(); }), nullptr);
        gtk_box_append(GTK_BOX(r), b);
    }
    return r;
}

void fill_checks() {
    while (GtkWidget* ch = gtk_widget_get_first_child(P->checks)) gtk_box_remove(GTK_BOX(P->checks), ch);
    const auto checks = run_checks();
    P->checks_blocking = false;
    for (const auto& c : checks) {
        gtk_box_append(GTK_BOX(P->checks), check_row(c));
        if (!c.ok && c.blocking) P->checks_blocking = true;
    }
    gtk_widget_set_sensitive(P->check_next, !P->checks_blocking);
    gtk_button_set_label(GTK_BUTTON(P->check_next), P->checks_blocking ? "Fix the red items first" : "Continue");
}

void fill_checks_soon() {
    g_timeout_add(400, [](gpointer) -> gboolean { fill_checks(); return G_SOURCE_REMOVE; }, nullptr);
}

// ---------------------------------------------------------------------------------------------
// Page 2: where macOS goes, and Apple's license.

void fill_folder() {
    const std::string dl = reims_installers_dir();
    gtk_label_set_text(GTK_LABEL(P->vm_path), P->vm_dir.c_str());
    gtk_label_set_text(GTK_LABEL(P->dl_path), dl.c_str());
    const int64_t have = downloaded_bytes();
    gtk_label_set_text(GTK_LABEL(P->vm_free), ("Free: " + human_bytes(free_bytes(P->vm_dir)) + " · macOS needs about " +
                                               human_bytes(kDiskBytes)).c_str());
    std::string dls = "Free: " + human_bytes(free_bytes(dl)) + " · the download is about 19.7 GB";
    if (have > 0) dls += " · " + human_bytes(have) + " already here";
    gtk_label_set_text(GTK_LABEL(P->dl_free), dls.c_str());
    const std::string why = space_problem(P->vm_dir);
    gtk_label_set_text(GTK_LABEL(P->space_warn), why.c_str());
    gtk_widget_set_visible(P->space_warn, !why.empty());
    gtk_widget_set_sensitive(P->start_btn, gtk_check_button_get_active(GTK_CHECK_BUTTON(P->license)) && why.empty());
}

void pick_folder() {
    GtkFileChooserNative* fc = gtk_file_chooser_native_new("Where should macOS go?", P->parent,
        GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, "Choose", "Cancel");
    std::string start = fs::path(P->vm_dir).parent_path().string();
    std::error_code ec;
    while (!start.empty() && !fs::exists(start, ec)) start = fs::path(start).parent_path().string();
    if (!start.empty()) {
        GFile* f = g_file_new_for_path(start.c_str());
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(fc), f, nullptr);
        g_object_unref(f);
    }
    g_signal_connect(fc, "response", G_CALLBACK(+[](GtkNativeDialog* d, int resp, gpointer) {
        if (resp == GTK_RESPONSE_ACCEPT) {
            GFile* f = gtk_file_chooser_get_file(GTK_FILE_CHOOSER(d));
            if (char* p = f ? g_file_get_path(f) : nullptr) {
                // macOS gets a folder of its own inside the one picked.
                P->vm_dir = (fs::path(p) / "lsm-macos").string();
                g_free(p);
            }
            if (f) g_object_unref(f);
            fill_folder();
        }
        g_object_unref(d);
    }), nullptr);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(fc));
}

// ---------------------------------------------------------------------------------------------
// Page 3: progress.

void start_setup() {
    std::vector<std::string> args{"setup", "--accept-license"};
    // The folder only counts before macOS exists; afterwards setup reuses it wherever it is.
    if (!fs::exists(vm_dir(default_vm()) + "/vm.toml")) args.insert(args.end(), {"--vm-dir", P->vm_dir});
    std::error_code ec;
    fs::create_directories(lsm_root(), ec);
    {
        std::ofstream log(setup_log_path(), std::ios::app);
        log << "\n---- setup started from the LSM app ----\n";
    }
    if (!P->hooks.spawn(args, setup_log_path())) {
        P->hooks.toast("Couldn't start lsm setup.", true);
        return;
    }
    P->launched_ms = wall_ms();
    P->samples.clear();
    gtk_stack_set_visible_child_name(GTK_STACK(P->stack), "progress");
    setup_page_update();
}

void stop_setup() {
    SetupStatus st;
    if (!read_setup_status(st) || !setup_alive(st)) { setup_page_update(); return; }
    GtkWidget* d = gtk_message_dialog_new(P->parent, GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
                                          "Stop setting up macOS?");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d),
        "What's done stays done: the download keeps what it has, and Continue picks up from there.");
    gtk_dialog_add_buttons(GTK_DIALOG(d), "Keep going", GTK_RESPONSE_CANCEL, "Stop", GTK_RESPONSE_ACCEPT, nullptr);
    gtk_widget_add_css_class(gtk_dialog_get_widget_for_response(GTK_DIALOG(d), GTK_RESPONSE_ACCEPT), "destructive-action");
    g_signal_connect(d, "response", G_CALLBACK(+[](GtkDialog* d, int resp, gpointer) {
        if (resp == GTK_RESPONSE_ACCEPT) {
            SetupStatus st;
            if (read_setup_status(st) && setup_alive(st)) {
                // setup, reims-ctl and the download share setup's process group. QEMU runs in a
                // session of its own, so a VM that is installing keeps going.
                const pid_t pg = getpgid(st.pid);
                if (pg > 1 && pg != getpgrp()) kill(-pg, SIGTERM);
                else kill(st.pid, SIGTERM);
            }
            P->launched_ms = 0;
            g_timeout_add(600, [](gpointer) -> gboolean { setup_page_update(); return G_SOURCE_REMOVE; }, nullptr);
        }
        gtk_window_destroy(GTK_WINDOW(d));
    }), nullptr);
    gtk_window_present(GTK_WINDOW(d));
}

void set_row(StepRow& r, int state) {   // 0 waiting, 1 now, 2 done, 3 failed
    gtk_widget_set_visible(r.spinner, state == 1);
    if (state == 1) gtk_spinner_start(GTK_SPINNER(r.spinner)); else gtk_spinner_stop(GTK_SPINNER(r.spinner));
    gtk_widget_set_visible(r.icon, state != 1);
    set_mark(r.icon, state == 2 ? "✓" : state == 3 ? "✕" : "○", state == 2 ? "lsm-ok" : state == 3 ? "lsm-bad" : "lsm-dim");
    for (const char* c : {"lsm-now", "lsm-dim"}) gtk_widget_remove_css_class(r.title, c);
    if (state == 1 || state == 3) gtk_widget_add_css_class(r.title, "lsm-now");
    if (state == 0) gtk_widget_add_css_class(r.title, "lsm-dim");
}

void show_progress(const SetupStatus& st, bool have, bool alive) {
    const auto& steps = setup_steps();
    const bool launching = !alive && P->launched_ms && (!have || st.started_ms < P->launched_ms - 2000);
    const bool started_late = launching && wall_ms() - P->launched_ms > 10000;   // never wrote a status
    const bool done = have && st.state == "done";
    const bool failed = (have && st.state == "failed" && !launching) || started_late;
    const bool stopped = have && st.state == "running" && !alive && !launching;
    const bool running = alive || (launching && !started_late);

    const int cur = have && !launching ? st.step : 0;
    for (int i = 0; i < static_cast<int>(steps.size()); ++i)
        set_row(P->rows[i], done || i < cur ? 2 : i > cur ? 0 : failed ? 3 : running ? 1 : 0);

    const SetupStep& s = steps[cur];
    std::string title = done ? "macOS is ready" : failed ? "Setup stopped with a problem" : stopped ? "Setup is paused" : "Setting up macOS";
    gtk_label_set_text(GTK_LABEL(P->p_title), title.c_str());
    std::string sub;
    if (running && have && st.started_ms && !launching) sub = "Running for " + duration((wall_ms() - st.started_ms) / 1000) + " · usually one to two hours in all";
    else if (running) sub = "Starting…";
    else if (stopped) sub = "Continue picks up where it stopped.";
    else if (done) sub = "Your Mac apps open from here, from the app menu and from the dock.";
    gtk_label_set_text(GTK_LABEL(P->p_sub), sub.c_str());

    gtk_label_set_text(GTK_LABEL(P->cur_title), done ? "All done" : (std::to_string(cur + 1) + " of " + std::to_string(steps.size()) + " · " + s.title).c_str());
    gtk_label_set_text(GTK_LABEL(P->cur_about), done ? "LSM hides macOS's own screen. You only see the windows of the apps you open." : s.about);

    // The bar: the download's bytes, else the step's percent, else a pulse while it runs.
    std::string bt;
    if (done) {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(P->bar), 1.0);
    } else if (have && !launching && st.pct >= 0) {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(P->bar), st.pct / 100.0);
        if (st.total_bytes > 0) {
            const int64_t now = wall_ms();
            if (P->samples.empty() || P->samples.back().second != st.done_bytes) P->samples.emplace_back(now, st.done_bytes);
            while (P->samples.size() > 2 && now - P->samples.front().first > 20000) P->samples.pop_front();
            bt = human_bytes(st.done_bytes) + " of " + human_bytes(st.total_bytes);
            if (running && P->samples.size() >= 2) {
                const auto& a = P->samples.front();
                const auto& b = P->samples.back();
                const double secs = (b.first - a.first) / 1000.0;
                if (secs >= 2 && b.second > a.second) {
                    const double rate = (b.second - a.second) / secs;
                    bt += " · " + human_bytes(static_cast<int64_t>(rate)) + "/s · about " +
                          duration(static_cast<int64_t>((st.total_bytes - st.done_bytes) / rate)) + " left";
                }
            }
        } else {
            bt = std::to_string(st.pct) + "%";
        }
    } else if (running) {
        gtk_progress_bar_pulse(GTK_PROGRESS_BAR(P->bar));
    } else {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(P->bar), 0);
    }
    gtk_label_set_text(GTK_LABEL(P->bar_text), bt.c_str());
    gtk_widget_set_visible(P->bar, !failed && !stopped);
    gtk_widget_set_visible(P->bar_text, !bt.empty() && !failed);

    std::string det = have && !launching ? st.detail : "";
    gtk_label_set_text(GTK_LABEL(P->detail), det.c_str());
    gtk_widget_set_visible(P->detail, !det.empty() && !done && !failed);

    std::string err;
    if (started_late) err = "Setup didn't start. " + last_line(tail_of(setup_log_path(), 4096));
    else if (failed) err = st.error;
    gtk_label_set_text(GTK_LABEL(P->error_text), err.c_str());
    gtk_widget_set_visible(P->error_box, failed);

    gtk_button_set_label(GTK_BUTTON(P->retry_btn), failed ? "Try again" : "Continue setup");
    gtk_widget_set_visible(P->retry_btn, failed || stopped);
    // Another folder only while macOS doesn't exist yet.
    gtk_widget_set_visible(P->folder_btn, (failed || stopped) && !fs::exists(vm_dir(default_vm()) + "/vm.toml"));
    gtk_widget_set_visible(P->stop_btn, running && !launching);
    gtk_widget_set_visible(P->done_btn, done);
    gtk_widget_set_visible(P->note, running);

    const std::string vmd = have && !st.vm_dir.empty() ? st.vm_dir : vm_dir(default_vm());
    const std::string dld = have && !st.download_dir.empty() ? st.download_dir : reims_installers_dir();
    gtk_label_set_text(GTK_LABEL(P->where_vm), vmd.c_str());
    gtk_label_set_text(GTK_LABEL(P->where_dl), dld.c_str());

    // The log, when it changed (keeps the reader's scroll position otherwise).
    const std::string log = tail_of(setup_log_path(), 24 * 1024);
    GtkTextBuffer* buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(P->log_view));
    GtkTextIter a, b;
    gtk_text_buffer_get_bounds(buf, &a, &b);
    char* old = gtk_text_buffer_get_text(buf, &a, &b, FALSE);
    if (log != old) {
        gtk_text_buffer_set_text(buf, log.c_str(), -1);
        gtk_text_buffer_get_end_iter(buf, &b);
        GtkTextMark* m = gtk_text_buffer_create_mark(buf, nullptr, &b, FALSE);
        gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(P->log_view), m);
        gtk_text_buffer_delete_mark(buf, m);
    }
    g_free(old);

    if (done) P->subtitle = "macOS is ready";
    else if (failed) P->subtitle = "Setup stopped with a problem";
    else if (stopped) P->subtitle = "Setup is paused";
    else if (have && st.total_bytes > 0 && st.pct >= 0 && cur == 0) P->subtitle = "Downloading macOS · " + std::to_string(st.pct) + "%";
    else P->subtitle = "Setting up macOS · step " + std::to_string(cur + 1) + " of " + std::to_string(steps.size());
}

// ---------------------------------------------------------------------------------------------

GtkWidget* page_frame(GtkWidget* content) {
    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    GtkWidget* clamp = vbox(0);
    for (auto m : {&gtk_widget_set_margin_top, &gtk_widget_set_margin_bottom}) (*m)(clamp, 24);
    for (auto m : {&gtk_widget_set_margin_start, &gtk_widget_set_margin_end}) (*m)(clamp, 40);
    gtk_box_append(GTK_BOX(clamp), content);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), clamp);
    return scroll;
}

// "Step 2 of 3" over three segments, the finished ones filled.
GtkWidget* step_header(int step) {
    GtkWidget* col = vbox(6);
    GtkWidget* segs = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    for (int i = 1; i <= 3; ++i) {
        GtkWidget* seg = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_set_size_request(seg, 28, 4);
        gtk_widget_add_css_class(seg, i <= step ? "lsm-seg-on" : "lsm-seg");
        gtk_box_append(GTK_BOX(segs), seg);
    }
    gtk_widget_set_halign(segs, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(col), segs);
    gtk_box_append(GTK_BOX(col), lbl("Step " + std::to_string(step) + " of 3", "lsm-eyebrow"));
    return col;
}

GtkWidget* heading(GtkWidget* box, int step, const std::string& title, const std::string& sub, GtkWidget** title_out = nullptr, GtkWidget** sub_out = nullptr) {
    gtk_box_append(GTK_BOX(box), step_header(step));
    GtkWidget* t = lbl(title, "lsm-setup-title");
    gtk_box_append(GTK_BOX(box), t);
    GtkWidget* s = lbl(sub, "lsm-setup-sub");
    gtk_box_append(GTK_BOX(box), s);
    if (title_out) *title_out = t;
    if (sub_out) *sub_out = s;
    return t;
}

GtkWidget* path_row(const char* label, GtkWidget** path_out, GtkWidget** sub_out, GtkWidget* button) {
    GtkWidget* r = hbox(12);
    gtk_widget_add_css_class(r, "lsm-setup-row");
    GtkWidget* k = lbl(label, "lsm-key");
    gtk_widget_set_size_request(k, 130, -1);
    gtk_widget_set_valign(k, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(r), k);
    GtkWidget* t = vbox(2);
    gtk_widget_set_hexpand(t, TRUE);
    *path_out = lbl("", "lsm-mono");
    gtk_label_set_selectable(GTK_LABEL(*path_out), TRUE);
    gtk_widget_set_focusable(*path_out, FALSE);   // else it takes focus and shows as selected
    gtk_box_append(GTK_BOX(t), *path_out);
    if (sub_out) { *sub_out = lbl("", "sub"); gtk_box_append(GTK_BOX(t), *sub_out); }
    gtk_box_append(GTK_BOX(r), t);
    if (button) { gtk_widget_set_valign(button, GTK_ALIGN_CENTER); gtk_box_append(GTK_BOX(r), button); }
    return r;
}

GtkWidget* button(const char* text, const char* css, GCallback cb) {
    GtkWidget* b = gtk_button_new_with_label(text);
    if (css) gtk_widget_add_css_class(b, css);
    g_signal_connect(b, "clicked", cb, nullptr);
    return b;
}

GtkWidget* build_check_page() {
    GtkWidget* box = vbox(6);
    heading(box, 1, "Set up macOS",
            "LSM downloads macOS from Apple and installs it in a virtual machine, without you doing anything. "
            "It takes one to two hours, and you can keep using your PC. First, a quick check of this PC.");
    P->checks = vbox(0);
    gtk_widget_set_margin_top(P->checks, 14);
    gtk_box_append(GTK_BOX(box), P->checks);
    GtkWidget* actions = hbox(8);
    gtk_widget_set_margin_top(actions, 18);
    gtk_widget_set_halign(actions, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(actions), button("Check again", nullptr, G_CALLBACK(+[](GtkButton*, gpointer) { fill_checks(); })));
    P->check_next = button("Continue", "suggested-action", G_CALLBACK(+[](GtkButton*, gpointer) {
        fill_folder();
        gtk_stack_set_visible_child_name(GTK_STACK(P->stack), "folder");
    }));
    gtk_box_append(GTK_BOX(actions), P->check_next);
    gtk_box_append(GTK_BOX(box), actions);
    return page_frame(box);
}

GtkWidget* build_folder_page() {
    GtkWidget* box = vbox(6);
    heading(box, 2, "Where macOS goes",
            "macOS's virtual disk grows to about 60 GB. Pick a drive with room to spare. The download is kept, "
            "so a second setup doesn't download it again.");
    GtkWidget* rows = vbox(0);
    gtk_widget_set_margin_top(rows, 14);
    P->change_btn = button("Change…", nullptr, G_CALLBACK(+[](GtkButton*, gpointer) { pick_folder(); }));
    gtk_box_append(GTK_BOX(rows), path_row("macOS", &P->vm_path, &P->vm_free, P->change_btn));
    gtk_box_append(GTK_BOX(rows), path_row("Download", &P->dl_path, &P->dl_free,
        button("Open", nullptr, G_CALLBACK(+[](GtkButton*, gpointer) { open_folder(reims_installers_dir()); }))));
    gtk_box_append(GTK_BOX(box), rows);
    P->space_warn = lbl("", "lsm-bad");
    gtk_widget_set_margin_top(P->space_warn, 8);
    gtk_box_append(GTK_BOX(box), P->space_warn);

    gtk_box_append(GTK_BOX(box), lbl("Apple's license", "lsm-heading"));
    gtk_box_append(GTK_BOX(box), lbl("macOS comes from Apple under its Software License Agreement. "
                                     "Read it before you continue.", "sub"));
    GtkWidget* link = gtk_link_button_new_with_label("https://www.apple.com/legal/sla/", "apple.com/legal/sla");
    gtk_widget_set_halign(link, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(box), link);
    P->license = gtk_check_button_new_with_label("I have read and accept Apple's macOS Software License Agreement");
    g_signal_connect(P->license, "toggled", G_CALLBACK(+[](GtkCheckButton*, gpointer) { fill_folder(); }), nullptr);
    gtk_box_append(GTK_BOX(box), P->license);

    GtkWidget* actions = hbox(8);
    gtk_widget_set_margin_top(actions, 18);
    gtk_widget_set_halign(actions, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(actions), button("Back", nullptr, G_CALLBACK(+[](GtkButton*, gpointer) {
        gtk_stack_set_visible_child_name(GTK_STACK(P->stack), "check");
    })));
    P->start_btn = button("Download and install macOS", "suggested-action", G_CALLBACK(+[](GtkButton*, gpointer) { start_setup(); }));
    gtk_box_append(GTK_BOX(actions), P->start_btn);
    gtk_box_append(GTK_BOX(box), actions);
    return page_frame(box);
}

GtkWidget* build_progress_page() {
    GtkWidget* box = vbox(6);
    heading(box, 3, "Setting up macOS", "", &P->p_title, &P->p_sub);

    GtkWidget* cols = hbox(28);
    gtk_widget_set_margin_top(cols, 16);
    GtkWidget* list = vbox(2);
    gtk_widget_set_size_request(list, 210, -1);
    for (const auto& s : setup_steps()) {
        StepRow r;
        GtkWidget* row = hbox(10);
        gtk_widget_add_css_class(row, "lsm-step");
        r.icon = mark("○", "lsm-dim");
        r.spinner = gtk_spinner_new();
        gtk_box_append(GTK_BOX(row), r.icon);
        gtk_box_append(GTK_BOX(row), r.spinner);
        r.title = lbl(s.title);
        gtk_box_append(GTK_BOX(row), r.title);
        gtk_box_append(GTK_BOX(list), row);
        P->rows.push_back(r);
    }
    gtk_box_append(GTK_BOX(cols), list);

    GtkWidget* cur = vbox(8);
    gtk_widget_set_hexpand(cur, TRUE);
    P->cur_title = lbl("", "lsm-cur-title");
    gtk_box_append(GTK_BOX(cur), P->cur_title);
    P->cur_about = lbl("", "sub");
    gtk_box_append(GTK_BOX(cur), P->cur_about);
    P->bar = gtk_progress_bar_new();
    gtk_progress_bar_set_pulse_step(GTK_PROGRESS_BAR(P->bar), 0.08);
    gtk_widget_set_margin_top(P->bar, 6);
    gtk_box_append(GTK_BOX(cur), P->bar);
    P->bar_text = lbl("", "lsm-mono");
    gtk_box_append(GTK_BOX(cur), P->bar_text);
    P->detail = lbl("", "lsm-detail");
    gtk_label_set_ellipsize(GTK_LABEL(P->detail), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_wrap(GTK_LABEL(P->detail), FALSE);
    gtk_box_append(GTK_BOX(cur), P->detail);

    P->error_box = vbox(6);
    gtk_widget_add_css_class(P->error_box, "lsm-error");
    P->error_text = lbl("", nullptr);
    gtk_label_set_selectable(GTK_LABEL(P->error_text), TRUE);
    gtk_widget_set_focusable(P->error_text, FALSE);
    gtk_box_append(GTK_BOX(P->error_box), P->error_text);
    gtk_box_append(GTK_BOX(cur), P->error_box);

    GtkWidget* actions = hbox(8);
    gtk_widget_set_margin_top(actions, 8);
    P->retry_btn = button("Try again", "suggested-action", G_CALLBACK(+[](GtkButton*, gpointer) { start_setup(); }));
    gtk_box_append(GTK_BOX(actions), P->retry_btn);
    P->folder_btn = button("Change folder", nullptr, G_CALLBACK(+[](GtkButton*, gpointer) {
        fill_folder();
        gtk_stack_set_visible_child_name(GTK_STACK(P->stack), "folder");
    }));
    gtk_box_append(GTK_BOX(actions), P->folder_btn);
    P->stop_btn = button("Stop", nullptr, G_CALLBACK(+[](GtkButton*, gpointer) { stop_setup(); }));
    gtk_box_append(GTK_BOX(actions), P->stop_btn);
    P->done_btn = button("Show my Mac apps", "suggested-action", G_CALLBACK(+[](GtkButton*, gpointer) {
        if (P->hooks.finished) P->hooks.finished();
    }));
    gtk_box_append(GTK_BOX(actions), P->done_btn);
    gtk_box_append(GTK_BOX(cur), actions);
    P->note = lbl("You can close this window. Setup keeps running, and LSM shows where it is when you open it again.", "sub");
    gtk_widget_set_margin_top(P->note, 6);
    gtk_box_append(GTK_BOX(cur), P->note);
    gtk_box_append(GTK_BOX(cols), cur);
    gtk_box_append(GTK_BOX(box), cols);

    gtk_box_append(GTK_BOX(box), lbl("Files", "lsm-heading"));
    GtkWidget* files = vbox(0);
    gtk_box_append(GTK_BOX(files), path_row("macOS", &P->where_vm, nullptr,
        button("Open", nullptr, G_CALLBACK(+[](GtkButton*, gpointer) { open_folder(gtk_label_get_text(GTK_LABEL(P->where_vm))); }))));
    gtk_box_append(GTK_BOX(files), path_row("Download", &P->where_dl, nullptr,
        button("Open", nullptr, G_CALLBACK(+[](GtkButton*, gpointer) { open_folder(gtk_label_get_text(GTK_LABEL(P->where_dl))); }))));
    GtkWidget* logp = nullptr;
    gtk_box_append(GTK_BOX(files), path_row("Log", &logp, nullptr,
        button("Open", nullptr, G_CALLBACK(+[](GtkButton*, gpointer) {
            char* uri = g_filename_to_uri(setup_log_path().c_str(), nullptr, nullptr);
            if (uri) { gtk_show_uri(P->parent, uri, GDK_CURRENT_TIME); g_free(uri); }
        }))));
    gtk_label_set_text(GTK_LABEL(logp), setup_log_path().c_str());
    gtk_box_append(GTK_BOX(box), files);

    GtkWidget* exp = gtk_expander_new("Details");
    gtk_widget_set_margin_top(exp, 10);
    P->log_view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(P->log_view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(P->log_view), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(P->log_view), GTK_WRAP_WORD_CHAR);
    GtkWidget* ls = gtk_scrolled_window_new();
    gtk_widget_set_size_request(ls, -1, 220);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(ls), P->log_view);
    gtk_expander_set_child(GTK_EXPANDER(exp), ls);
    gtk_box_append(GTK_BOX(box), exp);
    return page_frame(box);
}

const char* kSetupCss = R"CSS(
.lsm-eyebrow { font-size: 0.85em; opacity: 0.6; }
.lsm-seg, .lsm-seg-on { border-radius: 2px; }
.lsm-seg { background: alpha(currentColor, 0.18); }
.lsm-seg-on { background: @theme_selected_bg_color; }
.lsm-setup-title { font-size: 1.6em; font-weight: 700; }
.lsm-setup-sub { opacity: 0.75; }
.lsm-setup-row { padding: 12px 0; border-bottom: 1px solid alpha(currentColor, 0.1); }
.lsm-setup-row .title { font-weight: 500; }
.lsm-setup-row .sub, .sub { font-size: 0.9em; opacity: 0.65; }
.lsm-key { font-family: monospace; font-size: 0.85em; opacity: 0.6; }
.lsm-mark { font-weight: 700; }
.lsm-ok { color: #26a269; }
.lsm-bad { color: #e01b24; }
.lsm-warn { color: #cd9309; }
.lsm-dim { opacity: 0.45; }
.lsm-now { font-weight: 700; }
.lsm-step { padding: 5px 0; }
.lsm-cur-title { font-weight: 700; font-size: 1.1em; }
.lsm-detail { font-family: monospace; font-size: 0.85em; opacity: 0.6; }
.lsm-error { padding: 10px 12px; border-radius: 8px; border: 1px solid #e01b24; }
)CSS";

} // namespace

std::string setup_log_path() { return lsm_root() + "/setup.log"; }

GtkWidget* setup_page_new(GtkWindow* parent, SetupHooks hooks) {
    P = new Page;
    P->parent = parent;
    P->hooks = std::move(hooks);
    P->vm_dir = vm_dir(default_vm());

    GtkCssProvider* css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, kSetupCss, -1);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    P->stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(P->stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_add_named(GTK_STACK(P->stack), build_check_page(), "check");
    gtk_stack_add_named(GTK_STACK(P->stack), build_folder_page(), "folder");
    gtk_stack_add_named(GTK_STACK(P->stack), build_progress_page(), "progress");
    P->root = P->stack;
    fill_checks();

    // Poll always: map/unmap don't follow what the user sees (a hidden or minimized window, a
    // Broadway client reconnecting). One small file every 500 ms.
    P->timer = g_timeout_add(500, [](gpointer) -> gboolean { setup_page_update(); return G_SOURCE_CONTINUE; }, nullptr);
    setup_page_update();
    return P->root;
}

void setup_page_update() {
    if (!P) return;
    SetupStatus st;
    bool have = read_setup_status(st);
    // A finished run whose macOS was removed since (runtime-ready gone): start over.
    if (have && st.state == "done" && !fs::exists(lsm_root() + "/runtime-ready")) have = false;
    const bool alive = have && setup_alive(st);
    // Any run this window or another started, or one that ended: the progress page shows it.
    const bool show = P->launched_ms || (have && (alive || st.state == "failed" || st.state == "running" || st.state == "done"));
    const char* page = gtk_stack_get_visible_child_name(GTK_STACK(P->stack));
    // Installing Reims runs on the check page; keep it current and re-check when it ends.
    if (page && std::string(page) == "check") {
        static std::string last_seen;
        const PrepareStatus ps = read_prepare_status();
        const std::string seen = ps.state + "|" + ps.text;
        if (seen != last_seen) { last_seen = seen; fill_checks(); }
    }
    if (show && page && std::string(page) != "folder") {
        gtk_stack_set_visible_child_name(GTK_STACK(P->stack), "progress");
        show_progress(st, have, alive);
    } else if (show && page && std::string(page) == "folder") {
        show_progress(st, have, alive);   // keep the progress page current behind "Change folder"
    } else if (!show) {
        P->subtitle = "macOS isn't set up yet";
    }
}

std::string setup_page_subtitle() { return P ? P->subtitle : std::string(); }

} // namespace lsm::launcher
