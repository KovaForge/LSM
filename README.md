<div align="center">

<img src="assets/branding/lsm-logo.png" width="140" alt="The macOS Finder face in front of the green Omarchy logo">

# LSM

**Linux Subsystem for macOS**

Run Safari, Xcode and the rest of your Mac apps as normal windows on your Linux desktop.

<img src="assets/branding/lsm-platform-badge.svg" alt="Platform: Linux x86-64"> <img src="assets/branding/lsm-runtime-badge.svg" alt="Runtime: macOS Tahoe"> <img src="assets/branding/lsm-status-badge.svg" alt="Status: alpha">

[**Documentation**](https://janoschbl.github.io/LSM/) · [**Install**](https://janoschbl.github.io/LSM/install.html) · [Roadmap](https://janoschbl.github.io/LSM/roadmap.html) · [Status](https://janoschbl.github.io/LSM/status.html) · [Report a bug](https://github.com/janoschbl/LSM/issues)

<br>

<img src="assets/screenshots/linux/lsm-apps.png" width="880" alt="Safari, Xcode, Calculator and System Settings as separate windows on an Omarchy desktop">

<sub>Safari, Xcode, Calculator and System Settings on one Omarchy desktop. Every window is a real Linux window.</sub>

</div>

<br>

> [!WARNING]
> **LSM is alpha software.** Only Omarchy 4 with Hyprland has been used with real hardware. The Ubuntu, Debian and Fedora packages are built and checked automatically in containers, but nobody has booted macOS with them on those distros yet. Expect bugs, and keep backups.

## What this is

LSM boots macOS Tahoe in a VM and gives every Mac app its own window on your Linux desktop. There is no second desktop to switch to. Safari sits next to your terminal, and Xcode sits next to your editor.

It is a Linux port of [WSM](https://github.com/mxhm11cr/WSM), the Windows Subsystem for macOS by [mxhm11cr](https://github.com/mxhm11cr). The GPU side comes from [reims-vgpu](https://github.com/steelbrain/reims-vgpu), which maps Metal calls to Vulkan on your host.

This is an alpha and I'm building it in the open. Mac apps need an Intel build.

## Xcode runs

The universal Xcode 26.6 (the build that ships both x86_64 and arm64) runs inside LSM. I checked this before writing it down: Xcode opens a Swift package, indexes it, and `xcodebuild` builds an x86_64 executable that runs. The Swift toolchain is 6.3.3. That is the Xcode in the screenshot above.

What I have not tried yet: the iOS Simulator, signing, and debugging on a real device.

## The LSM app

Open **LSM** from your app menu (or run `lsm-launcher`). It lists every Mac app with its icon, opens them, and installs `.dmg`, `.pkg` and `.zip` files you pick or drop on it. Right-click an app to put it in your app menu, pin it to GNOME's dash, put it on the desktop, open it at login, or give it a Hyprland shortcut. LSM picks what fits your desktop. On Omarchy, Xcode then opens from the Apps menu (Super+Alt+Space) like any other program. Details are in the [LSM app guide](https://janoschbl.github.io/LSM/launcher.html).

## Works today

| Distro | Status |
| --- | --- |
| **Omarchy 4** (Hyprland) | Works. This is what I test on. |
| Ubuntu 22.04+ and Debian 12+ | Alpha `.deb`. Installs and passes `lsm doctor` checks in CI containers. Not verified on hardware. |
| Fedora 43+ | Alpha `.rpm`. Same checks as above. Not verified on hardware. |
| Other x86-64 distros | Alpha AppImage and `.tar.gz`. Not verified on hardware. |

## Roadmap

Nothing below is promised for a date. This is what I want to build, roughly in order.

- **Tiling by default.** Mac windows currently need a float rule in Hyprland. I want them to behave like any other window in your tiling layout.
- **Ubuntu, Debian and Fedora on real hardware.** Alpha packages exist now. Next is booting macOS with them on stock installs.
- **Smoother animation and lower input latency.**
- **Cleaner rendering** when Mac windows overlap, and shared folders between Linux and macOS.

The long version, including ideas I haven't committed to, is on the [roadmap page](https://janoschbl.github.io/LSM/roadmap.html).

## Install

You need an x86-64 host with kernel 7.2 or newer, a working Vulkan driver, access to `/dev/kvm` and `/dev/udmabuf`, about 70 GB of free disk, and ideally 16 GB of RAM. 

### From a release (alpha)

Every push to `main` publishes a [prerelease](https://github.com/janoschbl/LSM/releases). Download **`LSM-Installer-<version>-x86_64.run`**, allow executing it in your file manager (or run `sh LSM-Installer-*.run`), and open it. It installs LSM and opens the LSM app, which installs Reims for you, fixes KVM access, then sets up macOS. No terminal needed. The other files:

```sh
sudo apt install ./lsm_<version>_amd64.deb          # Ubuntu 22.04+, Debian 12+
sudo dnf install ./lsm-<version>.x86_64.rpm         # Fedora 43+
chmod +x LSM-<version>-x86_64.AppImage              # any distro; run it without arguments for the app
./LSM-<version>-x86_64.AppImage doctor
```

On Arch and Omarchy, `packaging/arch/PKGBUILD` builds a native package: `cd packaging/arch && makepkg -si`.

Check the download with `sha256sum -c SHA256SUMS` and `gh attestation verify <file> -R janoschbl/LSM`. Details are in the [install guide](https://janoschbl.github.io/LSM/install.html).

### From source

Source builds need [Reims](https://github.com/steelbrain/reims-vgpu#install-reims-ctl) too; `lsm prepare` installs it.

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

Then download and install macOS. The easiest way is the **LSM** app from your app menu (`lsm-launcher`): until macOS is set up, it walks you through the setup and shows the download and every step. See [Set up macOS](docs/setup.md#from-the-lsm-app).

From a terminal instead, read [Apple's license](https://www.apple.com/legal/sla/) first, because this command accepts it for you:

```sh
lsm setup --accept-license
```

That takes one to two hours, so start it and go do something else. If it gets interrupted, run the same command again. It needs about 80 GB free: 19.7 GB for the download and up to 60 GB for macOS's disk.

## Use it

```sh
lsm run com.apple.Safari              # start the VM and open Safari (keep this terminal open)
lsm open com.apple.TextEdit           # open another app, from a second terminal
lsm install ~/Downloads/App.dmg       # also takes .pkg, .zip and .app
lsm desktop com.apple.Safari Safari   # add Safari to your app launcher
lsm stop                              # shut the VM down
```

Floating windows on Hyprland, monitor and keyboard settings, and troubleshooting are in the [documentation](https://janoschbl.github.io/LSM/).

## Thanks

[mxhm11cr](https://github.com/mxhm11cr) built WSM, which this is a port of. [steelbrain](https://github.com/steelbrain) built reims-vgpu, which makes the graphics work. macOS and related marks belong to Apple Inc. LSM is an independent project and has no connection to Apple.
