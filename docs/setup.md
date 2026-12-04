# Set up macOS

LSM downloads macOS Tahoe from Apple and installs it into the VM for you.

:::{warning}
`--accept-license` accepts the [macOS Software License Agreement](https://www.apple.com/legal/sla/) on your behalf. Read it first, and run macOS only on hardware the license allows.
:::

```sh
lsm setup --accept-license
```

The run is unattended and takes one to two hours. Start it and do something else.

:::{important}
Don't click through Apple's Setup Assistant if the VM window is visible during setup (`REIMS_VGPU_WINDOW=1`). Creating an account there can turn on FileVault, and setup then fails in Recovery with "macOS couldn't be set up for LSM". Leave the window alone, or start over with a fresh setup.
:::

## If setup stops partway

Run the same command again. It picks up where it left off.

If macOS is installed but the automatic sign-in or SSH access is broken, redo only that step:

```sh
lsm setup --repair
```

## After setup

The VM no longer needs the downloaded installer image. It lives in `~/.local/share/reims-ctl/installers/`, and you can delete it to get the space back.

Next: [open your first app](usage.md).
