// lsm-launcher: the LSM app. Lists the Mac apps in the runtime, opens them, installs new ones,
// and makes each one a normal program on this desktop (app menu, dock, desktop, shortcut, login).
//
//   lsm-launcher [file.dmg|file.pkg ...]
//
// Opening apps and running macOS stay with `lsm` (the window session is its own process, so it
// outlives this window). The app list and desktop integration come from lsmcore.
#include "desktop.hpp"
#include "library.hpp"
#include "setup_page.hpp"
#include "util.hpp"

#include <fcntl.h>
#include <gtk/gtk.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace lsm::lnx;

namespace {

constexpr const char* kAppId = "io.github.janoschbl.LSM";

const char* kCss = R"CSS(
.lsm-tile { padding: 10px 6px 8px; border-radius: 14px; min-width: 112px; }
.lsm-tile:hover { background: alpha(currentColor, 0.07); }
.lsm-tile:active { background: alpha(currentColor, 0.12); }
.lsm-tile .name { font-weight: 500; }
.lsm-tile .note { font-size: 0.85em; opacity: 0.6; }
.lsm-dot { min-width: 5px; min-height: 5px; border-radius: 3px; background: currentColor; opacity: 0; }
.lsm-tile.open .lsm-dot { opacity: 0.75; }
.lsm-more { opacity: 0; min-width: 24px; min-height: 24px; padding: 0; }
.lsm-cell:hover .lsm-more, .lsm-more:checked, .lsm-more:focus { opacity: 1; }
.lsm-section { font-weight: 700; opacity: 0.7; margin: 14px 18px 2px; }
.lsm-heading { font-weight: 700; opacity: 0.7; margin-top: 16px; }
.lsm-banner { background: alpha(currentColor, 0.06); border-radius: 10px; padding: 8px 8px 8px 14px; margin: 0 18px; }
.lsm-toast { background: alpha(black, 0.82); color: white; border-radius: 10px; padding: 8px 14px; margin: 16px; }
.lsm-toast.bad { background: #a51d2d; }
.lsm-subtitle { font-size: 0.85em; opacity: 0.65; }
.lsm-row { padding: 10px 0; }
.lsm-row .title { font-weight: 500; }
.lsm-row .sub { font-size: 0.88em; opacity: 0.65; }
.lsm-pophead .name { font-weight: 700; font-size: 1.1em; }
.lsm-pophead .sub { font-size: 0.85em; opacity: 0.6; }
.lsm-keys { font-family: monospace; font-size: 1.2em; padding: 10px; border-radius: 8px; background: alpha(currentColor, 0.06); }
.lsm-empty-title { font-size: 1.4em; font-weight: 700; }
.lsm-mono { font-family: monospace; }
)CSS";

// ---------------------------------------------------------------------------------------------
// Background work: run fn on a thread, then done(result) on the GTK main loop.

template <class T>
void bg(std::function<T()> fn, std::function<void(T)> done) {
    std::thread([fn = std::move(fn), done = std::move(done)]() mutable {
        auto* job = new std::function<void()>([r = fn(), done = std::move(done)]() mutable { done(std::move(r)); });
        g_idle_add([](gpointer p) -> gboolean {
            auto* f = static_cast<std::function<void()>*>(p);
            (*f)();
            delete f;
            return G_SOURCE_REMOVE;
        }, job);
    }).detach();
}

// Starts lsm with these arguments in its own session, detached from this window, output to
// $LSM_ROOT/session.log. Used for anything that must outlive the launcher (the window session).
bool spawn_lsm_detached(const std::vector<std::string>& args, std::string log = {}) {
    std::vector<std::string> argv{lsm_command()};
    argv.insert(argv.end(), args.begin(), args.end());
    if (log.empty()) log = lsm_root() + "/session.log";
    std::error_code ec;
    fs::create_directories(lsm_root(), ec);
    if (fs::exists(log) && fs::file_size(log, ec) > (8u << 20)) fs::remove(log, ec);
    std::vector<char*> av;
    for (auto& a : argv) av.push_back(a.data());
    av.push_back(nullptr);
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        // Only async-signal-safe calls from here on.
        setsid();
        if (fork() != 0) _exit(0);
        int fd = open(log.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
        int nul = open("/dev/null", O_RDONLY | O_CLOEXEC);
        if (nul >= 0) dup2(nul, 0);
        if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); }
        execvp(av[0], av.data());
        _exit(127);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return true;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

GtkWidget* label(const std::string& text, const char* css = nullptr, float xalign = 0.0f) {
    GtkWidget* l = gtk_label_new(text.c_str());
    gtk_label_set_xalign(GTK_LABEL(l), xalign);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    if (css) gtk_widget_add_css_class(l, css);
    return l;
}

// Escape closes a dialog window.
void close_on_escape(GtkWidget* w) {
    GtkEventController* k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", G_CALLBACK(+[](GtkEventControllerKey* c, guint keyval, guint, GdkModifierType state, gpointer) -> gboolean {
        if (keyval != GDK_KEY_Escape || (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK | GDK_SHIFT_MASK))) return FALSE;
        gtk_window_close(GTK_WINDOW(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(c))));
        return TRUE;
    }), nullptr);
    gtk_widget_add_controller(w, k);
}

// ---------------------------------------------------------------------------------------------

struct Tile {
    GtkWidget* cell = nullptr;     // the GtkFlowBoxChild
    GtkWidget* button = nullptr;
    GtkWidget* note = nullptr;
    GtkWidget* spinner = nullptr;
    std::string id;
};

struct Ui {
    GtkApplication* app = nullptr;
    GtkWidget* win = nullptr;
    GtkWidget* subtitle = nullptr;
    GtkWidget* run_btn = nullptr;
    GtkWidget* install_btn = nullptr;
    GtkWidget* title = nullptr;
    GtkWidget* refresh_btn = nullptr;
    GtkWidget* stack = nullptr;
    GtkWidget* search = nullptr;
    GtkWidget* banner = nullptr;
    GtkWidget* banner_text = nullptr;
    GtkWidget* banner_btn = nullptr;
    GtkWidget* mine_label = nullptr;
    GtkWidget* mine_box = nullptr;
    GtkWidget* system_label = nullptr;
    GtkWidget* system_box = nullptr;
    GtkWidget* empty_title = nullptr;
    GtkWidget* empty_text = nullptr;
    GtkWidget* empty_btn = nullptr;
    GtkWidget* toast = nullptr;
    GtkWidget* toast_label = nullptr;
    GtkWidget* install_bar = nullptr;
    GtkWidget* install_label = nullptr;
    GtkWidget* settings = nullptr;

    HostDesktop desk;
    std::vector<MacApp> apps;
    std::map<std::string, Tile> tiles;
    std::set<std::string> open;          // bundle ids with a window
    std::map<std::string, int64_t> busy; // bundle id -> when its open was asked for
    std::string filter;

    bool set_up = false;
    bool in_setup = false;         // the setup screen showed: keep it until "Show my Mac apps"
    bool running = false;          // QEMU up
    bool session = false;          // `lsm run` up
    bool starting = false;         // we asked for `lsm run`, not up yet
    int64_t starting_since = 0;
    bool stopping = false;
    bool polling = false;
    bool refreshing = false;
    bool refreshed = false;        // the list came from macOS during this launcher run
    int64_t last_refresh_try = 0;
    bool installing = false;
    guint toast_timer = 0;
};

Ui* g = nullptr;

