# Install

## Requirements

- An x86-64 Linux host with kernel 7.2 or newer.
- A working Vulkan driver.
- Access to `/dev/kvm` and `/dev/udmabuf`.
- About 70 GB of free disk space. 16 GB of RAM is recommended.
- Intel builds of the Mac apps you want to run.

LSM is tested on **Omarchy 4** with Hyprland. Other distros are not supported yet. See [Status](status.md).

## Install the dependencies

On Omarchy, install the build tools, then install [reims-vgpu](https://github.com/steelbrain/reims-vgpu), which provides the GPU layer and the `reims-ctl` tool LSM drives:

```sh
sudo pacman -S --needed sdl3 cmake ninja gcc openssh
git clone https://github.com/steelbrain/reims-vgpu
reims-vgpu/scripts/install-ctl.sh
```

## Build LSM

```sh
git clone https://github.com/janoschbl/LSM.git
cd LSM
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
cmake --install build --prefix "$HOME/.local"
```

Add `~/.local/bin` to your `PATH` if it is not there already.

## Check the host

```sh
lsm doctor
```

`lsm doctor` checks KVM, the guest scripts and SSH access to the runtime. Fix everything it flags before you continue. The GPU and QEMU checks live in `reims-ctl doctor`.

Next: [set up macOS](setup.md).
