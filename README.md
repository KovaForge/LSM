<p align="center">
  <img src="assets/branding/lsm-logo.png" width="160" alt="The macOS Finder face in front of the green Omarchy logo">
</p>
<h1 align="center">LSM · Linux Subsystem for macOS</h1>
<p align="center">
  <strong>Run macOS apps alongside your Linux apps.</strong><br>
  <a href="https://github.com/mxhm11cr/WSM">WSM (Windows Subsystem for macOS)</a>, ported to <a href="https://omarchy.org/">Omarchy</a>.
</p>

LSM runs macOS Tahoe in a VM and gives each Mac app its own window on your Linux desktop. It's an early preview that I've tested on Omarchy with Hyprland. Mac apps need an Intel build.

[Install LSM](#install)

## Screenshots

![Safari and System Settings in separate windows over a Linux terminal](assets/screenshots/linux/safari-system-settings.png)

*Safari and System Settings on Omarchy.*

![Xcode on Omarchy with a Swift source file open](assets/screenshots/linux/xcode.png)

*Xcode with a Swift project open.*

## Install

You'll need an x86-64 Linux host with kernel 7.2 or newer, a working Vulkan driver, and access to `/dev/kvm` and `/dev/udmabuf`. Allow about 70 GB of free disk space. I recommend 16 GB of RAM.

On Omarchy, install the build dependencies and [reims-vgpu](https://github.com/steelbrain/reims-vgpu):

```sh
sudo pacman -S --needed sdl3 cmake ninja gcc openssh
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

Add `~/.local/bin` to your `PATH` if it isn't there already.

## Set up macOS

Read the [macOS Software License Agreement](https://www.apple.com/legal/sla/) before accepting it:

```sh
lsm setup --accept-license
```

The first setup downloads and installs macOS Tahoe. Allow one to two hours. If setup is interrupted, rerun the same command.

## Open and install apps

Start the window session with Safari:

```sh
lsm run com.apple.Safari
```

Leave that terminal open. From another terminal:

```sh
lsm open com.apple.TextEdit           # open another app
lsm install ~/Downloads/App.dmg      # also accepts .pkg, .zip, and .app
lsm desktop com.apple.Safari Safari  # add Safari to the Linux app launcher
lsm stop                             # shut down the VM
```

See the [Linux host guide](docs/LINUX.md) for floating windows on Hyprland, monitor settings, and troubleshooting.

## Things I'm still working on

- Smoother animation and video.
- Cleaner rendering when Mac windows overlap.
- Shared folders between Linux and macOS.

Thanks to [mxhm11cr](https://github.com/mxhm11cr) for WSM and [steelbrain](https://github.com/steelbrain) for reims-vgpu.
