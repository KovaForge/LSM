# Install

## Requirements

- An x86-64 Linux host with kernel 7.2 or newer.
- A working Vulkan driver.
- Access to `/dev/kvm` and `/dev/udmabuf`.
- About 70 GB of free disk space. 16 GB of RAM is recommended.
- Intel builds of the Mac apps you want to run.

LSM is tested on **Omarchy 4** with Hyprland. Packages for other distros exist as alpha builds, but nobody has run macOS with them on those distros yet. See [Status](status.md).

## Install the dependencies

On Omarchy, install the build tools, then install [reims-vgpu](https://github.com/steelbrain/reims-vgpu), which provides the GPU layer and the `reims-ctl` tool LSM drives:

```sh
sudo pacman -S --needed sdl3 gtk4 lz4 pkgconf cmake ninja gcc openssh
git clone https://github.com/steelbrain/reims-vgpu
reims-vgpu/scripts/install-ctl.sh
```

## Install a release (alpha)

```{warning}
These packages are **alpha builds and not verified on real hardware**. CI installs each one in
Ubuntu 22.04, 24.04 and 26.04, Debian 12 and 13, and Fedora 43 and 45 containers, runs
`lsm doctor`, checks that the LSM app loads with that distro's GTK, sets up app menu entries,
login entries, desktop icons and Hyprland shortcuts in a scratch home, and uninstalls it again.
Those checks do not start a VM, use KVM, or touch a GPU. Booting macOS has only been tested on
Omarchy.
```

Every push to `main` publishes a [prerelease](https://github.com/janoschbl/LSM/releases) named
`vX.Y.Z-alpha.N`. Each one has the same binary in four forms:

| File | Use it on | Install |
| --- | --- | --- |
| `lsm_<version>_amd64.deb` | Ubuntu 22.04+, Debian 12+ and derivatives | `sudo apt install ./lsm_<version>_amd64.deb` |
| `lsm-<version>.x86_64.rpm` | Fedora 43+ | `sudo dnf install ./lsm-<version>.x86_64.rpm` |
| `LSM-<version>-x86_64.AppImage` | Any x86-64 distro with glibc 2.34+ and GTK 4.6+ | `chmod +x` it. Without arguments it opens the LSM app; with arguments it's `lsm` |
| `LSM-linux-x86_64.tar.gz` | Anywhere, without root for LSM itself | Extract, run `bash runtime-deps.sh --install`, use `bin/lsm` |

Check what you downloaded before you install it:

```sh
sha256sum -c --ignore-missing SHA256SUMS
gh attestation verify lsm_<version>_amd64.deb -R janoschbl/LSM   # built by this repo's workflow
```

The `.deb` and `.rpm` install `lsm` and the LSM app (`lsm-launcher`, **LSM** in the app menu) to
`/usr/bin` and pull in the libraries they need, GTK 4 included. For the
AppImage, copy it to `~/.local/bin/lsm` so `lsm` works as a command and launcher entries from
`lsm desktop` keep pointing at it. The AppImage needs FUSE; without it, run it with
`--appimage-extract-and-run`.

Install [Reims](https://github.com/steelbrain/reims-vgpu#install-reims-ctl) separately. No package
includes it.

To remove LSM, run `sudo apt remove lsm` or `sudo dnf remove lsm`, or delete the AppImage or the
extracted directory. Your VM and settings in `~/.local/share/lsm` and `~/.local/share/reims-ctl`
stay until you delete them.

## Arch Linux and Omarchy

`packaging/arch/PKGBUILD` builds the `lsm-git` package from Git, against Arch's own SDL3 and GTK 4:

```sh
git clone https://github.com/janoschbl/LSM.git
cd LSM/packaging/arch
makepkg -si
```

It builds `main`. Set `LSM_BRANCH=dev` to build another branch, or `LSM_GIT=file:///path/to/clone`
to build a local clone. `sudo pacman -R lsm-git` removes it.

## Build from source

```sh
git clone https://github.com/janoschbl/LSM.git
cd LSM
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
cmake --install build --prefix "$HOME/.local"
```

Add `~/.local/bin` to your `PATH` if it is not there already. The LSM app is built when GTK 4.6
or newer is installed (`libgtk-4-dev` on Debian and Ubuntu, `gtk4-devel` on Fedora, `gtk4` on Arch).
`-DLSM_LAUNCHER=OFF` skips it.

To run the tests, which need no VM, use `ctest --test-dir build --output-on-failure`. The package builds run them too.

## Check the host

```sh
lsm doctor
```

`lsm doctor` checks KVM, the guest scripts and SSH access to the runtime. Fix everything it flags before you continue. The GPU and QEMU checks live in `reims-ctl doctor`.

Next: [set up macOS](setup.md).
