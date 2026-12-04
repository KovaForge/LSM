#pragma once
// Puts each macOS app window on the Linux desktop as its own window (originally based on WSM's
// WindowStreamer):
//   - Window list: one long-lived SSH session runs a small JXA script in the runtime that
//     reports on-screen app windows (CGWindowListCopyWindowInfo).
//   - Pixels: QEMU's VNC server (localhost) pushes the runtime's changed screen areas; right
//     after input, QMP screendumps are used instead (fresher). Each window's rectangle is
//     cropped out and handed to the Presenter (an SDL window per macOS window).
//   - Input: events on those windows are mapped back to runtime screen coordinates and
//     injected over QMP (input-send-event), so the app receives normal HID input.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "util.hpp"

namespace lsm::lnx {

struct GuestWindow {
    uint32_t wid = 0;
    uint32_t pid = 0;
    int layer = 0;                  // 0 = normal app window; others are menus, panels, popovers
    int x = 0, y = 0, w = 0, h = 0; // runtime screen points
    std::string owner, bundle;
    uint32_t parent = 0;            // for layer != 0: the app's front normal window, if any
};

// Where windows end up. Called from the streamer's threads; implementations must be thread-safe.
class Presenter {
public:
    virtual ~Presenter() = default;
    virtual void upsert(const GuestWindow& g, double scale) = 0;   // scale: pixels per point
    virtual void destroy(uint32_t wid) = 0;
    // Premultiplied BGRA, w*4 stride.
    virtual void present(uint32_t wid, int w, int h, std::vector<uint8_t>&& px) = 0;
    virtual void guest_clipboard(const std::string& text) = 0;
    // Tiling: Streamer::arrange finished. fits is false when the window kept a size of its own
    // (fixed-size windows like Calculator, or a minimum size larger than the tile).
    virtual void arranged(uint32_t wid, bool fits) { (void)wid; (void)fits; }
};

class Streamer {
public:
    Streamer(Presenter& out, std::string vm, int ssh_port);
    ~Streamer();

    void start();
    void stop();

    // Input from a host window, in its own pixel coordinates.
    void mouse_move(uint32_t wid, double lx, double ly);
    void mouse_button(uint32_t wid, double lx, double ly, int button, bool down);   // 0 left 1 right 2 middle
    void scroll(uint32_t wid, double lx, double ly, double dy, double dx);
    void key(const std::string& qcode, bool down);
    void focus(uint32_t wid);
    void close_window(uint32_t wid);
    // 0: hand the point to the guest, 1: empty title bar (drag natively), 2: minimize button.
    int hit_test(uint32_t wid, int lx, int ly);

    // Tiling: moves and resizes a runtime window to this frame (runtime points) by dragging its
    // corners, which needs no macOS permission. Thread-safe; the newest frame per window wins.
    void arrange(uint32_t wid, int x, int y, int w, int h);
    // Tiling: what's where on the host. The crop shows whatever is on top in the runtime, so a
    // tiled window on screen goes above windows from hidden workspaces, and a floating one on
    // screen above the tiled ones (as Hyprland draws them). arrange_float queues the latter.
    void set_layout(std::set<uint32_t> hidden, std::set<uint32_t> tiled);
    void arrange_float(uint32_t wid);

    bool launch_app(const std::string& bundle_or_path, std::string& err);
    void set_guest_clipboard(const std::string& text);
    // Runs a command in the runtime (as wsm) over a fresh SSH connection.
    int guest_exec(const std::string& command, std::string* out = nullptr, int64_t timeout_ms = 60000) const;
    // Fast path: the persistent shell session.
    int quick(const std::string& command, std::string* out = nullptr, int64_t timeout_ms = 15000);

    bool watching() const { return watching_.load(); }
    bool vnc_live() const { return vnc_live_.load(); }
    size_t window_count() const;
    std::string debug_json() const;

    static constexpr uint16_t kVncPort = 5915;

private:
    struct Win : GuestWindow {
        int z = 0;
        int64_t changed_ms = 0;
        int missing = 0;
        int min_x = 49, min_y = 26;   // macOS minimize button centre, window px
        int radius = 0;               // corner radius (px), measured where a corner shows the desktop
        bool created = false;
    };
    struct Frame { int w = 0, h = 0; std::vector<uint8_t> px; };

    void watch_loop();
    void capture_loop();
    void vnc_loop();
    void input_loop();
    void apply_window_list(const std::string& list);
    void arrange_loop();
    void drag(int x0, int y0, int x1, int y1);
    bool settle(uint32_t wid, const Win& before, Win& after, int first_ms = 500);
    void uncover(const Win& g, const std::set<uint32_t>& over);
    bool raise_if_covered(const Win& g, int x, int y);
    void fill_screen(const Win& g);
    bool lookup(uint32_t wid, Win& out) const;
    void queue(const std::string& ev);
    void queue_abs(int gx, int gy);
    bool to_guest(uint32_t wid, double lx, double ly, int& gx, int& gy, Win* win = nullptr) const;
    void after_connect();

    Presenter& out_;
    std::string vm_, vm_dir_, root_;
    int ssh_port_;

    std::atomic<bool> running_{false}, watching_{false}, vnc_live_{false};
    std::atomic<int64_t> last_input_ms_{0}, stack_changed_ms_{0};
    std::atomic<double> scale_{1.0};

    mutable std::mutex mu_;
    std::map<uint32_t, Win> wins_;
    std::map<uint32_t, int64_t> pid_empty_since_;
    std::string stack_sig_;
    int screen_w_ = 1920, screen_h_ = 1080;   // runtime screen, points

    std::mutex frame_mu_;
    std::map<uint32_t, Frame> frames_;        // last presented pixels per window (hit tests)

    std::mutex fb_mu_;
    std::vector<uint8_t> fb_;                 // VNC framebuffer, BGRX
    int fb_w_ = 0, fb_h_ = 0;
    int dx0_ = 0x7fffffff, dy0_ = 0x7fffffff, dx1_ = 0, dy1_ = 0;
    std::atomic<int> vnc_sock_{-1};
    std::mutex vnc_write_mu_;

    std::mutex cap_mu_;
    std::condition_variable cap_cv_;
    std::atomic<bool> cap_kick_{false};

    std::mutex in_mu_;
    std::condition_variable in_cv_;
    std::deque<std::string> in_q_;

    std::mutex sh_mu_;
    Proc sh_;                                 // persistent ssh + zsh -s
    std::mutex clip_mu_;
    std::string last_clip_;
    std::atomic<int> watch_pid_{-1};
    std::atomic<int64_t> last_raise_ms_{0};

    struct Rect { int x = 0, y = 0, w = 0, h = 0; };
    std::mutex ar_mu_;
    std::condition_variable ar_cv_;
    std::map<uint32_t, Rect> ar_q_;           // frames to apply, by window
    std::map<uint32_t, std::pair<Rect, Rect>> ar_done_;   // last frame asked for, and what macOS made of it
    std::set<uint32_t> hidden_, tiled_;       // tiling: windows on hidden workspaces, tiled ones on screen
    std::map<uint32_t, int64_t> uncovered_ms_; // tiling: last raise per window
    std::atomic<bool> arranging_{false};      // a corner drag is running: host pointer input waits

    std::thread watch_t_, capture_t_, vnc_t_, input_t_, arrange_t_;
};

} // namespace lsm::lnx
