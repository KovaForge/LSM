# Hyprland setup

Build LSM and set up macOS first. See [Install](install.md). This page covers the window rules.

## Float app windows in Hyprland

All streamed windows use the app ID `lsm-mac`. On Omarchy with Hyprland's Lua configuration, add these rules to `~/.config/hypr/hyprland.lua` alongside your other `o.window` rules:

```lua
o.window("^lsm-mac$", { tag = "-default-opacity", float = true, border_size = 0, rounding = 0, opacity = "1 1" })
o.window("^reims-vgpu$", { float = true, size = { 1440, 900 }, center = true })
```

The first rule lets macOS draw the window frame. The second keeps the full macOS installer window at a usable size during setup. Run `hyprctl reload` and `hyprctl configerrors` after editing the config.

## Tile app windows (experimental)

```sh
lsm config window-mode tiled
```

Restart `lsm run` afterwards. macOS windows then tile like other Linux windows. The first window takes the whole screen, and the next one splits it. Resizing a split, moving a window to another workspace and floating it with Super+T work as usual. You don't need to change your window rules: tiled windows use the app ID `lsm-mac-tiled`, and LSM adds the rules it needs to Hyprland while it runs.

macOS has to give each window the size of its tile. Without an Accessibility permission, which macOS doesn't let LSM grant over SSH, LSM drags the window's corners with the same virtual mouse that forwards your clicks. A new layout takes about 1 to 2 seconds per window. While a drag is running, LSM ignores mouse input on macOS windows.

Some windows float instead of tiling:

- Windows under 480 × 320 points, such as Calculator, About boxes and alerts, float from the start.
- Windows that keep their own size float once LSM sees that they don't resize. These include System Settings (fixed width), and apps whose minimum size is larger than the tile, such as Notes or Font Book in a small tile.
- Floating a window with Super+T is respected. If you tile a floated window again, LSM tries to fit it once more.

Known limits:

- LSM crops each window from macOS's screen. LSM gives each tile the same spot on macOS's screen, so tiled windows on the visible workspace don't overlap there. Windows on other workspaces still share macOS's screen. LSM brings the visible ones to the front when you switch workspaces.
- A window that is partly off macOS's screen is brought back with Window > Fill. LSM binds that menu item to Control-Option-Command-F in macOS. Apps that were already running before the first tiled session only know the shortcut after a restart.
- Windows on other monitors are placed relative to that monitor. macOS's screen is fitted to one monitor, so larger tiles there get clipped.

Switch back with `lsm config window-mode floating`.

Monitor, resolution and keyboard options are on the [Configuration](configuration.md) page.
