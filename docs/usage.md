# Use LSM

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
| `lsm setup --repair` | Redoes only the account, SSH and auto-login step. |
| `lsm run [app ...]` | Starts the runtime and shows its app windows. |
| `lsm open <app>` | Opens a Mac app by bundle ID (`com.apple.Safari`), name, or path. |
| `lsm install <file>` | Installs a `.dmg`, `.pkg`, `.zip` or `.app` into the runtime. |
| `lsm desktop <bundle> [name]` | Adds a launcher entry for a Mac app. |
| `lsm shell [command]` | Opens a shell, or runs one command, inside the runtime. |
| `lsm status` | Prints the window session as JSON. |
| `lsm stop` | Shuts the runtime down. |

## Install an app

```sh
lsm install ~/Downloads/App.dmg
lsm open App
lsm desktop com.example.App "My App"
```

`lsm install` prints one `APP <bundle id>  <name>  <version>  <path>  <icon>` line per installed app on stdout, copies the app's icon to `~/.local/share/lsm/icons/`, and shows the matching `lsm desktop` command. Run that command to get a launcher with the real icon.

The app has to support x86-64. If a launch fails, try the bundle ID instead of the name.

## Troubleshooting

- Run `lsm doctor` first. It tells you what is missing.
- If macOS is installed but SSH or sign-in fails, run `lsm setup --repair`.
- If `lsm run` prints that it lost the connection, wait. It retries on its own.
- `reims-ctl doctor` shows the GPU and QEMU state.
- `lsm status` prints the window session as JSON. Pipe it into `jq` to read it.
