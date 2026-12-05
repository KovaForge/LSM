# Hyprland setup

Build LSM and set up macOS first. See [Install](install.md). This page covers the window rules.

## Float app windows in Hyprland

All streamed windows use the app ID `lsm-mac`. On Omarchy with Hyprland's Lua configuration, add these rules to `~/.config/hypr/hyprland.lua` alongside your other `o.window` rules:

```lua
o.window("^lsm-mac$", { tag = "-default-opacity", float = true, border_size = 0, rounding = 0, opacity = "1 1" })
o.window("^reims-vgpu$", { float = true, size = { 1440, 900 }, center = true })
```

The first rule lets macOS draw the window frame. The second keeps the full macOS installer window at a usable size during setup. Run `hyprctl reload` and `hyprctl configerrors` after editing the config.

## Independent window capture

Independent capture keeps a Mac window live when another app covers it in the guest. To resize a floating window, drag its edge in Hyprland. LSM matches the Mac window size to the Linux window size. If macOS limits the size, Hyprland keeps the size you chose.

1. With macOS running and signed in, run `lsm capture-setup`. The guest needs Xcode or Command Line Tools with Swift 6.2 or later.
2. In macOS System Settings, open **Privacy & Security**. Allow **LSMCapture** under **Screen & System Audio Recording** and **Accessibility**, then quit LSMCapture in macOS.
3. On Linux, run `lsm disconnect` to close the viewer. Then run `lsm config capture-mode independent`.
4. Open a Mac app from the launcher, or run `lsm open com.apple.Safari`.

Use `lsm status` to check the connection. For a one-off session, use `lsm run --independent` or `lsm run --desktop-crop` after disconnecting. LSM does not switch capture modes on its own. If an updated helper needs to keep its permissions, rebuild it with the same signing identity using `LSM_CAPTURE_SIGN_IDENTITY`.

Attached dialogs such as Save appear inside their app's window. Finder and other apps still open their own windows. To restore separate dialog windows, run `lsm config inline-modals off`, then `lsm disconnect` and reopen an app. Set `inline-modals` to `on` to switch back.

## Tile app windows (experimental)

```sh
lsm config window-mode tiled
```

Restart `lsm run` afterwards. macOS windows then tile like other Linux windows. The first window takes the whole screen, and the next one splits it. Resizing a split, moving a window to another workspace and floating it with Super+T work as usual. You don't need to change your window rules: tiled windows use the app ID `lsm-mac-tiled`, and LSM adds the rules it needs to Hyprland while it runs.

With independent capture, resizing a tile works the same way as resizing a floating window. In desktop crop mode, LSM instead drags the corners of the Mac window. This takes about 1 to 2 seconds per window and briefly pauses mouse forwarding.

Small windows, such as Calculator and alerts, start floating. In desktop crop mode, there are a few extra rules:

- Windows that keep their own size float once LSM sees that they don't resize. These include System Settings (fixed width), and apps whose minimum size is larger than the tile, such as Notes or Font Book in a small tile.
- Floating a window with Super+T is respected. If you tile a floated window again, LSM tries to fit it once more.

Limits in desktop crop mode:

- LSM crops each window from macOS's screen. LSM gives each tile the same spot on macOS's screen, so tiled windows on the visible workspace don't overlap there. Windows on other workspaces still share macOS's screen. LSM brings the visible ones to the front when you switch workspaces.
- A window that is partly off macOS's screen is brought back with Window > Fill. LSM binds that menu item to Control-Option-Command-F in macOS. Apps that were already running before the first tiled session only know the shortcut after a restart.
- Windows on other monitors are placed relative to that monitor. macOS's screen is fitted to one monitor, so larger tiles there get clipped.

Switch back with `lsm config window-mode floating`.

Monitor, resolution and keyboard options are on the [Configuration](configuration.md) page.
