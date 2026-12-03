#include "sdl_presenter.hpp"
#include "util.hpp"

#include <unistd.h>

#include <csignal>
#include <cstdlib>
#include <thread>

namespace wsm::lnx {

namespace {
volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }
}

const char* scancode_to_qcode(SDL_Scancode sc) {
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) {
        static const char* L[26] = {"a","b","c","d","e","f","g","h","i","j","k","l","m",
                                    "n","o","p","q","r","s","t","u","v","w","x","y","z"};
        return L[sc - SDL_SCANCODE_A];
    }
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) {
        static const char* D[9] = {"1","2","3","4","5","6","7","8","9"};
        return D[sc - SDL_SCANCODE_1];
    }
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) {
        static const char* F[12] = {"f1","f2","f3","f4","f5","f6","f7","f8","f9","f10","f11","f12"};
        return F[sc - SDL_SCANCODE_F1];
    }
    switch (sc) {
        case SDL_SCANCODE_0: return "0";
        case SDL_SCANCODE_RETURN: return "ret";
        case SDL_SCANCODE_ESCAPE: return "esc";
        case SDL_SCANCODE_BACKSPACE: return "backspace";
        case SDL_SCANCODE_TAB: return "tab";
        case SDL_SCANCODE_SPACE: return "spc";
        case SDL_SCANCODE_MINUS: return "minus";
        case SDL_SCANCODE_EQUALS: return "equal";
        case SDL_SCANCODE_LEFTBRACKET: return "bracket_left";
        case SDL_SCANCODE_RIGHTBRACKET: return "bracket_right";
        case SDL_SCANCODE_BACKSLASH: return "backslash";
        case SDL_SCANCODE_NONUSHASH: return "backslash";
        case SDL_SCANCODE_SEMICOLON: return "semicolon";
        case SDL_SCANCODE_APOSTROPHE: return "apostrophe";
        case SDL_SCANCODE_GRAVE: return "grave_accent";
        case SDL_SCANCODE_COMMA: return "comma";
        case SDL_SCANCODE_PERIOD: return "dot";
        case SDL_SCANCODE_SLASH: return "slash";
        case SDL_SCANCODE_NONUSBACKSLASH: return "less";
        case SDL_SCANCODE_CAPSLOCK: return "caps_lock";
        case SDL_SCANCODE_INSERT: return "insert";
        case SDL_SCANCODE_HOME: return "home";
        case SDL_SCANCODE_PAGEUP: return "pgup";
        case SDL_SCANCODE_DELETE: return "delete";
        case SDL_SCANCODE_END: return "end";
        case SDL_SCANCODE_PAGEDOWN: return "pgdn";
        case SDL_SCANCODE_RIGHT: return "right";
        case SDL_SCANCODE_LEFT: return "left";
        case SDL_SCANCODE_DOWN: return "down";
        case SDL_SCANCODE_UP: return "up";
        case SDL_SCANCODE_KP_DIVIDE: return "kp_divide";
        case SDL_SCANCODE_KP_MULTIPLY: return "kp_multiply";
        case SDL_SCANCODE_KP_MINUS: return "kp_subtract";
        case SDL_SCANCODE_KP_PLUS: return "kp_add";
        case SDL_SCANCODE_KP_ENTER: return "kp_enter";
        case SDL_SCANCODE_KP_PERIOD: return "kp_decimal";
        case SDL_SCANCODE_KP_0: return "kp_0";
        case SDL_SCANCODE_KP_1: return "kp_1";
        case SDL_SCANCODE_KP_2: return "kp_2";
        case SDL_SCANCODE_KP_3: return "kp_3";
        case SDL_SCANCODE_KP_4: return "kp_4";
        case SDL_SCANCODE_KP_5: return "kp_5";
        case SDL_SCANCODE_KP_6: return "kp_6";
        case SDL_SCANCODE_KP_7: return "kp_7";
        case SDL_SCANCODE_KP_8: return "kp_8";
        case SDL_SCANCODE_KP_9: return "kp_9";
        // Linux Ctrl acts as Command and Super as Control, so Ctrl+C/V/S/Z do what a Linux user
        // expects. (Under Hyprland, Super is usually the compositor's own modifier.)
        case SDL_SCANCODE_LCTRL: return "meta_l";
        case SDL_SCANCODE_RCTRL: return "meta_r";
        case SDL_SCANCODE_LGUI: return "ctrl";
        case SDL_SCANCODE_RGUI: return "ctrl_r";
        case SDL_SCANCODE_LSHIFT: return "shift";
        case SDL_SCANCODE_RSHIFT: return "shift_r";
        case SDL_SCANCODE_LALT: return "alt";
        case SDL_SCANCODE_RALT: return "alt_r";
        default: return nullptr;
    }
}

