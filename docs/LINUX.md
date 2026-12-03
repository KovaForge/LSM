# LSM: notes on the Linux host

`src/lsm` is LSM's Linux host (see the [README](../README.md) for setup and use). It runs the same macOS runtime as the Windows build: QEMU with
[reims-vgpu](https://github.com/steelbrain/reims-vgpu), managed by `reims-ctl`, with KVM instead of WHPX. Each
macOS app window shows up as its own Wayland window. The Windows host's DirectComposition, WebView2 and Win32
code is not used; one `lsm` binary covers setup, the window session and the CLI.

| Windows build | Linux build |
|---|---|
| WHPX | KVM |
| `wsmd.exe` + DirectComposition windows | `lsm run`: one SDL3 window per macOS window (Wayland, X11 fallback) |
| WSM Manager (WebView2) setup wizard | `lsm setup --accept-license` (same unattended steps) |
| Start menu shortcuts | `lsm desktop <bundle>` writes a `.desktop` entry |
| Windows drives at `~/Windows` | not yet |

## Requirements

- x86-64 Linux, kernel 7.2 or newer (reims-vgpu refuses older kernels), `/dev/kvm` and `/dev/udmabuf`
  usable (join the `kvm` group).
- A Vulkan driver. Tested: NVIDIA RTX 2070 (proprietary driver) with an AMD Ryzen 7 1700X host.
- About 60 GB free where `~/.local/share/reims-ctl` lives (installer ~20 GB, macOS disk ~30 GB). It can be a
  symlink to another disk.
- SDL3, CMake, a C++20 compiler, OpenSSH client.

## Build and set up

```sh
# reims-ctl, its QEMU and reims-util (builds QEMU; ~20 min the first time)
git clone https://github.com/steelbrain/reims-vgpu && reims-vgpu/scripts/install-ctl.sh

# lsm
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && ninja -C build
build/bin/lsm doctor

# Downloads macOS from Apple and installs it, unattended (1 to 2 hours).
# Read Apple's macOS Software License Agreement first: https://www.apple.com/legal/sla/
build/bin/lsm setup --accept-license
```

## Use

```sh
lsm run                       # start macOS in the background and show its app windows
lsm open com.apple.Safari     # bundle id, app name ("TextEdit") or a path inside macOS
lsm install ~/Downloads/Foo.dmg
lsm desktop com.apple.Safari Safari    # launcher entry
lsm shell                     # a shell inside macOS
lsm stop
```

Ctrl acts as Command (Ctrl+C, Ctrl+V, Ctrl+S…). Drag a window by its empty title bar. Closing an app's last
window quits the app, as on Windows.

### Hyprland (Omarchy)

The windows use the app id `lsm-mac`. macOS draws its own frame and shadow, so float them and drop the
compositor's border:

```lua
-- ~/.config/hypr/hyprland.lua (Hyprland 0.56 Lua config, Omarchy)
o.window("^lsm-mac$", { tag = "-default-opacity", float = true, border_size = 0, rounding = 0, opacity = "1 1" })
```

During setup, reims-ctl shows macOS's whole screen in a window of class `reims-vgpu`, and the guest's
resolution follows that window's size. A fixed floating size keeps it usable:

```lua
o.window("^reims-vgpu$", { float = true, size = { 1440, 900 }, center = true })
```

```ini
# hyprland.conf (older Hyprland)
windowrule = float, class:^(lsm-mac)$
windowrule = noborder, class:^(lsm-mac)$
windowrule = noshadow, class:^(lsm-mac)$
```

## Tested

Ryzen 7 1700X, RTX 2070 (NVIDIA proprietary), Omarchy, Hyprland 0.56, kernel 7.2.8: macOS Tahoe 26.7.3 installed
unattended (download ~10 min, install ~25 min), Metal 3 on the RTX 2070 through reims-vgpu; TextEdit, Calculator and
context menus show as their own windows; German keyboard layout picked up from the host.

## Limits

- Tahoe starts its per-user Setup Assistant at every login while the account has no SecureToken (the setup makes the
  account offline, so it has none). `lsm run` grants the token on first connect; after that it stays away.
- Free space: the install peaks at ~20 GB (installer) + ~45 GB (macOS disk). `lsm` deletes nothing on the host;
  remove `~/.local/share/reims-ctl/installers/*.img` once setup is done.
- Wayland doesn't let a client place its windows; on Hyprland, LSM places and sizes them through hyprctl, where
  macOS has them. Menus and popovers are xdg-popups placed relative to their app's window.
- macOS runs at the largest monitor's usable size (plus its hidden menu bar), so its windows fit.
- Frames come from QEMU's VNC server (changed areas only) and, right after input, QMP screendumps.
- Keys are sent as physical key positions; `lsm run` switches macOS to the host's layout (`/etc/vconsole.conf`'s
  `XKBLAYOUT`, or `LSM_KEYBOARD=de`).