void toast(const std::string& msg, bool bad = false) {
    gtk_label_set_text(GTK_LABEL(g->toast_label), msg.c_str());
    if (bad) gtk_widget_add_css_class(g->toast_label, "bad");
    else gtk_widget_remove_css_class(g->toast_label, "bad");
    gtk_revealer_set_reveal_child(GTK_REVEALER(g->toast), TRUE);
    if (g->toast_timer) g_source_remove(g->toast_timer);
    g->toast_timer = g_timeout_add(bad ? 7000 : 4000, [](gpointer) -> gboolean {
        gtk_revealer_set_reveal_child(GTK_REVEALER(g->toast), FALSE);
        g->toast_timer = 0;
        return G_SOURCE_REMOVE;
    }, nullptr);
}

void render_status();
void render_tiles();
void rebuild_tiles();
void refresh_from_macos(bool quiet);
void open_app(const std::string& id);
void install_files(const std::vector<std::string>& files);

// ---------------------------------------------------------------------------------------------
// Runtime state, polled every 2 s off the main thread.

struct Poll {
    bool set_up = false, running = false, session = false;
    std::set<std::string> open;
};

void poll_state() {
    if (g->polling) return;
    g->polling = true;
    const bool had_session = g->session;
    bg<Poll>([had_session] {
        Poll p;
        p.set_up = runtime_set_up();
        std::string reply;
        p.session = session_request("status", reply, 3000);
        if (p.session) {
            p.running = true;
            for (auto& id : open_bundles(reply)) p.open.insert(id);
        } else {
            // QEMU's monitor answers one client at a time: don't ask while a session just ended.
            p.running = !had_session ? runtime_running() : true;
        }
        return p;
    }, [](Poll p) {
        g->polling = false;
        const bool was_running = g->running;
        g->set_up = p.set_up;
        g->running = p.running;
        g->session = p.session;
        g->open = std::move(p.open);
        if (g->session || now_ms() - g->starting_since > 120000) g->starting = false;
        if (!g->running) g->stopping = false;
        for (auto it = g->busy.begin(); it != g->busy.end();) {
            if (g->open.count(it->first) || now_ms() - it->second > 90000) it = g->busy.erase(it);
            else ++it;
        }
        // macOS is up: get its current list once per launcher run (retry while SSH isn't ready).
        if (g->running && !g->refreshed && !g->refreshing && now_ms() - g->last_refresh_try > 15000)
            refresh_from_macos(was_running || !g->apps.empty());
        render_status();
        render_tiles();
    });
}

void render_status() {
    std::string text;
    if (!g->set_up || g->in_setup) text = lsm::launcher::setup_page_subtitle();
    else if (g->stopping) text = "Stopping macOS…";
    else if (g->starting && !g->session) text = "Starting macOS… (a minute the first time)";
    else if (g->session) {
        size_t n = g->open.size();
        text = "macOS is running" + (n ? " · " + std::to_string(n) + (n == 1 ? " app open" : " apps open") : std::string());
    } else if (g->running) text = "macOS is running in the background";
    else text = "macOS is off · opening an app starts it";
    if (g->refreshing) text += " · updating the list…";
    gtk_label_set_text(GTK_LABEL(g->subtitle), text.c_str());

    const bool up = g->session || g->running;
    gtk_button_set_label(GTK_BUTTON(g->run_btn), up ? "Stop macOS" : "Start macOS");
    gtk_widget_set_sensitive(g->run_btn, g->set_up && !g->stopping && !(g->starting && !g->session));
    gtk_widget_set_sensitive(g->refresh_btn, g->set_up && up && !g->refreshing);

    // Which page.
    const char* page = "apps";
    if (!g->set_up) g->in_setup = true;
    // Setup's screens: no search, no installing, no starting macOS.
    for (GtkWidget* w : {g->install_btn, g->run_btn, g->refresh_btn}) gtk_widget_set_visible(w, !g->in_setup);
    gtk_label_set_text(GTK_LABEL(g->title), g->in_setup ? "Set up macOS" : "Mac apps");
    if (g->in_setup) {
        page = "setup";
        lsm::launcher::setup_page_update();
    } else if (g->apps.empty()) {
        page = "empty";
        const bool waiting = g->starting || g->running;
        gtk_label_set_text(GTK_LABEL(g->empty_title), waiting ? "Getting your Mac apps…" : "Start macOS to see your apps");
        gtk_label_set_text(GTK_LABEL(g->empty_text), waiting
            ? "LSM asks macOS for its apps once it has started. The first time, macOS also draws every icon."
            : "LSM keeps a list of your Mac apps once it has seen them, so this happens once.");
        gtk_button_set_label(GTK_BUTTON(g->empty_btn), "Start macOS");
        gtk_widget_set_sensitive(g->empty_btn, !waiting);
    }
    gtk_stack_set_visible_child_name(GTK_STACK(g->stack), page);

    // Banner: the list is from an earlier run and macOS is off.
    const bool show_banner = g->set_up && !g->in_setup && !g->apps.empty() && !g->running && !g->starting;
    gtk_widget_set_visible(g->banner, show_banner);
    if (show_banner)
        gtk_label_set_text(GTK_LABEL(g->banner_text), "macOS is off. Open any app to start it, or start it now to update this list.");
}

// ---------------------------------------------------------------------------------------------
// Settings and the per-app popover.

struct SwitchCtx {
    std::string id;
    std::string what;   // menu, pin, desktop, login
};

void apply_app_switch(GtkSwitch* sw, const SwitchCtx* c) {
    const bool on = gtk_switch_get_active(sw);
    const MacApp* app = find_app(g->apps, c->id);
    std::string err;
    bool ok = false;
    if (c->what == "menu") ok = set_menu(g->desk, c->id, app, on, err);
    else if (c->what == "pin") ok = set_pinned(g->desk, c->id, app, on, err);
    else if (c->what == "desktop") ok = set_desktop_icon(g->desk, c->id, app, on, err);
    else if (c->what == "login") ok = set_login(g->desk, c->id, on, err);
    if (!ok) {
        toast("Couldn't change that: " + err, true);
        g_signal_handlers_block_matched(sw, G_SIGNAL_MATCH_DATA, 0, 0, nullptr, nullptr, const_cast<SwitchCtx*>(c));
        gtk_switch_set_active(sw, !on);
        g_signal_handlers_unblock_matched(sw, G_SIGNAL_MATCH_DATA, 0, 0, nullptr, nullptr, const_cast<SwitchCtx*>(c));
        return;
    }
    const std::string name = app ? app->name : c->id;
    if (c->what == "menu") toast(on ? name + " is in " + g->desk.menu_name() + "." : name + " is no longer in the app menu.");
    else if (c->what == "pin") toast(on ? name + " is pinned to " + g->desk.pin_name() + "." : name + " is unpinned.");
    else if (c->what == "desktop") toast(on ? name + " is on your desktop." : name + " is off your desktop.");
    else if (c->what == "login") toast(on ? name + " opens when you log in." : name + " no longer opens at login.");
    render_tiles();
}

GtkWidget* switch_row(const std::string& title, const std::string& sub, bool active, GtkWidget** sw_out) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(row, "lsm-row");
    GtkWidget* text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(text, TRUE);
    gtk_box_append(GTK_BOX(text), label(title, "title"));
    if (!sub.empty()) gtk_box_append(GTK_BOX(text), label(sub, "sub"));
    gtk_box_append(GTK_BOX(row), text);
    GtkWidget* sw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw), active);
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), sw);
    *sw_out = sw;
    return row;
}

void shortcut_dialog(const std::string& id);

void add_app_switch(GtkWidget* box, const std::string& id, const char* what, const std::string& title, const std::string& sub, bool active) {
    GtkWidget* sw;
    gtk_box_append(GTK_BOX(box), switch_row(title, sub, active, &sw));
    auto* c = new SwitchCtx{id, what};
    g_signal_connect_data(sw, "notify::active", G_CALLBACK(+[](GtkSwitch* s, GParamSpec*, gpointer d) {
        apply_app_switch(s, static_cast<SwitchCtx*>(d));
    }), c, [](gpointer d, GClosure*) { delete static_cast<SwitchCtx*>(d); }, GConnectFlags(0));
}

