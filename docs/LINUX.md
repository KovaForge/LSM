# WSM on Linux

`src/wsm-linux` is a Linux host for WSM. It runs the same macOS runtime as the Windows build: QEMU with
[reims-vgpu](https://github.com/steelbrain/reims-vgpu), managed by `reims-ctl`, with KVM instead of WHPX. Each
macOS app window shows up as its own Wayland window. The Windows host's DirectComposition, WebView2 and Win32
code is not used; one `wsm` binary covers setup, the window session and the CLI.

| Windows build | Linux build |
|---|---|
| WHPX | KVM |
| `wsmd.exe` + DirectComposition windows | `wsm run`: one SDL3 window per macOS window (Wayland, X11 fallback) |
| WSM Manager (WebView2) setup wizard | `wsm setup --accept-license` (same unattended steps) |
| Start menu shortcuts | `wsm desktop <bundle>` writes a `.desktop` entry |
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

# wsm
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && ninja -C build
build/bin/wsm doctor

# Downloads macOS from Apple and installs it, unattended (1 to 2 hours).
# Read Apple's macOS Software License Agreement first: https://www.apple.com/legal/sla/
build/bin/wsm setup --accept-license
```

## Use

```sh
wsm run                       # start macOS in the background and show its app windows
wsm open com.apple.Safari     # bundle id, app name ("TextEdit") or a path inside macOS
wsm install ~/Downloads/Foo.dmg
wsm desktop com.apple.Safari Safari    # launcher entry
wsm shell                     # a shell inside macOS
wsm stop
```

Ctrl acts as Command (Ctrl+C, Ctrl+V, Ctrl+S…). Drag a window by its empty title bar. Closing an app's last
window quits the app, as on Windows.

### Hyprland (Omarchy)

The windows use the app id `wsm-mac`. macOS draws its own frame and shadow, so float them and drop the
compositor's border:

```lua
-- ~/.config/hypr/hyprland.lua (Hyprland 0.56 Lua config, Omarchy)
o.window("^wsm-mac$", { tag = "-default-opacity", float = true, border_size = 0, rounding = 0, no_shadow = true, opacity = "1 1" })
```

During setup, reims-ctl shows macOS's whole screen in a window of class `reims-vgpu`, and the guest's
resolution follows that window's size. A fixed floating size keeps it usable:

```lua
o.window("^reims-vgpu$", { float = true, size = { 1440, 900 }, center = true })
```

```ini
# hyprland.conf (older Hyprland)
windowrule = float, class:^(wsm-mac)$
windowrule = noborder, class:^(wsm-mac)$
windowrule = noshadow, class:^(wsm-mac)$
```

## Tested

Ryzen 7 1700X, RTX 2070 (NVIDIA proprietary), Omarchy, Hyprland 0.56, kernel 7.2.8: macOS Tahoe 26.7.3 installed
unattended (download ~10 min, install ~25 min), Metal 3 on the RTX 2070 through reims-vgpu; TextEdit, Calculator and
context menus show as their own windows; German keyboard layout picked up from the host.

## Limits

- On Tahoe 26.7, macOS still showed some per-user first-login screens once (Update Mac Automatically, Apple Account,
  Age Range, Analytics, FileVault, Welcome) despite the skip keys the setup writes. Click through them once
  (`reims-ctl start wsm-default` shows the screen, or drive it over QMP); they don't come back.
- Free space: the install peaks at ~20 GB (installer) + ~45 GB (macOS disk). `wsm` deletes nothing on the host;
  remove `~/.local/share/reims-ctl/installers/*.img` once setup is done.
- Wayland doesn't let a client place its windows, so a macOS window opens where the compositor puts it, not
  where it is inside macOS. Menus and popovers are xdg-popups placed relative to their app's window.
- Frames come from QEMU's VNC server (changed areas only) and, right after input, QMP screendumps.
- Keys are sent as physical key positions; `wsm run` switches macOS to the host's layout (`/etc/vconsole.conf`'s
  `XKBLAYOUT`, or `WSM_KEYBOARD=de`).
