# Linux host guide

Follow the [README](../README.md) to build LSM and set up macOS. This guide covers desktop configuration and the VM.

## Float app windows in Hyprland

All streamed windows use the app ID `lsm-mac`. On Omarchy with Hyprland's Lua configuration, add these rules to `~/.config/hypr/hyprland.lua` alongside your other `o.window` rules:

```lua
o.window("^lsm-mac$", { tag = "-default-opacity", float = true, border_size = 0, rounding = 0, opacity = "1 1" })
o.window("^reims-vgpu$", { float = true, size = { 1440, 900 }, center = true })
```

The first rule lets macOS draw the window frame. The second keeps the full macOS installer window at a usable size during setup. Run `hyprctl reload` and `hyprctl configerrors` after editing the config.

## Choose a monitor or keyboard layout

Set these variables in the terminal where you run `lsm run`:

| Variable | Effect |
| --- | --- |
| `LSM_MONITOR=HDMI-A-1` | Fit the VM's screen to this Hyprland monitor instead of the largest monitor. |
| `LSM_RESOLUTION=1920x1080` | Set the VM's resolution directly. |
| `LSM_KEEP_RESOLUTION=1` | Keep a running VM at its current resolution. By default, LSM may restart the VM when its resolution needs to change. |
| `LSM_KEYBOARD=de` | Set the macOS keyboard layout. LSM otherwise reads `XKBLAYOUT` from `/etc/vconsole.conf`. |
| `LSM_ROOT=/path` | Store LSM's runtime state here instead of under `$XDG_DATA_HOME/lsm` (usually `~/.local/share/lsm`). |

For an existing Linux port install, legacy `WSM_*` environment variables still work when the matching `LSM_*` variable is unset. LSM also recognizes the older `wsm-default` VM and its guest account.

## Check the runtime

- Run `lsm doctor` to check KVM, the guest scripts, and SSH. `reims-ctl doctor` shows the GPU and QEMU checks.
- If setup stopped partway through, rerun `lsm setup --accept-license`. If macOS is installed but its automatic sign-in or SSH needs repair, use `lsm setup --repair`.
- After setup, the VM no longer needs the downloaded installer image. It lives under `~/.local/share/reims-ctl/installers/`.
- Apps launch in the guest. If a launch fails, try the bundle ID and confirm that the app supports x86-64.

## How windows reach Linux

The Linux host lives in `src/lsm/`; the scripts that run within the macOS guest live in `src/lsm-guest/`. The Linux host uses [reims-ctl](https://github.com/steelbrain/reims-vgpu) to run QEMU with KVM. reims-vgpu maps guest Metal calls to the host GPU through Vulkan.

An SSH session reports each macOS window's bounds, stacking order, and clipboard changes. LSM crops each window from QEMU's VNC framebuffer and presents the result through SDL3. After input, LSM can request a frame directly over the QEMU Machine Protocol (QMP). It uses the same protocol to send keyboard and mouse events to the guest.