GtkWidget* app_popover(const std::string& id) {
    const MacApp* app = find_app(g->apps, id);
    AppIntegration in = integration(g->desk, id);
    GtkWidget* pop = gtk_popover_new();
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(box, 330, -1);
    gtk_widget_set_margin_start(box, 6);
    gtk_widget_set_margin_end(box, 6);
    gtk_widget_set_margin_top(box, 6);
    gtk_widget_set_margin_bottom(box, 4);

    GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(head, "lsm-pophead");
    GtkWidget* img = fs::exists(icon_file(id)) ? gtk_image_new_from_file(icon_file(id).c_str())
                                               : gtk_image_new_from_icon_name("application-x-executable");
    gtk_image_set_pixel_size(GTK_IMAGE(img), 48);
    gtk_box_append(GTK_BOX(head), img);
    GtkWidget* ht = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(ht, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(ht, TRUE);
    gtk_box_append(GTK_BOX(ht), label(app ? app->name : id, "name"));
    std::string sub = id;
    if (app && !app->version.empty()) sub = "Version " + app->version + " · " + id;
    gtk_box_append(GTK_BOX(ht), label(sub, "sub"));
    gtk_box_append(GTK_BOX(head), ht);
    GtkWidget* open_btn = gtk_button_new_with_label(g->open.count(id) ? "Show" : "Open");
    gtk_widget_add_css_class(open_btn, "suggested-action");
    gtk_widget_set_valign(open_btn, GTK_ALIGN_CENTER);
    g_signal_connect_data(open_btn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer d) {
        gtk_popover_popdown(GTK_POPOVER(gtk_widget_get_ancestor(GTK_WIDGET(b), GTK_TYPE_POPOVER)));
        open_app(*static_cast<std::string*>(d));
    }), new std::string(id), [](gpointer d, GClosure*) { delete static_cast<std::string*>(d); }, GConnectFlags(0));
    gtk_box_append(GTK_BOX(head), open_btn);
    gtk_box_append(GTK_BOX(box), head);
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    // What this desktop offers, in the order people look for it.
    add_app_switch(box, id, "menu", "Show in the app menu", "Opens from " + g->desk.menu_name() + " like any program", in.menu);
    if (g->desk.can_pin)
        add_app_switch(box, id, "pin", "Pin to " + g->desk.pin_name(), "", in.pinned);
    if (g->desk.can_desktop_icon || in.desktop_icon)
        add_app_switch(box, id, "desktop", "Put on the desktop", "", in.desktop_icon);
    add_app_switch(box, id, "login", "Open when I log in", "Starts macOS with it", in.login);
    if (g->desk.can_shortcut || !in.shortcut.empty()) {
        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        gtk_widget_add_css_class(row, "lsm-row");
        GtkWidget* t = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_set_hexpand(t, TRUE);
        gtk_box_append(GTK_BOX(t), label("Keyboard shortcut", "title"));
        gtk_box_append(GTK_BOX(t), label(in.shortcut.empty() ? "None" : in.shortcut, "sub"));
        gtk_box_append(GTK_BOX(row), t);
        GtkWidget* b = gtk_button_new_with_label(in.shortcut.empty() ? "Set…" : "Change…");
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        g_signal_connect_data(b, "clicked", G_CALLBACK(+[](GtkButton* btn, gpointer d) {
            gtk_popover_popdown(GTK_POPOVER(gtk_widget_get_ancestor(GTK_WIDGET(btn), GTK_TYPE_POPOVER)));
            shortcut_dialog(*static_cast<std::string*>(d));
        }), new std::string(id), [](gpointer d, GClosure*) { delete static_cast<std::string*>(d); }, GConnectFlags(0));
        gtk_box_append(GTK_BOX(row), b);
        gtk_box_append(GTK_BOX(box), row);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    return pop;
}

// Press the keys, or type them.
void shortcut_dialog(const std::string& id) {
    const MacApp* app = find_app(g->apps, id);
    const std::string name = app ? app->name : id;
    GtkWidget* dlg = gtk_window_new();
    gtk_window_set_transient_for(GTK_WINDOW(dlg), GTK_WINDOW(g->win));
    gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
    gtk_window_set_title(GTK_WINDOW(dlg), ("Shortcut for " + name).c_str());
    gtk_window_set_default_size(GTK_WINDOW(dlg), 420, -1);
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    for (auto m : {&gtk_widget_set_margin_start, &gtk_widget_set_margin_end, &gtk_widget_set_margin_top, &gtk_widget_set_margin_bottom})
        (*m)(box, 18);
    gtk_box_append(GTK_BOX(box), label("Press the keys that should open " + name + ", for example Super+Alt+X. "
                                       "You can also type them. Hyprland keeps keys it already uses, so those can't be pressed here."));
    GtkWidget* entry = gtk_entry_new();
    gtk_widget_add_css_class(entry, "lsm-keys");
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "SUPER + ALT + X");
    std::string cur = integration(g->desk, id).shortcut;
    gtk_editable_set_text(GTK_EDITABLE(entry), cur.c_str());
    gtk_box_append(GTK_BOX(box), entry);
    GtkWidget* warn = label("", "sub");
    gtk_box_append(GTK_BOX(box), warn);
    GtkWidget* buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(buttons, GTK_ALIGN_END);
    GtkWidget* remove = gtk_button_new_with_label("Remove");
    GtkWidget* cancel = gtk_button_new_with_label("Cancel");
    GtkWidget* save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(save, "suggested-action");
    gtk_widget_set_visible(remove, !cur.empty());
    gtk_box_append(GTK_BOX(buttons), remove);
    gtk_box_append(GTK_BOX(buttons), cancel);
    gtk_box_append(GTK_BOX(buttons), save);
    gtk_box_append(GTK_BOX(box), buttons);
    gtk_window_set_child(GTK_WINDOW(dlg), box);

    struct Ctx { std::string id; GtkWidget* dlg; GtkWidget* entry; GtkWidget* warn; };
    auto* c = new Ctx{id, dlg, entry, warn};
    g_object_set_data_full(G_OBJECT(dlg), "ctx", c, [](gpointer p) { delete static_cast<Ctx*>(p); });

    auto check = +[](GtkEditable* e, gpointer d) {
        auto* c = static_cast<Ctx*>(d);
        std::string t = gtk_editable_get_text(e);
        std::string n = normalize_shortcut(t);
        std::string msg;
        if (!t.empty() && n.empty()) msg = "Use one or more of Super, Ctrl, Alt, Shift and one key.";
        else if (!n.empty()) if (std::string other = shortcut_conflict(n, c->id); !other.empty()) msg = "Hyprland already uses " + n + " for: " + other;
        gtk_label_set_text(GTK_LABEL(c->warn), msg.c_str());
    };
    g_signal_connect(entry, "changed", G_CALLBACK(check), c);
    check(GTK_EDITABLE(entry), c);

    GtkEventController* keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(+[](GtkEventControllerKey*, guint keyval, guint, GdkModifierType state, gpointer d) -> gboolean {
        auto* c = static_cast<Ctx*>(d);
        std::string mods;
        if (state & GDK_SUPER_MASK) mods += "SUPER + ";
        if (state & GDK_CONTROL_MASK) mods += "CTRL + ";
        if (state & GDK_ALT_MASK) mods += "ALT + ";
        if (state & GDK_SHIFT_MASK) mods += "SHIFT + ";
        if (mods.empty()) {
            if (keyval == GDK_KEY_Escape) { gtk_window_close(GTK_WINDOW(c->dlg)); return TRUE; }
            return FALSE;   // plain typing goes to the entry
        }
        guint k = gdk_keyval_to_upper(gdk_keyval_to_lower(keyval));
        const char* nm = gdk_keyval_name(k);
        if (!nm) return FALSE;
        std::string key = nm;
        for (const char* m : {"Shift_", "Control_", "Alt_", "Super_", "Meta_", "Hyper_", "ISO_Level3"})
            if (key.rfind(m, 0) == 0) return TRUE;   // a modifier on its own: wait for the key
        // Shift turns 1 into exclam: name the key, not the symbol.
        if (state & GDK_SHIFT_MASK) {
            guint plain = gdk_keyval_to_lower(keyval);
            if (const char* pn = gdk_keyval_name(plain)) key = pn;
        }
        std::string n = normalize_shortcut(mods + key);
        if (n.empty()) return TRUE;
        gtk_editable_set_text(GTK_EDITABLE(c->entry), n.c_str());
        gtk_editable_set_position(GTK_EDITABLE(c->entry), -1);
        return TRUE;
    }), c);
    gtk_widget_add_controller(dlg, keys);

    g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy), dlg);
    g_signal_connect(remove, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* c = static_cast<Ctx*>(d);
        std::string err;
        if (!set_shortcut(g->desk, c->id, find_app(g->apps, c->id), "", err)) { toast("Couldn't remove it: " + err, true); return; }
        toast("Shortcut removed.");
        gtk_window_destroy(GTK_WINDOW(c->dlg));
    }), c);
    g_signal_connect(save, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* c = static_cast<Ctx*>(d);
        std::string keys = gtk_editable_get_text(GTK_EDITABLE(c->entry));
        std::string err;
        if (!set_shortcut(g->desk, c->id, find_app(g->apps, c->id), keys, err)) { gtk_label_set_text(GTK_LABEL(c->warn), err.c_str()); return; }
        const MacApp* a = find_app(g->apps, c->id);
        toast(keys.empty() ? "Shortcut removed." : normalize_shortcut(keys) + " opens " + (a ? a->name : c->id) + ".");
        gtk_window_destroy(GTK_WINDOW(c->dlg));
    }), c);
    gtk_window_present(GTK_WINDOW(dlg));
    gtk_widget_grab_focus(entry);
}

