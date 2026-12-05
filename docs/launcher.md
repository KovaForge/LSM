# The LSM app

`lsm-launcher` (**LSM** in your app menu) shows every Mac app in the runtime, opens them, installs new ones, and turns any of them into a normal program on your desktop.

```sh
lsm-launcher                 # or LSM from the app menu, or the AppImage or installer-installed copy with no arguments
lsm-launcher ~/Downloads/App.dmg
```

## Before macOS is set up

Until macOS is set up, the app shows a setup guide instead of your apps. It checks this PC and fixes what it can (KVM access, installing Reims), lets you pick the folder for macOS, takes Apple's license, and then shows the download and each step. You can close the window while it runs. See [Set up macOS](setup.md#from-the-lsm-app).

## What it does

- **Lists your Mac apps** with their real icons: the ones you installed, and the ones built into macOS. LSM keeps the list in `~/.local/share/lsm/apps.tsv`, so it shows them while macOS is off. When macOS starts, the app asks it for the current list.
- **Opens them.** Click an app. When macOS is off, that starts it (about a minute the first time). Apps with a window get a dot and "Open".
- **Installs apps.** Click **Install app**, drop a `.dmg`, `.pkg` or `.zip` on the window, or open one with LSM from your file manager. New apps go into the app menu unless you turn that off in Settings.
- **Starts and stops macOS** from the header bar.

Right-click an app, or click its `⋯` button, for its options. The ones you see depend on your desktop:

| Option | What LSM does |
| --- | --- |
| Show in the app menu | Writes `~/.local/share/applications/lsm-<bundle id>.desktop`. Every desktop reads this folder. |
| Pin to the dash / Ubuntu Dock | Adds that entry to GNOME's favorites (`org.gnome.shell favorite-apps`). |
| Put on the desktop | Copies the entry to your desktop folder, marked executable and trusted. |
| Open when I log in | Adds the app to LSM's one login entry, which runs `lsm run <apps>`. |
| Keyboard shortcut | Binds keys to `lsm open <bundle id>` in Hyprland. |

Settings has **Start macOS when I log in**, **Add new apps to the app menu**, **Tile Mac windows** (Hyprland only), the system check (`lsm doctor`), and the log of the window session the app started.

## How each desktop gets them

The app menu entry is the same everywhere. The rest follows what your desktop can do. `lsm integration` prints what LSM found on yours.

| Desktop | App menu shows up in | Also | Opening at login |
| --- | --- | --- | --- |
| Omarchy | The Apps menu (Super+Alt+Space on Omarchy 4) | Shortcuts in `~/.config/hypr/lsm.lua`, listed in Omarchy's keybindings menu | XDG autostart (uwsm runs it) |
| Hyprland, other distros | Your launcher (wofi, fuzzel, rofi, …) | Shortcuts in `~/.config/hypr/lsm.lua` or `lsm.conf` | XDG autostart under uwsm, else an `exec-once` hook in LSM's Hyprland file |
| GNOME (Ubuntu, Fedora Workstation, Debian) | Activities | Pin to the dash, or Ubuntu Dock on Ubuntu. Desktop icons on Ubuntu, which ships the desktop icons extension. | XDG autostart |
| KDE Plasma (Kubuntu, Fedora KDE) | The application launcher (LSM runs `kbuildsycoca6`) | Desktop icons | XDG autostart |
| Xfce, Cinnamon, MATE | The Applications menu | Desktop icons | XDG autostart |

On Hyprland, LSM adds one line to your `hyprland.lua` (or `hyprland.conf`) the first time you set a shortcut. That line loads `lsm.lua`, which LSM rewrites on every change. Then LSM runs `hyprctl reload`. If Hyprland already uses your keys, the shortcut dialog says what for. Hyprland keeps keys it already uses, so you can't press those in the dialog, but you can type them.

## From the command line

Everything in the app is also an `lsm` command:

```sh
lsm apps --refresh                              # ask macOS for its apps (macOS must be running)
lsm app com.apple.dt.Xcode                      # what's set up for Xcode
lsm app com.apple.dt.Xcode menu on              # show it in the app menu
lsm app com.apple.dt.Xcode pin on               # GNOME: pin it to the dash
lsm app com.apple.dt.Xcode desktop on           # put it on the desktop
lsm app com.apple.dt.Xcode login on             # open it when you log in
lsm app com.apple.dt.Xcode shortcut "SUPER + ALT + X"
lsm config start-at-login yes
lsm integration
```

## Limits

- The app needs GTK 4.6 or newer. Every supported distro has it, and the `.deb`, `.rpm` and Arch package pull it in. The AppImage uses your system's GTK.
- GNOME pinning was tested against GNOME's own settings, not in a running GNOME Shell. KDE and Xfce desktop icons and the KDE menu refresh haven't been tried on those desktops yet.
- Uninstalling Mac apps isn't in the app yet. Use `lsm shell`, then `sudo rm -rf "/Applications/App.app"`, then `lsm apps --refresh`.