SdlPresenter::SdlPresenter() = default;

SdlPresenter::~SdlPresenter() {
    for (auto& [wid, h] : wins_) {
        if (h.tex) SDL_DestroyTexture(h.tex);
        if (h.ren) SDL_DestroyRenderer(h.ren);
        if (h.win) SDL_DestroyWindow(h.win);
    }
    SDL_Quit();
}

bool SdlPresenter::init(std::string& err) {
    // One app id for every window, so compositor rules (float, no border) can match them.
    SDL_SetHint(SDL_HINT_APP_ID, "lsm-mac");
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "wayland,x11");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) { err = SDL_GetError(); return false; }
    wake_event_ = SDL_RegisterEvents(1);
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    return true;
}

void SdlPresenter::push(Op&& op) {
    {
        std::lock_guard<std::mutex> lk(q_mu_);
        // A newer frame for the same window replaces one not shown yet.
        if (op.kind == Op::Present)
            for (auto& o : q_)
                if (o.kind == Op::Present && o.wid == op.wid) { o = std::move(op); goto wake; }
        q_.push_back(std::move(op));
    }
wake:
    SDL_Event e{};
    e.type = wake_event_;
    SDL_PushEvent(&e);
}

void SdlPresenter::upsert(const GuestWindow& g, double scale) { Op o; o.kind = Op::Upsert; o.g = g; o.scale = scale; push(std::move(o)); }
void SdlPresenter::destroy(uint32_t wid) { Op o; o.kind = Op::Destroy; o.wid = wid; push(std::move(o)); }
void SdlPresenter::present(uint32_t wid, int w, int h, std::vector<uint8_t>&& px) {
    Op o; o.kind = Op::Present; o.wid = wid; o.w = w; o.h = h; o.px = std::move(px); push(std::move(o));
}
void SdlPresenter::guest_clipboard(const std::string& text) { Op o; o.kind = Op::Clip; o.text = text; push(std::move(o)); }

void SdlPresenter::quit() { quit_ = true; SDL_Event e{}; e.type = wake_event_; SDL_PushEvent(&e); }

void SdlPresenter::apply(Op& op) {
    switch (op.kind) {
        case Op::Upsert: do_upsert(op.g, op.scale); break;
        case Op::Destroy: do_destroy(op.wid); break;
        case Op::Present: do_present(op.wid, op.w, op.h, op.px); break;
        case Op::Addr:
            if (auto it = wins_.find(op.wid); it != wins_.end()) {
                it->second.hypr_addr = op.text;
                it->second.addr_pending = false;
                SDL_SetWindowTitle(it->second.win, (it->second.g.owner.empty() ? "macOS" : it->second.g.owner).c_str());
            }
            break;
        case Op::Clip:
            last_clip_ = op.text;
            SDL_SetClipboardText(op.text.c_str());
            break;
    }
}

SDL_HitTestResult SdlPresenter::hit_cb(SDL_Window* win, const SDL_Point* pt, void* data) {
    auto* self = static_cast<SdlPresenter*>(data);
    if (!self->streamer_) return SDL_HITTEST_NORMAL;
    uint32_t wid = self->wid_of(SDL_GetWindowID(win));
    return self->streamer_->hit_test(wid, pt->x, pt->y) == 1 ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
}