void show_text_window(const std::string& title, const std::string& text) {
    GtkWidget* w = gtk_window_new();
    gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(g->win));
    gtk_window_set_title(GTK_WINDOW(w), title.c_str());
    gtk_window_set_default_size(GTK_WINDOW(w), 720, 480);
    GtkWidget* sc = gtk_scrolled_window_new();
    GtkWidget* tv = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(tv), 12);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(tv), 12);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), text.c_str(), -1);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), tv);
    gtk_window_set_child(GTK_WINDOW(w), sc);
    close_on_escape(w);
    gtk_window_present(GTK_WINDOW(w));
}

void settings_window() {
    if (g->settings) { gtk_window_present(GTK_WINDOW(g->settings)); return; }
    GtkWidget* w = gtk_window_new();
    g->settings = w;
    g_signal_connect(w, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer) { g->settings = nullptr; }), nullptr);
    gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(g->win));
    gtk_window_set_title(GTK_WINDOW(w), "LSM settings");
    gtk_window_set_default_size(GTK_WINDOW(w), 520, -1);
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    for (auto m : {&gtk_widget_set_margin_start, &gtk_widget_set_margin_end, &gtk_widget_set_margin_bottom}) (*m)(box, 20);
    gtk_widget_set_margin_top(box, 8);

    auto section = [&](const std::string& t) { gtk_box_append(GTK_BOX(box), label(t, "lsm-heading")); };

    section("macOS");
    GtkWidget* sw;
    gtk_box_append(GTK_BOX(box), switch_row("Start macOS when I log in",
        "Mac apps then open in seconds instead of a minute. macOS uses its memory all day.", start_at_login(), &sw));
    g_signal_connect(sw, "notify::active", G_CALLBACK(+[](GtkSwitch* s, GParamSpec*, gpointer) {
        std::string err;
        if (!set_start_at_login(g->desk, gtk_switch_get_active(s), err)) toast("Couldn't change that: " + err, true);
    }), nullptr);

    gtk_box_append(GTK_BOX(box), switch_row("Add new apps to the app menu",
        "Apps you install here show up in " + g->desk.menu_name() + " right away.", setting("menu-new-apps") != "no", &sw));
    g_signal_connect(sw, "notify::active", G_CALLBACK(+[](GtkSwitch* s, GParamSpec*, gpointer) {
        set_setting("menu-new-apps", gtk_switch_get_active(s) ? "" : "no");
    }), nullptr);

    if (g->desk.kind == DesktopKind::Omarchy || g->desk.kind == DesktopKind::Hyprland) {
        gtk_box_append(GTK_BOX(box), switch_row("Tile Mac windows (experimental)",
            "Hyprland tiles Mac windows like any other app, and macOS follows their size. "
            "Small and fixed-size windows float. Applies the next time macOS's windows start.",
            tiling_enabled(), &sw));
        g_signal_connect(sw, "notify::active", G_CALLBACK(+[](GtkSwitch* s, GParamSpec*, gpointer) {
            set_setting("window-mode", gtk_switch_get_active(s) ? "tiled" : "");
        }), nullptr);
    }

    section("This computer");
    std::string how = "Mac apps you add go into " + g->desk.menu_name() + " through " + g->desk.apps_dir + ".";
    if (g->desk.can_pin) how += " You can pin them to " + g->desk.pin_name() + ".";
    if (g->desk.can_desktop_icon) how += " You can put them on the desktop (" + g->desk.desktop_dir + ").";
    if (g->desk.can_shortcut) how += " Keyboard shortcuts go into " + g->desk.hypr_file + ".";
    how += g->desk.xdg_autostart ? " Opening at login uses ~/.config/autostart." : " Opening at login uses Hyprland's start hook.";
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(row, "lsm-row");
    const std::string distro = g->desk.distro_name.empty() ? "Linux" : g->desk.distro_name;
    const std::string desktop = g->desk.kind == DesktopKind::Omarchy && distro.find("Omarchy") != std::string::npos ? "Hyprland" : g->desk.kind_name();
    gtk_box_append(GTK_BOX(row), label(distro + " · " + desktop, "title"));
    gtk_box_append(GTK_BOX(row), label(how, "sub"));
    gtk_box_append(GTK_BOX(box), row);

    section("Troubleshooting");
    GtkWidget* r2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(r2, "lsm-row");
    GtkWidget* t2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(t2, TRUE);
    gtk_box_append(GTK_BOX(t2), label("Check this computer", "title"));
    gtk_box_append(GTK_BOX(t2), label("Runs lsm doctor: KVM, the GPU driver, Reims and macOS.", "sub"));
    gtk_box_append(GTK_BOX(r2), t2);
    GtkWidget* doc = gtk_button_new_with_label("Run checks");
    gtk_widget_set_valign(doc, GTK_ALIGN_CENTER);
    g_signal_connect(doc, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
        gtk_widget_set_sensitive(GTK_WIDGET(b), FALSE);
        g_object_ref(b);
        bg<std::string>([] {
            std::string out;
            run({lsm_command(), "doctor"}, &out, 120000);
            return out;
        }, [b](std::string out) {
            gtk_widget_set_sensitive(GTK_WIDGET(b), TRUE);
            g_object_unref(b);
            show_text_window("lsm doctor", out);
        });
    }), nullptr);
    gtk_box_append(GTK_BOX(r2), doc);
    gtk_box_append(GTK_BOX(box), r2);

    GtkWidget* r3 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(r3, "lsm-row");
    GtkWidget* t3 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(t3, TRUE);
    gtk_box_append(GTK_BOX(t3), label("Session log", "title"));
    gtk_box_append(GTK_BOX(t3), label("What macOS's window session printed when this app started it.", "sub"));
    gtk_box_append(GTK_BOX(r3), t3);
    GtkWidget* lg = gtk_button_new_with_label("Show");
    gtk_widget_set_valign(lg, GTK_ALIGN_CENTER);
    g_signal_connect(lg, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
        std::string t = read_file(lsm_root() + "/session.log");
        if (t.size() > 200000) t = t.substr(t.size() - 200000);
        show_text_window("Session log", t.empty() ? "Nothing yet." : t);
    }), nullptr);
    gtk_box_append(GTK_BOX(r3), lg);
    gtk_box_append(GTK_BOX(box), r3);

    GtkWidget* about = label("LSM " LSM_VERSION " · alpha · " + config_path(), "sub");
    gtk_widget_set_margin_top(about, 14);
    gtk_box_append(GTK_BOX(box), about);

    gtk_window_set_child(GTK_WINDOW(w), box);
    close_on_escape(w);
    gtk_window_present(GTK_WINDOW(w));
}

