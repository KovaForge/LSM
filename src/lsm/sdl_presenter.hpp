#pragma once
// SDL3 windows for streamed macOS windows. Runs on the main thread (SDL's video thread);
// the streamer's threads hand it work through a queue.
#include "streamer.hpp"

#include <SDL3/SDL.h>

#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace wsm::lnx {

class SdlPresenter : public Presenter {
public:
    SdlPresenter();
    ~SdlPresenter() override;
    bool init(std::string& err);
    void attach(Streamer* s) { streamer_ = s; }
    // Where windows go: the runtime's screen maps onto this host area (Hyprland).
    void set_area(const HostArea& a) { area_ = a; }

    // Presenter (any thread)
    void upsert(const GuestWindow& g, double scale) override;
    void destroy(uint32_t wid) override;
    void present(uint32_t wid, int w, int h, std::vector<uint8_t>&& px) override;
    void guest_clipboard(const std::string& text) override;

    // Main thread: handles SDL events and queued work until quit() or a signal.
    void loop();
    void quit();

private:
    struct HostWin {
        SDL_Window* win = nullptr;
        SDL_Renderer* ren = nullptr;
        SDL_Texture* tex = nullptr;
        int tw = 0, th = 0;          // texture size
        GuestWindow g;
        uint32_t parent = 0;         // popups: the guest window they hang off
        bool popup = false;
        bool shown = false;
        std::string hypr_addr;       // Hyprland's address for it (resizes go through hyprctl)
        bool addr_pending = false;   // being looked up
    };
    struct Op {
        enum Kind { Upsert, Destroy, Present, Clip, Addr } kind = Upsert;
        GuestWindow g;
        double scale = 1;
        uint32_t wid = 0;
        int w = 0, h = 0;
        std::vector<uint8_t> px;
        std::string text;
    };

    void push(Op&& op);
    void apply(Op& op);
    void do_upsert(const GuestWindow& g, double scale);
    void do_destroy(uint32_t wid);
    void do_present(uint32_t wid, int w, int h, const std::vector<uint8_t>& px);
    void resize(HostWin& hw, int w, int h);
    void place(HostWin& hw);
    void handle(const SDL_Event& e);
    uint32_t wid_of(SDL_WindowID id) const;
    static SDL_HitTestResult hit_cb(SDL_Window* win, const SDL_Point* pt, void* data);

    Streamer* streamer_ = nullptr;
    std::mutex q_mu_;
    std::deque<Op> q_;
    uint32_t wake_event_ = 0;
    bool quit_ = false;
    std::map<uint32_t, HostWin> wins_;            // by guest window id
    std::map<SDL_WindowID, uint32_t> by_sdl_;     // SDL window -> guest window id
    std::string last_clip_;                        // set by us, from the guest
    uint32_t pointer_win_ = 0;                     // guest window under the pointer
    HostArea area_;
};

// SDL scancode -> QEMU qcode (physical key). Ctrl acts as Command, like on Windows.
const char* scancode_to_qcode(SDL_Scancode sc);

} // namespace wsm::lnx
