<p align="center"><img src="assets/branding/lsm-mac.svg" width="128" alt="LSM logo: a terminal prompt inside a floating window"></p>
<h1 align="center">LSM · Linux Subsystem for macOS</h1>
<p align="center">Run macOS apps alongside your Linux apps.</p>
<p align="center"><img src="assets/branding/lsm-status-badge.svg" alt="Status: preview"> <img src="assets/branding/lsm-platform-badge.svg" alt="Platform: Linux x86-64"> <img src="assets/branding/lsm-runtime-badge.svg" alt="Runtime: macOS Tahoe"></p>

LSM runs macOS Tahoe in a background VM and displays each macOS app window as a separate window on your Linux desktop. The `lsm` command sets up the VM, opens and installs apps, and connects to a macOS shell.

This is a preview, tested on Omarchy with Hyprland, an AMD Ryzen 7 1700X, and an NVIDIA RTX 2070. LSM is the Linux fork of [WSM](https://github.com/mxhm11cr/WSM).

[Install](#install) · [Set up macOS](#set-up-macos) · [Open and install apps](#open-and-install-apps) · [Limits](#limits)

## Screenshots

Safari, TextEdit, and Calculator running as separate Wayland windows on Omarchy:

![Safari running in an LSM window](assets/screenshots/linux/safari.png)

| TextEdit | Calculator |
| --- | --- |
| <img src="assets/screenshots/linux/textedit.png" width="390" alt="TextEdit showing a blank document in an LSM window"> | <img src="assets/screenshots/linux/calculator.png" height="300" alt="Calculator running in an LSM window"> |

## Install

You need:

- An x86-64 Linux host with kernel 7.2 or newer for the virtual GPU.
- Read and write access to `/dev/kvm` and `/dev/udmabuf`, usually through the `kvm` group.
- A working Vulkan driver and a Wayland or X11 desktop. Window placement is tested on Hyprland.
- 16 GB of RAM recommended. The VM uses 6 GB.
- About 70 GB free where `~/.local/share/reims-ctl` lives. The installer alone is about 20 GB.
- SDL3, CMake 3.25 or newer, Ninja, a C++20 compiler, and the OpenSSH client. On Arch and Omarchy, the packages are `sdl3`, `cmake`, `ninja`, `gcc`, and `openssh`.

Install [reims-vgpu](https://github.com/steelbrain/reims-vgpu). Its installer builds the QEMU runtime and installs `reims-ctl` and `reims-util`.

```sh
git clone https://github.com/steelbrain/reims-vgpu
reims-vgpu/scripts/install-ctl.sh
```

Build and install LSM:

```sh
git clone https://github.com/janoschbl/LSM.git
cd LSM
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
cmake --install build --prefix "$HOME/.local"
"$HOME/.local/bin/lsm" doctor
```

Add `~/.local/bin` to your `PATH` to use `lsm` by name. To run without installing, use `./build/bin/lsm`.

## Set up macOS

Read the [macOS Software License Agreement](https://www.apple.com/legal/sla/) before you accept it. Run macOS only on hardware the license allows.

```sh
lsm setup --accept-license
```

LSM downloads macOS Tahoe from Apple, runs the installer, and configures the VM's user account, automatic sign-in, and SSH. Allow one to two hours for the first setup. If setup is interrupted, rerun the same command to pick up where it stopped.

If you already set up the previous Linux port, run `lsm doctor` first. LSM reuses its VM and runtime files. There is no need to reinstall macOS.

## Open and install apps

```sh
lsm run com.apple.TextEdit           # start the window session and open TextEdit
```

Leave that terminal open. From another terminal:

```sh
lsm open com.apple.Safari            # bundle ID, app name, or a path inside macOS
lsm install ~/Downloads/App.dmg      # also accepts .pkg, .zip, and .app
lsm desktop com.apple.Safari Safari  # add Safari to the Linux app launcher
lsm shell                            # open a shell inside macOS
lsm stop                             # shut down the macOS VM
```

Ctrl maps to Command inside app windows. LSM forwards mouse and keyboard input and syncs text on the clipboard. Press Ctrl+C in the terminal running `lsm run` to close the window session and leave the VM running.

See the [Linux host guide](docs/LINUX.md) for floating window rules on Omarchy, monitor and keyboard options, and troubleshooting.

### Xcode

[Apple requires Apple silicon for Xcode 27](https://developer.apple.com/documentation/xcode-release-notes/xcode-27-release-notes). LSM's current guest is x86-64, so choose an Intel-compatible Xcode 26 release for Tahoe. Check [Apple's version requirements](https://developer.apple.com/xcode/system-requirements) before downloading. Xcode is not part of the verified app list above.

## Limits

- LSM crops windows from one macOS screen. When windows overlap in macOS, LSM keeps the last visible pixels of the covered areas. Focusing a Linux window raises the corresponding macOS window.
- Animation and video can look choppy. The streamer uses QEMU's VNC output.
- Hyprland lets LSM place windows at their macOS coordinates. Other compositors may place them independently.
- Linux folders are not mounted inside macOS. The runtime has one automatically signed-in user.
- The guest runs Intel and Universal apps that include an x86-64 build. Apple silicon-only apps are unsupported.

## Acknowledgments

LSM builds on [WSM](https://github.com/mxhm11cr/WSM) by mxhm11cr, [reims-vgpu](https://github.com/steelbrain/reims-vgpu), QEMU, OpenCore, EDK2, and SDL. macOS is a trademark of Apple Inc. LSM is an independent project.