// ---------------------------------------------------------------------------------------------
// Tiles.

GtkWidget* app_icon(const std::string& id, int size) {
    GtkWidget* img = nullptr;
    if (fs::exists(icon_file(id))) {
        GError* e = nullptr;
        GdkTexture* t = gdk_texture_new_from_filename(icon_file(id).c_str(), &e);
        if (t) {
            img = gtk_image_new_from_paintable(GDK_PAINTABLE(t));
            g_object_unref(t);
        }
        if (e) g_error_free(e);
    }
    if (!img) img = gtk_image_new_from_icon_name("application-x-executable");
    gtk_image_set_pixel_size(GTK_IMAGE(img), size);
    return img;
}

GtkWidget* make_tile(const MacApp& a, Tile& t) {
    t.id = a.id;
    GtkWidget* overlay = gtk_overlay_new();
    gtk_widget_add_css_class(overlay, "lsm-cell");

    GtkWidget* btn = gtk_button_new();
    gtk_widget_add_css_class(btn, "flat");
    gtk_widget_add_css_class(btn, "lsm-tile");
    gtk_widget_set_tooltip_text(btn, (a.name + (a.version.empty() ? "" : " " + a.version) + "\nClick to open · right-click for options").c_str());
    GtkWidget* v = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_append(GTK_BOX(v), app_icon(a.id, 64));
    GtkWidget* dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(dot, "lsm-dot");
    gtk_widget_set_halign(dot, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(v), dot);
    GtkWidget* name = gtk_label_new(a.name.c_str());
    gtk_widget_add_css_class(name, "name");
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(name), 14);
    gtk_label_set_width_chars(GTK_LABEL(name), 12);
    gtk_box_append(GTK_BOX(v), name);
    GtkWidget* note = gtk_label_new("");
    gtk_widget_add_css_class(note, "note");
    gtk_box_append(GTK_BOX(v), note);
    gtk_button_set_child(GTK_BUTTON(btn), v);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), btn);

    auto* idp = new std::string(a.id);
    g_object_set_data_full(G_OBJECT(btn), "id", idp, [](gpointer p) { delete static_cast<std::string*>(p); });
    g_signal_connect(btn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer) {
        open_app(*static_cast<std::string*>(g_object_get_data(G_OBJECT(b), "id")));
    }), nullptr);

    GtkWidget* more = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(more), "view-more-symbolic");
    gtk_menu_button_set_has_frame(GTK_MENU_BUTTON(more), FALSE);
    gtk_widget_add_css_class(more, "lsm-more");
    gtk_widget_add_css_class(more, "circular");
    gtk_widget_set_halign(more, GTK_ALIGN_END);
    gtk_widget_set_valign(more, GTK_ALIGN_START);
    gtk_widget_set_tooltip_text(more, "Options");
    gtk_menu_button_set_create_popup_func(GTK_MENU_BUTTON(more), [](GtkMenuButton* mb, gpointer d) {
        gtk_menu_button_set_popover(mb, app_popover(*static_cast<std::string*>(d)));
    }, new std::string(a.id), [](gpointer p) { delete static_cast<std::string*>(p); });
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), more);

    GtkWidget* spin = gtk_spinner_new();
    gtk_widget_set_halign(spin, GTK_ALIGN_START);
    gtk_widget_set_valign(spin, GTK_ALIGN_START);
    gtk_widget_set_margin_start(spin, 8);
    gtk_widget_set_margin_top(spin, 8);
    gtk_widget_set_can_target(spin, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), spin);

    // Right-click (or a long press) opens the same options.
    GtkGesture* rc = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rc), GDK_BUTTON_SECONDARY);
    g_signal_connect(rc, "pressed", G_CALLBACK(+[](GtkGestureClick*, int, double, double, gpointer m) {
        gtk_menu_button_popup(GTK_MENU_BUTTON(m));
    }), more);
    gtk_widget_add_controller(overlay, GTK_EVENT_CONTROLLER(rc));
    GtkGesture* lp = gtk_gesture_long_press_new();
    g_signal_connect(lp, "pressed", G_CALLBACK(+[](GtkGestureLongPress*, double, double, gpointer m) {
        gtk_menu_button_popup(GTK_MENU_BUTTON(m));
    }), more);
    gtk_widget_add_controller(overlay, GTK_EVENT_CONTROLLER(lp));

    t.button = btn;
    t.note = note;
    t.spinner = spin;
    return overlay;
}

void clear_flowbox(GtkWidget* fb) {
    while (GtkWidget* c = gtk_widget_get_first_child(fb)) gtk_flow_box_remove(GTK_FLOW_BOX(fb), c);
}

bool matches(const MacApp& a) {
    if (g->filter.empty()) return true;
    return lower(a.name).find(g->filter) != std::string::npos || lower(a.id).find(g->filter) != std::string::npos;
}

void rebuild_tiles() {
    clear_flowbox(g->mine_box);
    clear_flowbox(g->system_box);
    g->tiles.clear();
    auto apps = g->apps;
    std::sort(apps.begin(), apps.end(), [](const MacApp& a, const MacApp& b) { return lower(a.name) < lower(b.name); });
    for (auto& a : apps) {
        Tile t;
        GtkWidget* w = make_tile(a, t);
        GtkWidget* fb = a.system ? g->system_box : g->mine_box;
        gtk_flow_box_append(GTK_FLOW_BOX(fb), w);
        t.cell = gtk_widget_get_parent(w);
        g->tiles[a.id] = t;
    }
    render_tiles();
}

void render_tiles() {
    int mine = 0, sys = 0;
    for (auto& a : g->apps) {
        auto it = g->tiles.find(a.id);
        if (it == g->tiles.end()) continue;
        Tile& t = it->second;
        const bool show = matches(a);
        gtk_widget_set_visible(t.cell, show);
        if (show) (a.system ? sys : mine)++;
        const bool busy = g->busy.count(a.id) > 0;
        const bool open = g->open.count(a.id) > 0;
        if (open) gtk_widget_add_css_class(t.button, "open");
        else gtk_widget_remove_css_class(t.button, "open");
        gtk_spinner_set_spinning(GTK_SPINNER(t.spinner), busy);
        gtk_widget_set_visible(t.spinner, busy);
        const char* note = busy ? (g->session ? "Opening…" : "Starting macOS…") : open ? "Open" : "";
        if (std::string(gtk_label_get_text(GTK_LABEL(t.note))) != note) gtk_label_set_text(GTK_LABEL(t.note), note);
    }
    gtk_widget_set_visible(g->mine_label, mine > 0);
    gtk_widget_set_visible(g->mine_box, mine > 0);
    gtk_widget_set_visible(g->system_label, sys > 0);
    gtk_widget_set_visible(g->system_box, sys > 0);
}

