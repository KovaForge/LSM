# Use LSM

The easiest way is the LSM app: open **LSM** from your app menu, or run `lsm-launcher`. It lists your Mac apps, opens them, installs new ones and adds them to your desktop. See [The LSM app](launcher.md). Everything below works from a terminal too.

## Start the window session

```sh
lsm run com.apple.Safari
```

This starts the VM, opens Safari, and shows every Mac window as a Linux window. Leave the terminal open. Press `Ctrl+C` to quit the viewer. The runtime keeps running.

## Commands

Run these from a second terminal.

| Command | What it does |
| --- | --- |
| `lsm doctor` | Checks the host and the runtime. |
| `lsm setup --accept-license` | Downloads and installs macOS. See [Set up macOS](setup.md). |
| `lsm setup --accept-license --vm-dir <dir>` | The same, with macOS in `<dir>`. Only before macOS exists. |
| `lsm setup --repair` | Redoes only the account, SSH and auto-login step. |
| `lsm run [app ...]` | Starts the runtime and shows its app windows. |
| `lsm open <app>` | Opens a Mac app by bundle ID (`com.apple.Safari`), name, or path. |
| `lsm install <file>` | Installs a `.dmg`, `.pkg`, `.zip` or `.app` into the runtime. |
| `lsm apps [--refresh]` | Lists the Mac apps. `--refresh` asks the running macOS and copies their icons. |
| `lsm app <bundle> [what value]` | Shows or changes how an app sits on your desktop: `menu`, `pin`, `desktop` and `login` take `on` or `off`, and `shortcut` takes keys like `"SUPER + ALT + X"` or `off`. See [The LSM app](launcher.md#from-the-command-line). |
| `lsm integration` | Shows what this distro and desktop support. |
| `lsm desktop <bundle> [name]` | Adds an app menu entry for a Mac app. `--remove` takes it away. |
| `lsm shell [command]` | Opens a shell, or runs one command, inside the runtime. |
| `lsm status` | Prints the window session as JSON. |
| `lsm pause` | Closes the window session and pauses macOS in memory. `lsm open` and `lsm run` resume it. Jobs inside macOS stop running while paused. |
| `lsm stop` | Shuts the runtime down. |

## Install an app

```sh
lsm install ~/Downloads/App.dmg
lsm open App
lsm app com.example.App menu on
```

`lsm install` prints one `APP <bundle id>  <name>  <version>  <path>  <icon>` line per installed app on stdout, copies the app's icon to `~/.local/share/lsm/icons/`, updates the app list, and shows the matching `lsm app` command. Run that command to get an app menu entry with the real icon. The LSM app does this for you.

The app has to support x86-64. If a launch fails, try the bundle ID instead of the name.

## Troubleshooting

- Run `lsm doctor` first. It tells you what is missing.
- If setup stops, read the end of `~/.local/share/lsm/setup.log` (from the app) or the terminal. The error names reims-ctl's reason when reims-ctl failed. Then run setup again.
- If macOS is installed but SSH or sign-in fails, run `lsm setup --repair`.
- If `lsm run` prints that it lost the connection, wait. It retries on its own.
- If `lsm prepare` (the Reims install) fails, the app shows why and **Try again** continues. The output is in `~/.local/share/lsm/prepare.log`.
- `reims-ctl doctor` shows the GPU and QEMU state.
- `lsm status` prints the window session as JSON. Pipe it into `jq` to read it.
