# Status

LSM is a preview. It works on one distro today, and I'm adding the rest in the open. See the [roadmap](roadmap.md) for what comes next.

## Supported hosts

| Host | Status |
| --- | --- |
| Omarchy 4 (Hyprland) | Works. This is the tested setup. |
| Ubuntu and Debian | Planned, next. |
| Fedora | Planned, next. |
| Other distros | Planned after the ones above. |

## Apps I have run

| App | Result |
| --- | --- |
| Xcode 26.6 (universal, build 17F113) | Opens a Swift package and indexes it. `xcodebuild` builds an x86_64 executable that runs. Swift 6.3.3. |
| Safari | Works. |
| System Settings | Works. |
| Calculator | Works. |
| TextEdit | Works. |

Not tried yet: the iOS Simulator, code signing, and debugging on a real device.

## Known limits

- Mac apps need an Intel (x86-64) build. Universal apps work.
- The first setup takes one to two hours.
- Mac windows float. Hyprland needs a window rule for that, see [Hyprland setup](hyprland.md). Tiling by default is on the roadmap.

## Credits

[mxhm11cr](https://github.com/mxhm11cr) built [WSM](https://github.com/mxhm11cr/WSM), which this is a port of. [steelbrain](https://github.com/steelbrain) built [reims-vgpu](https://github.com/steelbrain/reims-vgpu). macOS belongs to Apple Inc. LSM is an independent project with no connection to Apple.