// ---------------------------------------------------------------------------------------------
// Actions.

void open_app(const std::string& id) {
    if (g->busy.count(id)) return;
    if (!g->set_up) { toast("Set up macOS first.", true); return; }
    g->busy[id] = now_ms();
    if (!g->session) {
        // The first `lsm open` becomes the window session (and starts macOS).
        g->starting = true;
        g->starting_since = now_ms();
        if (!spawn_lsm_detached({"open", id})) { g->busy.erase(id); toast("Couldn't run " + lsm_command(), true); }
    } else {
        bg<std::string>([id] {
            std::string reply;
            if (!session_request("open " + id, reply)) return std::string("the window session stopped");
            return reply == "ok" ? std::string() : reply;
        }, [id](std::string err) {
            if (!err.empty()) {
                g->busy.erase(id);
                const MacApp* a = find_app(g->apps, id);
                toast((a ? a->name : id) + " didn't open: " + err, true);
            }
            render_tiles();
        });
    }
    render_status();
    render_tiles();
    poll_state();
}

void start_macos() {
    if (g->session || g->starting) return;
    g->starting = true;
    g->starting_since = now_ms();
    if (!spawn_lsm_detached({"run"})) { g->starting = false; toast("Couldn't run " + lsm_command(), true); }
    render_status();
}

void stop_macos() {
    g->stopping = true;
    render_status();
    bg<int>([] { return run({lsm_command(), "stop"}, nullptr, 180000); }, [](int rc) {
        g->stopping = false;
        g->open.clear();
        g->busy.clear();
        if (rc != 0) toast("macOS didn't stop cleanly. Run `lsm stop` in a terminal to see why.", true);
        poll_state();
    });
}

void refresh_from_macos(bool quiet) {
    if (g->refreshing) return;
    g->refreshing = true;
    g->last_refresh_try = now_ms();
    render_status();
    struct R { bool ok; std::string err; std::vector<MacApp> apps; };
    bg<R>([] {
        R r;
        r.ok = refresh_catalog(r.apps, r.err);
        if (r.ok) update_entries(detect_desktop(), r.apps);
        return r;
    }, [quiet](R r) {
        g->refreshing = false;
        if (r.ok) {
            g->refreshed = true;
            size_t before = g->apps.size();
            g->apps = std::move(r.apps);
            rebuild_tiles();
            if (!quiet || before != g->apps.size()) toast(std::to_string(g->apps.size()) + " Mac apps.");
        } else if (!quiet) {
            toast("Couldn't get the app list: " + r.err, true);
        }
        render_status();
    });
}

// `lsm install <file>`, one file after another, with its progress lines in the install bar.
struct InstallJob {
    std::vector<std::string> files;
    size_t at = 0;
    std::vector<std::string> new_ids;
    std::string last_error;
    GDataInputStream* in = nullptr;
    GSubprocess* proc = nullptr;
};

void install_next(InstallJob* job);

void install_read(GObject* src, GAsyncResult* res, gpointer d) {
    auto* job = static_cast<InstallJob*>(d);
    gsize len = 0;
    char* line = g_data_input_stream_read_line_finish_utf8(G_DATA_INPUT_STREAM(src), res, &len, nullptr);
    if (line) {
        std::string l = line;
        g_free(line);
        // Guest progress comes through as "... STAGE Installing Foo" and "ERROR ...".
        if (auto p = l.find("STAGE "); p != std::string::npos) {
            std::string stage = l.substr(p + 6);
            gtk_label_set_text(GTK_LABEL(g->install_label), (fs::path(job->files[job->at]).filename().string() + " · " + stage).c_str());
        } else if (auto e = l.find("ERROR "); e != std::string::npos) {
            job->last_error = l.substr(e + 6);
        } else if (l.rfind("APP ", 0) == 0) {
            std::string id = l.substr(4, l.find('\t') - 4);
            if (valid_bundle_id(id)) job->new_ids.push_back(id);
        }
        g_data_input_stream_read_line_async(job->in, G_PRIORITY_DEFAULT, nullptr, install_read, job);
        return;
    }
    // End of output: wait for the exit code.
    g_subprocess_wait_async(job->proc, nullptr, [](GObject* p, GAsyncResult* r, gpointer d) {
        auto* job = static_cast<InstallJob*>(d);
        g_subprocess_wait_finish(G_SUBPROCESS(p), r, nullptr);
        const bool ok = g_subprocess_get_if_exited(G_SUBPROCESS(p)) && g_subprocess_get_exit_status(G_SUBPROCESS(p)) == 0;
        const std::string file = fs::path(job->files[job->at]).filename().string();
        if (!ok) toast("Couldn't install " + file + (job->last_error.empty() ? "." : ": " + job->last_error), true);
        g_clear_object(&job->in);
        g_clear_object(&job->proc);
        job->last_error.clear();
        job->at++;
        install_next(job);
    }, job);
}

void install_next(InstallJob* job) {
    if (job->at >= job->files.size()) {
        g->installing = false;
        gtk_revealer_set_reveal_child(GTK_REVEALER(g->install_bar), FALSE);
        g->apps = load_catalog();   // lsm install refreshed it
        g->refreshed = true;
        std::string names;
        for (auto& id : job->new_ids) {
            const MacApp* a = find_app(g->apps, id);
            std::string err;
            if (setting("menu-new-apps") != "no") set_menu(g->desk, id, a, true, err);
            names += (names.empty() ? "" : ", ") + (a ? a->name : id);
        }
        rebuild_tiles();
        render_status();
        if (!names.empty())
            toast(names + (job->new_ids.size() == 1 ? " is" : " are") + " installed" +
                  (setting("menu-new-apps") != "no" ? " and in " + g->desk.menu_name() + "." : "."));
        delete job;
        return;
    }
    const std::string& f = job->files[job->at];
    gtk_label_set_text(GTK_LABEL(g->install_label), ("Installing " + fs::path(f).filename().string() + "…").c_str());
    gtk_revealer_set_reveal_child(GTK_REVEALER(g->install_bar), TRUE);
    GError* e = nullptr;
    const std::string lsm = lsm_command();
    job->proc = g_subprocess_new(GSubprocessFlags(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_MERGE), &e,
                                 lsm.c_str(), "install", f.c_str(), nullptr);
    if (!job->proc) {
        toast(std::string("Couldn't run lsm: ") + (e ? e->message : "?"), true);
        if (e) g_error_free(e);
        job->at++;
        install_next(job);
        return;
    }
    job->in = g_data_input_stream_new(g_subprocess_get_stdout_pipe(job->proc));
    g_data_input_stream_read_line_async(job->in, G_PRIORITY_DEFAULT, nullptr, install_read, job);
}

void install_files(const std::vector<std::string>& files) {
    if (files.empty()) return;
    if (!g->set_up) { toast("Set up macOS first.", true); return; }
    if (g->installing) { toast("Another app is being installed. Try again when it's done."); return; }
    g->installing = true;
    auto* job = new InstallJob;
    job->files = files;
    install_next(job);
}

