# LSM for Linux (alpha)

This is an **alpha build, not verified on real hardware** outside Omarchy.

Run `bash runtime-deps.sh` to print the client dependency commands. Run
`bash runtime-deps.sh --install` to install them. It knows Debian, Ubuntu, Fedora, Arch and
distros based on them.

The LSM app installs Reims for you (`lsm prepare`). By hand, see
[Reims](https://github.com/steelbrain/reims-vgpu#install-reims-ctl). You need an x86-64 host with Linux 7.2 or newer, working Vulkan,
and access to `/dev/kvm` and `/dev/udmabuf`. Then run `./bin/lsm doctor`.
`./bin/lsm-launcher` is the LSM app. It needs GTK 4.6 or newer, which `runtime-deps.sh` installs.
Add the extracted `bin` directory to your `PATH` if you use `lsm desktop`
to create app shortcuts.

See the [LSM installation and setup guide](https://janoschbl.github.io/LSM/install.html)
for the remaining steps. Removing this directory leaves your VM data in place.
