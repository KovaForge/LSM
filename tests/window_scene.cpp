#include "window_scene.hpp"

#include <cstdlib>
#include <iostream>

using namespace lsm::lnx;

static void check(bool passed, const char* message) {
    if (!passed) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

int main() {
    const GuestWindow chess{.wid=303, .pid=3547, .x=1408, .y=552, .w=500, .h=532,
                            .independent=true};
    const GuestWindow sheet{.wid=310, .pid=3547, .x=1463, .y=652, .w=390, .h=332,
                            .parent=303, .kind=WindowKind::Dialog, .independent=true, .modal=true};
    check(show_inline(sheet, chess, true) && !show_inline(sheet, chess, false),
          "The Chess save sheet is inline by default and has a separate window with the setting off");
    GuestWindow finder{.wid=311, .pid=100, .x=1463, .y=652, .w=390, .h=332, .independent=true};
    check(!show_inline(finder, chess, true), "A Finder window stays independent even if it overlaps Chess");
    finder.parent = chess.wid;
    finder.kind = WindowKind::Dialog;
    finder.modal = true;
    check(!show_inline(finder, chess, true), "An unrelated process cannot attach a sheet to Chess");
    const InlineRect chess_rect{0, 0, double(chess.w), double(chess.h)};
    const auto placed = inline_bounds(chess, chess, chess_rect, sheet);
    double x = 110, y = 400;
    check(placed.to_local(sheet, x, y) && x == 55 && y == 300,
          "A click on Delete maps from Chess to the save sheet's own coordinates");
    x = 20; y = 40;
    check(!placed.to_local(sheet, x, y), "A click behind the sheet cannot reach the dialog");
    GuestWindow expanded = sheet;
    expanded.h = 800;
    const auto fitted = inline_bounds(chess, chess, chess_rect, expanded);
    x = fitted.x + fitted.w / 2; y = fitted.y + fitted.h * 0.9;
    check(fitted.y == 0 && fitted.h <= chess.h && fitted.to_local(expanded, x, y) && x == 195 && y > 719 && y < 721,
          "An expanded sheet fits inside the app and still maps clicks to guest coordinates");

    // Guest bounds from the reported Safari + address suggestion duplicate.
    const GuestWindow safari{.wid=51, .pid=1458, .z=0, .x=298, .y=88, .w=1324, .h=940,
                             .bundle="com.apple.Safari"};
    GuestWindow suggestion{.wid=73, .pid=1458, .z=3, .x=611, .y=140, .w=699, .h=373,
                           .bundle=safari.bundle};
    attach_popup(suggestion, safari);
    check(suggestion.parent == safari.wid && !suggestion.presented() && !suggestion.normal(),
          "Safari suggestions should be drawn once in the parent");
    check(!covers_window(suggestion, safari), "Safari suggestions must stay visible inside Safari");

    // A real, smaller Safari window inside the first must still get its own surface.
    GuestWindow browser{.wid=52, .pid=1458, .z=1, .x=400, .y=270, .w=850, .h=570,
                        .bundle=safari.bundle};
    attach_popup(browser, safari);
    check(browser.normal() && browser.presented() && covers_window(browser, safari),
          "An overlapping window from the same app is independent and masks the covered pixels");
    check(covers_window(suggestion, browser), "Safari's inline popup must not leak into another window");
    check(!covers_window(safari, browser), "A window behind must not mask a window in front");

    GuestWindow menu{.wid=74, .pid=1458, .layer=101, .z=4, .x=1530, .y=110, .w=300, .h=220};
    attach_popup(menu, safari);
    check(menu.parent == safari.wid && menu.presented() && covers_window(menu, safari),
          "A menu that extends outside Safari must be presented separately and not copied into Safari");

    GuestWindow notification{.wid=75, .pid=1590, .layer=25, .z=5, .x=1500, .y=100,
                             .w=360, .h=100, .system_overlay=true};
    check(!notification.presented() && covers_window(notification, safari),
          "A notification must be masked without creating a Linux window");
    check(blocks_click(notification, safari, 1550, 130) && !blocks_click(notification, safari, 1499, 130),
          "Clicks must not land on a hidden system notification");

    const auto lights = parse_buttons("9,9,14,16,1/29,9,14,16,1/49,9,14,16,0");
    check(lights.size() == 3 && lights[0].x == 9 && lights[1].x == 29 && lights[2].h == 16 &&
          lights[0].enabled && !lights[2].enabled, "Three traffic lights parse, with a disabled zoom button");
    check(parse_buttons("").empty() && parse_buttons("9,9,14,16,1/29,9,14,16,1").empty() &&
          parse_buttons("9,9,14,16,1/29,9,14,16,1/49,9,14,16,1/69,9,14,16,1").empty(),
          "Anything but three buttons gives none");
    check(parse_buttons("9,9,0,16,1/29,9,14,16,1/49,9,14,16,1").empty() &&
          parse_buttons("9,9,14,16,2/29,9,14,16,1/49,9,14,16,1").empty() &&
          parse_buttons("a,9,14,16,1/29,9,14,16,1/49,9,14,16,1").empty(), "Malformed buttons give none");
}
