# Set up macOS

LSM downloads macOS Tahoe from Apple and installs it into the VM for you.

:::{warning}
`--accept-license` accepts the [macOS Software License Agreement](https://www.apple.com/legal/sla/) on your behalf. Read it first, and run macOS only on hardware the license allows.
:::

```sh
lsm setup --accept-license
```

The run is unattended and takes one to two hours. Start it and do something else.

## From the LSM app

Open **LSM** from your app menu. Until macOS is set up, it shows a setup guide instead of your apps:

1. It checks this PC: KVM, Reims, LSM's macOS scripts, memory, processor and OpenSSH.
2. You pick the folder for macOS and accept Apple's license. The guide shows the free space on both drives. macOS's disk grows to about 60 GB, and the download is about 19.7 GB.
3. It runs `lsm setup` in the background and shows each step, the download's size, speed and time left, and the log.

You can close the window. Setup keeps running, and the guide shows where it is when you open LSM again. **Stop** ends the download, and **Continue setup** picks up where it stopped. `lsm setup` in a terminal shows up in the guide too.

To choose the folder from the command line, add `--vm-dir <dir>` to the first `lsm setup`.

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
