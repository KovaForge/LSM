# Configuration

Set these variables in the terminal where you run `lsm run`.

| Variable | Effect |
| --- | --- |
| `LSM_MONITOR=HDMI-A-1` | Fits the VM's screen to this Hyprland monitor instead of the largest one. |
| `LSM_RESOLUTION=1920x1080` | Sets the VM's resolution directly. |
| `LSM_KEEP_RESOLUTION=1` | Keeps a running VM at its current resolution. By default, LSM may restart the VM when the resolution has to change. |
| `LSM_KEYBOARD=de` | Sets the macOS keyboard layout. Otherwise LSM reads `XKBLAYOUT` from `/etc/vconsole.conf`. |
| `LSM_ROOT=/path` | Stores LSM's runtime state here instead of under `$XDG_DATA_HOME/lsm`, which is usually `~/.local/share/lsm`. |

## Coming from the WSM Linux port

Legacy `WSM_*` variables still work when the matching `LSM_*` variable is unset. LSM also recognizes the older `wsm-default` VM and its guest account.
