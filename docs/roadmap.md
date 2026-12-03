# Roadmap

This is what I want to build. Nothing here has a date, and the order can change. The first two groups are plans. The last group is ideas.

## Next

- **Tiling by default.** Today Mac windows need a float rule in Hyprland, so they sit on top of your layout. I want them to join the tiling layout like any other window, with floating as the exception for dialogs and popups.
- **Ubuntu and Debian.** Tested on a stock install, with a `.deb` so you don't have to build from source.
- **Fedora.** Same thing, with an `.rpm`.
- **Other Hyprland and tiling setups.** Omarchy is the only tested host right now.

## Soon

- **A custom app launcher and installer.** Browse and install Mac apps without the terminal, instead of `lsm install ~/Downloads/App.dmg`.
- **Smoother animation.** Window animation and video should keep up with the host.
- **Lower input latency.** Keyboard and mouse should feel local.
- **Cleaner rendering** when Mac windows overlap.
- **Shared folders** between Linux and macOS.
- **Real window titles.** Window titles should follow what macOS shows, so your window switcher and bar are useful.

## Ideas

These are things that would be cool. I haven't committed to any of them.

- Open a `.dmg`, `.pkg` or `.app` from your file manager with LSM.
- Mac notifications as Linux notifications.
- Drag and drop files between Linux and macOS windows.
- HiDPI and fractional scaling that follows the host.
- Multi-monitor support.
- Mac menu bar mirrored into each app window.
- Suspend and resume the VM so apps open fast.
- A lighter runtime mode that uses less RAM and disk.
- The iOS Simulator, and USB passthrough for debugging on a real iPhone from Xcode.
- A setup wizard, so the first run needs no terminal.
- Packages for the AUR, Flatpak and AppImage.

If you want something on this list sooner, [open an issue](https://github.com/janoschbl/LSM/issues).