void pick_and_install() {
    GtkFileChooserNative* fc = gtk_file_chooser_native_new("Install a Mac app", GTK_WINDOW(g->win),
                                                           GTK_FILE_CHOOSER_ACTION_OPEN, "Install", "Cancel");
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(fc), TRUE);
    GtkFileFilter* ff = gtk_file_filter_new();
    gtk_file_filter_set_name(ff, "Mac apps (.dmg, .pkg, .zip)");
    for (auto p : {"*.dmg", "*.pkg", "*.mpkg", "*.zip", "*.tar", "*.tar.gz", "*.tgz", "*.tar.xz", "*.tar.bz2"})
        gtk_file_filter_add_pattern(ff, p);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(fc), ff);
    g_signal_connect(fc, "response", G_CALLBACK(+[](GtkNativeDialog* d, int resp, gpointer) {
        std::vector<std::string> files;
        if (resp == GTK_RESPONSE_ACCEPT) {
            GListModel* list = gtk_file_chooser_get_files(GTK_FILE_CHOOSER(d));
            for (guint i = 0; i < g_list_model_get_n_items(list); ++i) {
                GFile* f = G_FILE(g_list_model_get_item(list, i));
                if (char* p = g_file_get_path(f)) { files.push_back(p); g_free(p); }
                g_object_unref(f);
            }
            g_object_unref(list);
        }
        g_object_unref(d);
        install_files(files);
    }), nullptr);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(fc));
}

// ---------------------------------------------------------------------------------------------
// Window.

GtkWidget* section_box(GtkWidget* parent, const char* title, GtkWidget** label_out) {
    *label_out = label(title, "lsm-section");
    gtk_box_append(GTK_BOX(parent), *label_out);
    GtkWidget* fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), 4);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), 4);
    gtk_widget_set_margin_start(fb, 12);
    gtk_widget_set_margin_end(fb, 12);
    gtk_box_append(GTK_BOX(parent), fb);
    return fb;
}

void build_window(GtkApplication* app) {
    g->win = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(g->win), "LSM");
    gtk_window_set_default_size(GTK_WINDOW(g->win), 940, 660);
    gtk_window_set_icon_name(GTK_WINDOW(g->win), "lsm-mac");

    GtkCssProvider* css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, kCss, -1);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    // Header: title and status, install on the left, macOS and settings on the right.
    GtkWidget* hb = gtk_header_bar_new();
    GtkWidget* tbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(tbox, GTK_ALIGN_CENTER);
    GtkWidget* title = gtk_label_new("Mac apps");
    g->title = title;
    gtk_widget_add_css_class(title, "title");
    gtk_box_append(GTK_BOX(tbox), title);
    g->subtitle = gtk_label_new("");
    gtk_widget_add_css_class(g->subtitle, "lsm-subtitle");
    gtk_box_append(GTK_BOX(tbox), g->subtitle);
    gtk_header_bar_set_title_widget(GTK_HEADER_BAR(hb), tbox);

    GtkWidget* add = gtk_button_new();
    GtkWidget* addbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_append(GTK_BOX(addbox), gtk_image_new_from_icon_name("list-add-symbolic"));
    gtk_box_append(GTK_BOX(addbox), gtk_label_new("Install app"));
    gtk_button_set_child(GTK_BUTTON(add), addbox);
    gtk_widget_set_tooltip_text(add, "Install a .dmg, .pkg or .zip (Ctrl+O). You can also drop files on this window.");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(add), "app.install");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(hb), add);
    g->install_btn = add;

    GtkWidget* gear = gtk_button_new_from_icon_name("emblem-system-symbolic");
    gtk_widget_set_tooltip_text(gear, "Settings");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(gear), "app.settings");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), gear);
    g->refresh_btn = gtk_button_new_from_icon_name("view-refresh-symbolic");
    gtk_widget_set_tooltip_text(g->refresh_btn, "Ask macOS for its apps again (Ctrl+R)");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(g->refresh_btn), "app.refresh");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), g->refresh_btn);
    g->run_btn = gtk_button_new_with_label("Start macOS");
    g_signal_connect(g->run_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
        if (g->session || g->running) stop_macos();
        else start_macos();
    }), nullptr);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(hb), g->run_btn);
    gtk_window_set_titlebar(GTK_WINDOW(g->win), hb);

    // Apps page.
    GtkWidget* page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    g->search = gtk_search_entry_new();
    gtk_widget_set_margin_start(g->search, 18);
    gtk_widget_set_margin_end(g->search, 18);
    gtk_widget_set_margin_top(g->search, 12);
    gtk_search_entry_set_key_capture_widget(GTK_SEARCH_ENTRY(g->search), g->win);
    g_object_set(g->search, "placeholder-text", "Search Mac apps", nullptr);
    g_signal_connect(g->search, "search-changed", G_CALLBACK(+[](GtkSearchEntry* e, gpointer) {
        g->filter = lower(gtk_editable_get_text(GTK_EDITABLE(e)));
        render_tiles();
    }), nullptr);
    gtk_box_append(GTK_BOX(page), g->search);

    g->banner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(g->banner, "lsm-banner");
    g->banner_text = label("", nullptr);
    gtk_widget_set_hexpand(g->banner_text, TRUE);
    gtk_widget_set_valign(g->banner_text, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(g->banner), g->banner_text);
    g->banner_btn = gtk_button_new_with_label("Start macOS");
    g_signal_connect(g->banner_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) { start_macos(); }), nullptr);
    gtk_box_append(GTK_BOX(g->banner), g->banner_btn);
    gtk_widget_set_visible(g->banner, FALSE);
    gtk_box_append(GTK_BOX(page), g->banner);

    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    GtkWidget* list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_margin_bottom(list, 18);
    g->mine_box = section_box(list, "Your apps", &g->mine_label);
    g->system_box = section_box(list, "Built into macOS", &g->system_label);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), list);
    gtk_box_append(GTK_BOX(page), scroll);

    // Empty page: not set up, or no list yet.
    GtkWidget* empty = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_valign(empty, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(empty, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(empty, 440, -1);
    GtkWidget* logo = gtk_image_new_from_icon_name("lsm-mac");
    if (fs::exists(LSM_SOURCE_DIR "/assets/branding/lsm-mac.svg") &&
        !gtk_icon_theme_has_icon(gtk_icon_theme_get_for_display(gdk_display_get_default()), "lsm-mac")) {
        logo = gtk_image_new_from_file(LSM_SOURCE_DIR "/assets/branding/lsm-mac.svg");
    }
    gtk_image_set_pixel_size(GTK_IMAGE(logo), 96);
    gtk_box_append(GTK_BOX(empty), logo);
    g->empty_title = label("", "lsm-empty-title", 0.5f);
    gtk_label_set_justify(GTK_LABEL(g->empty_title), GTK_JUSTIFY_CENTER);
    gtk_box_append(GTK_BOX(empty), g->empty_title);
    g->empty_text = label("", nullptr, 0.5f);
    gtk_label_set_justify(GTK_LABEL(g->empty_text), GTK_JUSTIFY_CENTER);
    gtk_label_set_selectable(GTK_LABEL(g->empty_text), TRUE);
    gtk_widget_set_focusable(g->empty_text, FALSE);   // else it takes focus and shows as selected
    gtk_box_append(GTK_BOX(empty), g->empty_text);
    g->empty_btn = gtk_button_new_with_label("");
    gtk_widget_add_css_class(g->empty_btn, "suggested-action");
    gtk_widget_add_css_class(g->empty_btn, "pill");
    gtk_widget_set_halign(g->empty_btn, GTK_ALIGN_CENTER);
    g_signal_connect(g->empty_btn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer) {
        start_macos();
    }), nullptr);
    gtk_box_append(GTK_BOX(empty), g->empty_btn);

    g->stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(g->stack), page, "apps");
    gtk_stack_add_named(GTK_STACK(g->stack), empty, "empty");
    lsm::launcher::SetupHooks hooks;
    hooks.spawn = [](const std::vector<std::string>& args, const std::string& log) { return spawn_lsm_detached(args, log); };
    hooks.toast = [](const std::string& m, bool bad) { toast(m, bad); };
    hooks.finished = [] {
        g->in_setup = false;
        g->set_up = runtime_set_up();
        render_status();
        poll_state();
    };
    gtk_stack_add_named(GTK_STACK(g->stack), lsm::launcher::setup_page_new(GTK_WINDOW(g->win), std::move(hooks)), "setup");

    // Toast and install bar float over the content.
    GtkWidget* overlay = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(overlay), g->stack);
    g->toast = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(g->toast), GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
    gtk_widget_set_halign(g->toast, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(g->toast, GTK_ALIGN_END);
    g->toast_label = label("", nullptr);
    gtk_label_set_max_width_chars(GTK_LABEL(g->toast_label), 70);
    gtk_widget_add_css_class(g->toast_label, "lsm-toast");
    gtk_revealer_set_child(GTK_REVEALER(g->toast), g->toast_label);
    gtk_widget_set_can_target(g->toast, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), g->toast);

    g->install_bar = gtk_revealer_new();
    gtk_widget_set_valign(g->install_bar, GTK_ALIGN_START);
    gtk_widget_set_halign(g->install_bar, GTK_ALIGN_CENTER);
    GtkWidget* ib = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(ib, "lsm-toast");
    GtkWidget* isp = gtk_spinner_new();
    gtk_spinner_start(GTK_SPINNER(isp));
    gtk_box_append(GTK_BOX(ib), isp);
    g->install_label = gtk_label_new("");
    gtk_box_append(GTK_BOX(ib), g->install_label);
    gtk_revealer_set_child(GTK_REVEALER(g->install_bar), ib);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), g->install_bar);
    gtk_window_set_child(GTK_WINDOW(g->win), overlay);

    // Drop .dmg/.pkg files anywhere to install them.
    GtkDropTarget* drop = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
    g_signal_connect(drop, "drop", G_CALLBACK(+[](GtkDropTarget*, const GValue* v, double, double, gpointer) -> gboolean {
        std::vector<std::string> files;
        for (GSList* l = static_cast<GSList*>(g_value_get_boxed(v)); l; l = l->next)
            if (char* p = g_file_get_path(G_FILE(l->data))) { files.push_back(p); g_free(p); }
        install_files(files);
        return !files.empty();
    }), nullptr);
    gtk_widget_add_controller(g->win, GTK_EVENT_CONTROLLER(drop));
}

