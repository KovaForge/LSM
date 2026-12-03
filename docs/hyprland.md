# Hyprland setup

Build LSM and set up macOS first. See [Install](install.md). This page covers the window rules.

## Float app windows in Hyprland

All streamed windows use the app ID `lsm-mac`. On Omarchy with Hyprland's Lua configuration, add these rules to `~/.config/hypr/hyprland.lua` alongside your other `o.window` rules:

```lua
o.window("^lsm-mac$", { tag = "-default-opacity", float = true, border_size = 0, rounding = 0, opacity = "1 1" })
o.window("^reims-vgpu$", { float = true, size = { 1440, 900 }, center = true })
```

The first rule lets macOS draw the window frame. The second keeps the full macOS installer window at a usable size during setup. Run `hyprctl reload` and `hyprctl configerrors` after editing the config.

Monitor, resolution and keyboard options are on the [Configuration](configuration.md) page.
