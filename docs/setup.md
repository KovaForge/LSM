# Set up macOS

LSM downloads macOS Tahoe from Apple and installs it into the VM for you.

:::{warning}
`--accept-license` accepts the [macOS Software License Agreement](https://www.apple.com/legal/sla/) on your behalf. Read it first, and run macOS only on hardware the license allows.
:::

```sh
lsm setup --accept-license
```

The run is unattended and takes one to two hours. Start it and do something else.

## If setup stops partway

Run the same command again. It picks up where it left off.

If macOS is installed but the automatic sign-in or SSH access is broken, redo only that step:

```sh
lsm setup --repair
```

## After setup

The VM no longer needs the downloaded installer image. It lives in `~/.local/share/reims-ctl/installers/`, and you can delete it to get the space back.

Next: [open your first app](usage.md).
