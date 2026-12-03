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

## Try a CI build

Download the `lsm-linux-x86_64-candidate-*` artifact from a successful run of
**LSM Linux preview** in Depot CI. Extract the artifact, then verify and unpack
the archive:

```sh
sha256sum -c SHA256SUMS
tar -xzf LSM-linux-x86_64.tar.gz
cd LSM-linux-x86_64
bash runtime-deps.sh            # Print the client dependency commands.
bash runtime-deps.sh --install  # Install the client libraries.
./bin/lsm doctor
```

The archive includes SDL3 and LSM's guest scripts. Install [Reims](https://github.com/steelbrain/reims-vgpu#install-reims-ctl)
separately. The workflow tests the same binary in Ubuntu 24.04, Ubuntu 26.04,
Debian 13, and Fedora 45 containers. Those tests cover the Linux userland,
including whether LSM can find its installed guest scripts. Desktop and macOS
guest support still depend on the host kernel, KVM, and Vulkan. A container pass
does not qualify a distro as supported.

To remove the client, delete the extracted directory. The VM and user
configuration are stored separately.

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