void SdlPresenter::do_upsert(const GuestWindow& g, double scale) {
    int w = std::max(1, static_cast<int>(g.w * scale)), h = std::max(1, static_cast<int>(g.h * scale));
    auto it = wins_.find(g.wid);
    // Menus, popovers and panels hang off the app's window as xdg-popups (placed relative to it);
    // a parent that isn't on screen yet can't take one, so those start as their own window.
    auto par = g.parent ? wins_.find(g.parent) : wins_.end();
    bool want_popup = g.layer != 0 && par != wins_.end() && !par->second.popup && par->second.shown;
    if (it != wins_.end() && it->second.popup != want_popup) { do_destroy(g.wid); it = wins_.end(); }
    if (it != wins_.end()) {
        HostWin& hw = it->second;
        hw.g = g;
        resize(hw, w, h);
        if (hw.popup) {
            const GuestWindow& p = wins_[hw.parent].g;
            SDL_SetWindowPosition(hw.win, static_cast<int>((g.x - p.x) * scale), static_cast<int>((g.y - p.y) * scale));
        }
        return;
    }
    HostWin hw;
    hw.g = g;
    std::string title = g.owner.empty() ? "macOS" : g.owner;
    if (want_popup) {
        const GuestWindow& p = wins_[g.parent].g;
        hw.popup = true;
        hw.parent = g.parent;
        hw.win = SDL_CreatePopupWindow(wins_[g.parent].win, static_cast<int>((g.x - p.x) * scale),
                                       static_cast<int>((g.y - p.y) * scale), w, h,
                                       SDL_WINDOW_POPUP_MENU | SDL_WINDOW_TRANSPARENT | SDL_WINDOW_HIDDEN);
    } else {
        hw.win = SDL_CreateWindow(title.c_str(), w, h, SDL_WINDOW_BORDERLESS | SDL_WINDOW_TRANSPARENT | SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);
    }
    if (!hw.win) { log_line("sdl", std::string("window: ") + SDL_GetError()); return; }
    hw.ren = SDL_CreateRenderer(hw.win, nullptr);
    if (!hw.ren) { log_line("sdl", std::string("renderer: ") + SDL_GetError()); SDL_DestroyWindow(hw.win); return; }
    SDL_SetRenderVSync(hw.ren, 0);
    if (!hw.popup) SDL_SetWindowHitTest(hw.win, &SdlPresenter::hit_cb, this);
    by_sdl_[SDL_GetWindowID(hw.win)] = g.wid;
    wins_[g.wid] = hw;
}

void SdlPresenter::do_destroy(uint32_t wid) {
    auto it = wins_.find(wid);
    if (it == wins_.end()) return;
    // Popups die with their parent: drop ours first.
    std::vector<uint32_t> kids;
    for (auto& [k, h] : wins_) if (h.popup && h.parent == wid) kids.push_back(k);
    for (uint32_t k : kids) do_destroy(k);
    it = wins_.find(wid);
    HostWin& h = it->second;
    by_sdl_.erase(SDL_GetWindowID(h.win));
    if (h.tex) SDL_DestroyTexture(h.tex);
    if (h.ren) SDL_DestroyRenderer(h.ren);
    SDL_DestroyWindow(h.win);
    if (pointer_win_ == wid) pointer_win_ = 0;
    wins_.erase(it);
}

void SdlPresenter::do_present(uint32_t wid, int w, int h, const std::vector<uint8_t>& px) {
    auto it = wins_.find(wid);
    if (it == wins_.end()) return;
    HostWin& hw = it->second;
    if (!hw.tex || hw.tw != w || hw.th != h) {
        if (hw.tex) SDL_DestroyTexture(hw.tex);
        // BGRA bytes in memory = ARGB8888 on little-endian.
        hw.tex = SDL_CreateTexture(hw.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!hw.tex) return;
        SDL_SetTextureBlendMode(hw.tex, SDL_BLENDMODE_NONE);   // already premultiplied
        hw.tw = w; hw.th = h;
        resize(hw, w, h);
    }
    SDL_UpdateTexture(hw.tex, nullptr, px.data(), w * 4);
    SDL_SetRenderDrawColor(hw.ren, 0, 0, 0, 0);
    SDL_RenderClear(hw.ren);
    // 1:1, never stretched: input maps window pixels straight to the runtime's.
    SDL_FRect dst{0, 0, static_cast<float>(w), static_cast<float>(h)};
    SDL_RenderTexture(hw.ren, hw.tex, nullptr, &dst);
    SDL_RenderPresent(hw.ren);
    if (!hw.shown) {
        // Shown on its first frame, so nothing appears empty.
        SDL_ShowWindow(hw.win);
        hw.shown = true;
        if (!hw.popup) { SDL_RaiseWindow(hw.win); place(hw); }
    }
}

