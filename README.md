<p align="center"><img src="assets/branding/wsm-icon.png" width="128" alt="LSM icon"></p>
<h1 align="center">LSM</h1>
<p align="center"><strong>Linux Subsystem for macOS</strong><br>Like WSL — but for macOS apps, on Linux.</p>
<p align="center"><img src="assets/branding/lsm-status-badge.svg" alt="Status: preview"> <img src="assets/branding/lsm-platform-badge.svg" alt="Platform: Linux x86-64"> <img src="assets/branding/lsm-runtime-badge.svg" alt="Runtime: macOS Tahoe"></p>

LSM runs macOS apps on the Linux desktop. A macOS runtime runs in the background under KVM, and every app window it
opens shows up as a window of its own on your Linux desktop, next to your Linux apps. There is no macOS desktop to
switch to.

LSM is a fork of [WSM, the Windows Subsystem for macOS](https://github.com/mxhm11cr/WSM). It keeps WSM's idea and
its macOS-side tooling, and replaces the Windows host (WHPX, DirectComposition, WebView2) with a Linux one: KVM,
Wayland windows through SDL3, and one `lsm` command.

[Getting started](#getting-started) · [Using it](#using-it) · [How it works](#how-it-works) · [Limits](#limits) · [FAQ](#faq)

## Screenshots

macOS apps as Linux windows on Omarchy (Hyprland), captured from the Linux side:

| Safari | TextEdit | Calculator |
| --- | --- | --- |
| ![Safari as a Linux window](assets/screenshots/linux/safari.png) | ![TextEdit as a Linux window](assets/screenshots/linux/textedit.png) | ![Calculator as a Linux window](assets/screenshots/linux/calculator.png) |

Each window has macOS's own rounded corners and is a normal, separately movable window on the Linux side.

## Features

- **One Linux window per macOS window.** Menus, popovers and sheets open as popups attached to their app's window.
- **GPU acceleration.** macOS gets a Metal 3 GPU through [reims-vgpu](https://github.com/steelbrain/reims-vgpu),
  which runs it on the host's Vulkan driver (tested on an NVIDIA RTX 2070).
- **Unattended setup.** `lsm setup` downloads macOS from Apple and installs it without any clicks.
- **Fits your monitor.** macOS runs at your largest monitor's usable size, and windows open where macOS places them.
- **Desktop integration.** Shared clipboard in both directions, your keyboard layout applied inside macOS, and
  launcher entries for Mac apps.
- **Install Mac software** from `.dmg`, `.pkg`, `.zip` or `.app` files with `lsm install`.

## Getting started

### Requirements

- x86-64 Linux with **kernel 7.2 or newer** (older kernels can corrupt guest memory with reims-vgpu).
- KVM: `/dev/kvm` and `/dev/udmabuf` usable by your user (join the `kvm` group).
- A Vulkan driver.
- About 70 GB of free disk during setup (the installer is ~20 GB and is deleted afterwards; macOS takes ~45 GB).
- 16 GB of RAM or more (macOS gets 6 GB).
- SDL3, CMake, Ninja, a C++20 compiler and the OpenSSH client.

LSM runs on any Wayland desktop and falls back to X11. Window placement and sizing use Hyprland's IPC when Hyprland
is running; elsewhere, the compositor places windows itself.

### Install

```sh
# 1. reims-ctl, its QEMU and reims-util (builds QEMU; about 20 minutes the first time)
git clone https://github.com/steelbrain/reims-vgpu
reims-vgpu/scripts/install-ctl.sh

# 2. LSM
git clone https://github.com/janoschbl/WSM lsm && cd lsm
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build
build/bin/lsm doctor
```

### Set up macOS

Read Apple's [macOS Software License Agreement](https://www.apple.com/legal/sla/), then:

```sh
build/bin/lsm setup --accept-license
```

Setup downloads macOS Tahoe from Apple (about 20 GB) and installs it. It then creates the runtime's account, SSH
key and automatic login. It needs no clicks and takes about 40 minutes on a fast connection. If it's interrupted,
run it again and it resumes.

### Hyprland (Omarchy)

LSM's windows have the app id `lsm-mac`. macOS draws its own window frame, so float the windows and drop the
compositor's border:

```lua
-- ~/.config/hypr/hyprland.lua (Hyprland 0.56, Lua config)
o.window("^lsm-mac$", { tag = "-default-opacity", float = true, border_size = 0, rounding = 0, opacity = "1 1" })
-- macOS's whole screen during setup (its resolution follows this window's size)
o.window("^reims-vgpu$", { float = true, size = { 1440, 900 }, center = true })
```

```ini
# hyprland.conf (older Hyprland)
windowrule = float, class:^(lsm-mac)$
windowrule = noborder, class:^(lsm-mac)$
```

## Using it

```sh
lsm run                        # start macOS in the background and show its app windows
lsm open com.apple.Safari      # bundle id, app name ("TextEdit") or a path inside macOS
lsm install ~/Downloads/App.dmg
lsm desktop com.apple.Safari Safari   # launcher entry
lsm shell                      # a shell inside macOS
lsm stop                       # shut macOS down
```

- **Ctrl acts as Command**, so Ctrl+C, Ctrl+V, Ctrl+S and so on work as on Linux.
- Drag a window by its empty title bar. macOS's yellow button minimizes the Linux window.
- Closing an app's last window quits the app.
- `lsm open` hands the app to the running session, or starts one.

| Setting | Effect |
| --- | --- |
| `LSM_MONITOR=HDMI-A-1` | Fit macOS to this monitor instead of the largest one |
| `LSM_RESOLUTION=1920x1080` | Use this resolution for macOS |
| `LSM_KEEP_RESOLUTION=1` | Never restart a running macOS to change its resolution |
| `LSM_KEYBOARD=de` | Keyboard layout for macOS (default: `XKBLAYOUT` from `/etc/vconsole.conf`) |
| `LSM_ROOT=/path` | Where LSM keeps its files (default `~/.local/share/lsm`) |

### Xcode

Xcode runs as a normal app. It needs an Apple Account to download, which [xcodes](https://github.com/XcodesOrg/xcodes)
handles inside macOS:

```sh
lsm shell 'mkdir -p ~/bin && curl -fsSL -o /tmp/x.zip https://github.com/XcodesOrg/xcodes/releases/latest/download/xcodes.zip && unzip -o /tmp/x.zip -d ~/bin'
lsm shell '~/bin/xcodes install --latest --experimental-unxip'   # asks for your Apple Account and a 2FA code
lsm open com.apple.dt.Xcode
```

Download to a folder outside `~/Downloads`, `~/Documents` and `~/Desktop`. macOS doesn't let processes started over
SSH read those folders.

## How it works

```text
Linux desktop (Wayland): one SDL3 window per macOS window
        ↑ frames                  ↓ keyboard, mouse, clipboard
lsm: window streamer + setup + CLI
        ↑ VNC frames, QMP          ↓ QMP input, SSH commands
QEMU + KVM + reims-vgpu (Metal → Vulkan on the host GPU)
        ↑
macOS Tahoe runtime and its apps
```

- **Window list:** one long-lived SSH session runs a small JXA script in macOS. It reports app windows with
  their position, size and stacking order, plus clipboard changes.
- **Pixels:** QEMU's VNC server pushes the areas of macOS's screen that changed; right after input, LSM reads QMP
  screendumps instead (fresher). Each window's rectangle is cropped out, its rounded corners are cut (radius
  measured per window), and it is shown in its own Linux window.
- **Input:** events on a Linux window are mapped to macOS screen coordinates and sent over QMP as USB HID input,
  so apps get normal keyboard and mouse events.
- **Setup:** `reims-ctl` makes the VM and downloads macOS from Apple. LSM drives macOS Recovery over QMP and reads
  each command's result from the screen (Terminal turns green or red). It installs macOS, then prepares the account
  from Recovery.

## Limits

- **Windows overlap inside macOS.** All apps share one macOS screen. Where another app's window covers part of a
  window, LSM shows that window's last uncovered pixels. Focusing a Linux window brings its app to the front in
  macOS too.
- **Frame rate** follows QEMU's VNC updates. Typing and scrolling are fine; video is choppy.
- **Placement** uses Hyprland's IPC. On other compositors, macOS windows open where the compositor puts them.
- **No Linux folders inside macOS yet.** WSM's Windows-drive sharing isn't ported.
- **One macOS user**, made by setup; LSM signs in with its own key.
- Run macOS only on hardware its license allows.

## Project structure

- `src/lsm` — the Linux host: CLI, setup, window streamer, SDL3 windows, QMP client.
- `src/wsm-guest` — scripts that run inside macOS (setup from Recovery, runtime profile, app installer), shared
  with WSM.
- `docs/LINUX.md` — notes on the Linux host.
- `src/wsm-*` — WSM's original Windows host, still building on Windows from the same tree.

## FAQ

### Is this a virtual machine?

Yes, under the hood: macOS runs in QEMU with KVM. LSM's job is to make its apps behave like Linux apps, so you never
work inside a separate macOS desktop.

### Why does macOS restart when I change monitors?

macOS runs at the size of the monitor it's fitted to. If that size changes, LSM restarts macOS once at the new size.
Set `LSM_KEEP_RESOLUTION=1` to prevent that, or `LSM_MONITOR` to pin a monitor.

### Will every Mac app work?

Most x86-64 and Universal apps should. Apps that need Apple Silicon only, or hardware a VM doesn't have, won't.

## Acknowledgments

LSM is a fork of [WSM](https://github.com/mxhm11cr/WSM) by mxhm11cr, and builds on
[reims-vgpu](https://github.com/steelbrain/reims-vgpu) (its QEMU, GPU and `reims-ctl`), QEMU, OpenCore, EDK2 and
SDL. macOS and related marks belong to Apple Inc. LSM is an independent project and is not affiliated with Apple.
