# How it works

The Linux host lives in `src/lsm/`. The scripts that run inside the macOS guest live in `src/lsm-guest/`.

1. **VM.** LSM uses [reims-ctl](https://github.com/steelbrain/reims-vgpu) to run QEMU with KVM. reims-vgpu maps the guest's Metal calls to your host GPU through Vulkan.
2. **Window tracking.** An SSH session into the guest reports each macOS window's bounds, stacking order and clipboard changes.
3. **Drawing.** LSM crops every window out of QEMU's VNC framebuffer and presents it through SDL3 as its own Linux window.
4. **Input.** Keyboard and mouse events go to the guest over the QEMU Machine Protocol (QMP). After input, LSM can also request a fresh frame over QMP.

On Hyprland, LSM resizes and places windows through `hyprctl`. See [Hyprland setup](hyprland.md).
