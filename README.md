<div align="center">

<img src="assets/branding/lsm-logo.png" width="140" alt="The macOS Finder face in front of the green Omarchy logo">

# LSM

**Linux Subsystem for macOS**

Run Safari, Xcode and the rest of your Mac apps as normal windows on your Linux desktop.

<img src="assets/branding/lsm-platform-badge.svg" alt="Platform: Linux x86-64"> <img src="assets/branding/lsm-runtime-badge.svg" alt="Runtime: macOS Tahoe"> <img src="assets/branding/lsm-status-badge.svg" alt="Status: preview">

[**Documentation**](https://janoschbl.github.io/LSM/) · [**Install**](https://janoschbl.github.io/LSM/install.html) · [Status](https://janoschbl.github.io/LSM/status.html) · [Report a bug](https://github.com/janoschbl/LSM/issues)

<br>

<img src="assets/screenshots/linux/safari-system-settings.png" width="880" alt="Safari and System Settings in separate windows next to a Linux terminal on Omarchy">

<sub>Safari and System Settings, running on Omarchy. Yes, that is a Mac next to my terminal.</sub>

</div>

<br>

## What this is

LSM boots macOS Tahoe in a VM and gives every Mac app its own window on your Linux desktop. There is no second desktop to switch to. Safari sits next to your terminal, and Xcode sits next to your editor.

It is a Linux port of [WSM](https://github.com/mxhm11cr/WSM), the Windows Subsystem for macOS by [mxhm11cr](https://github.com/mxhm11cr). The GPU side comes from [reims-vgpu](https://github.com/steelbrain/reims-vgpu), which maps Metal calls to Vulkan on your host.

This is an early preview and I'm building it in the open. Mac apps need an Intel build.

## Works today

| Distro | Status |
| --- | --- |
| **Omarchy 4** (Hyprland) | Works. This is what I test on. |
| Ubuntu and Debian | Next. |
| Fedora | Next. |
| Other distros | Probably, once the ones above are done. |

Also coming: proper window titles (every window is currently named after its app), plus smoother animation and video. The full list is on the [status page](https://janoschbl.github.io/LSM/status.html).

## Install

You need an x86-64 host with kernel 7.2 or newer, a working Vulkan driver, access to `/dev/kvm` and `/dev/udmabuf`, about 70 GB of free disk, and ideally 16 GB of RAM.

```sh
# build dependencies and the GPU layer (Omarchy)
sudo pacman -S --needed sdl3 cmake ninja gcc openssh
git clone https://github.com/steelbrain/reims-vgpu
reims-vgpu/scripts/install-ctl.sh

# LSM itself
git clone https://github.com/janoschbl/LSM.git
cd LSM
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
cmake --install build --prefix "$HOME/.local"
lsm doctor
```

Then download and install macOS. Read [Apple's license](https://www.apple.com/legal/sla/) first, because this command accepts it for you:

```sh
lsm setup --accept-license
```

That takes one to two hours, so start it and go do something else. If it gets interrupted, run the same command again.

## Use it

```sh
lsm run com.apple.Safari              # start the VM and open Safari (keep this terminal open)
lsm open com.apple.TextEdit           # open another app, from a second terminal
lsm install ~/Downloads/App.dmg       # also takes .pkg, .zip and .app
lsm desktop com.apple.Safari Safari   # add Safari to your app launcher
lsm stop                              # shut the VM down
```

Floating windows on Hyprland, monitor and keyboard settings, and troubleshooting are in the [documentation](https://janoschbl.github.io/LSM/).

<div align="center">

<img src="assets/screenshots/linux/xcode.png" width="880" alt="Xcode on Omarchy with a Swift source file open">

<sub>Xcode with a Swift project open.</sub>

</div>

## Thanks

[mxhm11cr](https://github.com/mxhm11cr) built WSM, which this is a port of. [steelbrain](https://github.com/steelbrain) built reims-vgpu, which makes the graphics work. macOS and related marks belong to Apple Inc. LSM is an independent project and has no connection to Apple.