// Hyprland ignores a client's own resize of a floating window and has no client-side placement,
// so both go through hyprctl, by the window's address. The address is found once, by giving the
// window a unique title for a moment; the lookup runs off the main thread, which has to keep
// handling Wayland events for the window to map at all.
static void hypr_dispatch(const std::string& addr, const std::string& what) {
    run({"hyprctl", "dispatch", what.substr(0, what.size() - 2) + ", window = \"address:" + addr + "\" })"}, nullptr, 5000);
}

static std::string hypr_move(int x, int y) {
    return "hl.dsp.window.move({ x = " + std::to_string(x) + ", y = " + std::to_string(y) + " })";
}

static std::string hypr_resize(int w, int h) {
    return "hl.dsp.window.resize({ x = " + std::to_string(w) + ", y = " + std::to_string(h) + " })";
}

// Where a window goes: where it is inside macOS (the runtime's screen is the host area plus the
// hidden menu bar), kept inside the area.
static void target_pos(const HostArea& a, const GuestWindow& g, int w, int h, int& x, int& y) {
    x = a.x + g.x;
    y = a.y + g.y - kMenuBarPt;
    x = std::max(a.x, std::min(x, a.x + a.w - w));
    y = std::max(a.y, std::min(y, a.y + a.h - h));
}

void SdlPresenter::place(HostWin& hw) {
    if (hw.popup || !std::getenv("HYPRLAND_INSTANCE_SIGNATURE") || hw.addr_pending) return;
    int w = 0, h = 0;
    SDL_GetWindowSize(hw.win, &w, &h);
    w = hw.tw ? hw.tw : w;
    h = hw.th ? hw.th : h;
    int x = 0, y = 0;
    const bool move = area_.ok;
    if (move) target_pos(area_, hw.g, w, h, x, y);
    if (!hw.hypr_addr.empty()) {
        std::string addr = hw.hypr_addr;
        std::thread([addr, move, x, y, w, h] {
            hypr_dispatch(addr, hypr_resize(w, h));
            if (move) hypr_dispatch(addr, hypr_move(x, y));
        }).detach();
        return;
    }
    hw.addr_pending = true;
    const uint32_t wid = hw.g.wid;
    const std::string token = "lsm-window-" + std::to_string(wid) + "-" + std::to_string(getpid());
    SDL_SetWindowTitle(hw.win, token.c_str());
    std::thread([this, wid, token, move, x, y, w, h] {
        std::string addr;
        for (int i = 0; i < 60 && addr.empty(); ++i) {
            std::string out;
            if (run({"hyprctl", "clients", "-j"}, &out, 3000) == 0) {
                auto t = out.find("\"title\": \"" + token + "\"");
                auto a = t == std::string::npos ? t : out.rfind("\"address\": \"", t);
                if (a != std::string::npos) { a += 12; addr = out.substr(a, out.find('"', a) - a); }
            }
            if (addr.empty()) sleep_ms(50);
        }
        if (!addr.empty()) {
            hypr_dispatch(addr, hypr_resize(w, h));
            if (move) hypr_dispatch(addr, hypr_move(x, y));
        } else {
            log_line("sdl", "Hyprland didn't list window " + std::to_string(wid) + "; it stays where Hyprland put it");
        }
        Op o;
        o.kind = Op::Addr;
        o.wid = wid;
        o.text = addr;
        push(std::move(o));
    }).detach();
}