void add_action(GtkApplication* app, const char* name, void (*fn)(), const char* accel) {
    GSimpleAction* a = g_simple_action_new(name, nullptr);
    g_signal_connect(a, "activate", G_CALLBACK(+[](GSimpleAction*, GVariant*, gpointer f) { reinterpret_cast<void (*)()>(f)(); }),
                     reinterpret_cast<gpointer>(fn));
    g_action_map_add_action(G_ACTION_MAP(app), G_ACTION(a));
    g_object_unref(a);
    if (accel) {
        const char* accels[] = {accel, nullptr};
        gtk_application_set_accels_for_action(app, (std::string("app.") + name).c_str(), accels);
    }
}

void activate(GtkApplication* app, gpointer) {
    if (g->win) { gtk_window_present(GTK_WINDOW(g->win)); return; }
    g->desk = detect_desktop();
    g->apps = load_catalog();
    g->set_up = runtime_set_up();
    build_window(app);
    add_action(app, "install", pick_and_install, "<Control>o");
    add_action(app, "settings", settings_window, "<Control>comma");
    add_action(app, "refresh", [] { refresh_from_macos(false); }, "<Control>r");
    add_action(app, "quit", [] { g_application_quit(G_APPLICATION(g->app)); }, "<Control>q");
    add_action(app, "find", [] { gtk_widget_grab_focus(g->search); }, "<Control>f");
    rebuild_tiles();
    render_status();
    gtk_window_present(GTK_WINDOW(g->win));
    poll_state();
    g_timeout_add(2000, [](gpointer) -> gboolean { poll_state(); return G_SOURCE_CONTINUE; }, nullptr);
}

} // namespace

// `lsm-launcher --askpass <prompt>`: sudo's SUDO_ASKPASS helper. Asks for the password in a
// window and prints it on stdout; exit 1 when cancelled. Used while Reims installs without a terminal.
int askpass(const std::string& prompt) {
    gtk_init();
    struct Ask { GMainLoop* loop; GtkWidget* entry; bool ok = false; std::string pw; } a{g_main_loop_new(nullptr, FALSE), nullptr, false, {}};
    GtkWidget* win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(win), "LSM needs your password");
    gtk_window_set_modal(GTK_WINDOW(win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    for (auto set : {gtk_widget_set_margin_top, gtk_widget_set_margin_bottom, gtk_widget_set_margin_start, gtk_widget_set_margin_end})
        set(box, 18);
    GtkWidget* l = gtk_label_new((prompt.empty() ? std::string("Password:") : prompt).c_str());
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 44);
    a.entry = gtk_password_entry_new();
    gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(a.entry), TRUE);
    gtk_widget_set_size_request(a.entry, 320, -1);
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(row, GTK_ALIGN_END);
    GtkWidget* cancel = gtk_button_new_with_label("Cancel");
    GtkWidget* okb = gtk_button_new_with_label("Continue");
    gtk_widget_add_css_class(okb, "suggested-action");
    gtk_box_append(GTK_BOX(row), cancel);
    gtk_box_append(GTK_BOX(row), okb);
    gtk_box_append(GTK_BOX(box), l);
    gtk_box_append(GTK_BOX(box), a.entry);
    gtk_box_append(GTK_BOX(box), row);
    gtk_window_set_child(GTK_WINDOW(win), box);
    auto accept = +[](GtkWidget*, gpointer p) {
        auto* a = static_cast<Ask*>(p);
        a->pw = gtk_editable_get_text(GTK_EDITABLE(a->entry));
        a->ok = true;
        g_main_loop_quit(a->loop);
    };
    g_signal_connect(okb, "clicked", G_CALLBACK(accept), &a);
    g_signal_connect(a.entry, "activate", G_CALLBACK(accept), &a);
    g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(g_main_loop_quit), a.loop);
    g_signal_connect_swapped(win, "close-request", G_CALLBACK(g_main_loop_quit), a.loop);
    gtk_window_present(GTK_WINDOW(win));
    g_main_loop_run(a.loop);
    if (!a.ok) return 1;
    std::fwrite(a.pw.data(), 1, a.pw.size(), stdout);
    std::fputc('\n', stdout);
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::string(argv[1]) == "--askpass") return askpass(argc > 2 ? argv[2] : "");
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--version") { g_print("lsm-launcher %s\n", LSM_VERSION); return 0; }
        if (a == "--help" || a == "-h") {
            g_print("lsm-launcher [file.dmg|file.pkg ...]: the LSM app. Lists, opens and installs Mac apps,\n"
                    "and adds them to this desktop's app menu, dock, desktop and shortcuts.\n");
            return 0;
        }
    }
    Ui ui;
    g = &ui;
    ui.app = gtk_application_new(kAppId, G_APPLICATION_HANDLES_OPEN);
    g_signal_connect(ui.app, "activate", G_CALLBACK(activate), nullptr);
    // Files from the file manager ("Open with LSM") or the command line: install them.
    g_signal_connect(ui.app, "open", G_CALLBACK(+[](GApplication* app, GFile** files, int n, const char*, gpointer) {
        activate(GTK_APPLICATION(app), nullptr);
        std::vector<std::string> paths;
        for (int i = 0; i < n; ++i)
            if (char* p = g_file_get_path(files[i])) { paths.push_back(p); g_free(p); }
        install_files(paths);
    }), nullptr);
    int rc = g_application_run(G_APPLICATION(ui.app), argc, argv);
    g_object_unref(ui.app);
    return rc;
}
