# How it works

The Linux host lives in `src/lsm/`. The scripts that run inside the macOS guest live in `src/lsm-guest/`.

1. **VM.** LSM uses [reims-ctl](https://github.com/steelbrain/reims-vgpu) to run QEMU with KVM. reims-vgpu maps the guest's Metal calls to your host GPU through Vulkan.
2. **Window tracking.** An SSH session into the guest reports each macOS window's bounds, stacking order and clipboard changes.
3. **Drawing.** LSM crops every window out of QEMU's VNC framebuffer and presents it through SDL3 as its own Linux window.
4. **Input.** Keyboard and mouse events go to the guest over the QEMU Machine Protocol (QMP). After input, LSM can also request a fresh frame over QMP. LSM gives QEMU two QMP sockets of its own, for input and for frames, in `$XDG_RUNTIME_DIR/lsm`. When the VM was started from another session, or by an older LSM that kept them in the VM folder, LSM uses the sockets the running QEMU was started with, so a restart isn't needed.

On Hyprland, LSM resizes and places windows through `hyprctl`. See [Hyprland setup](hyprland.md).