void SdlPresenter::resize(HostWin& hw, int w, int h) {
    int cw = 0, ch = 0;
    SDL_GetWindowSize(hw.win, &cw, &ch);
    if (cw == w && ch == h) return;
    SDL_SetWindowSize(hw.win, w, h);   // compositors that honour it
    if (hw.popup || hw.hypr_addr.empty()) return;
    std::string addr = hw.hypr_addr;
    std::thread([addr, w, h] { hypr_dispatch(addr, hypr_resize(w, h)); }).detach();
}

uint32_t SdlPresenter::wid_of(SDL_WindowID id) const {
    auto it = by_sdl_.find(id);
    return it == by_sdl_.end() ? 0 : it->second;
}

void SdlPresenter::handle(const SDL_Event& e) {
    if (!streamer_) return;
    switch (e.type) {
        case SDL_EVENT_MOUSE_MOTION: {
            uint32_t wid = wid_of(e.motion.windowID);
            if (wid) { pointer_win_ = wid; streamer_->mouse_move(wid, e.motion.x, e.motion.y); }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            uint32_t wid = wid_of(e.button.windowID);
            if (!wid) break;
            int b = e.button.button == SDL_BUTTON_RIGHT ? 1 : e.button.button == SDL_BUTTON_MIDDLE ? 2 : 0;
            bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (b == 0 && streamer_->hit_test(wid, static_cast<int>(e.button.x), static_cast<int>(e.button.y)) == 2) {
                // macOS's yellow button: minimize here (in the runtime it would hide in a Dock nobody sees).
                if (down) if (auto it = wins_.find(wid); it != wins_.end()) SDL_MinimizeWindow(it->second.win);
                break;
            }
            streamer_->mouse_button(wid, e.button.x, e.button.y, b, down);
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            uint32_t wid = wid_of(e.wheel.windowID);
            if (!wid) break;
            float dy = e.wheel.y, dx = e.wheel.x;
            if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) { dy = -dy; dx = -dx; }
            streamer_->scroll(wid, e.wheel.mouse_x, e.wheel.mouse_y, dy, -dx);
            break;
        }
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            if (!wid_of(e.key.windowID)) break;
            if (const char* q = scancode_to_qcode(e.key.scancode)) streamer_->key(q, e.type == SDL_EVENT_KEY_DOWN);
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_GAINED: {
            uint32_t wid = wid_of(e.window.windowID);
            if (wid) streamer_->focus(wid);
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_LOST: {
            // Release modifiers, so a Ctrl held while switching windows doesn't stick in macOS.
            for (const char* q : {"meta_l", "meta_r", "ctrl", "ctrl_r", "shift", "shift_r", "alt", "alt_r"}) streamer_->key(q, false);
            break;
        }
        case SDL_EVENT_WINDOW_HIDDEN: {
            // The compositor dismissed a menu popup (a click elsewhere): close it in macOS too.
            uint32_t wid = wid_of(e.window.windowID);
            auto it = wins_.find(wid);
            if (it != wins_.end() && it->second.popup && it->second.shown) {
                streamer_->key("esc", true);
                streamer_->key("esc", false);
            }
            break;
        }
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: {
            uint32_t wid = wid_of(e.window.windowID);
            if (wid) streamer_->close_window(wid);
            break;
        }
        case SDL_EVENT_CLIPBOARD_UPDATE: {
            if (char* t = SDL_GetClipboardText()) {
                std::string s = t;
                SDL_free(t);
                if (!s.empty() && s != last_clip_) streamer_->set_guest_clipboard(s);
            }
            break;
        }
        default: break;
    }
}

void SdlPresenter::loop() {
    while (!quit_ && !g_stop) {
        SDL_Event e;
        if (SDL_WaitEventTimeout(&e, 200)) {
            do {
                if (e.type == SDL_EVENT_QUIT) quit_ = true;
                else if (e.type != wake_event_) handle(e);
            } while (SDL_PollEvent(&e));
        }
        std::deque<Op> ops;
        {
            std::lock_guard<std::mutex> lk(q_mu_);
            ops.swap(q_);
        }
        for (auto& op : ops) apply(op);
    }
}

} // namespace wsm::lnx
