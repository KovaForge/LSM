# LSM

**Linux Subsystem for macOS.** LSM boots macOS Tahoe in a VM and shows each Mac app as its own window on your Linux desktop.

```{image} ../assets/screenshots/linux/lsm-apps.png
:alt: Safari, Xcode, Calculator and System Settings as separate windows on an Omarchy desktop
:width: 100%
```

It is a Linux port of [WSM](https://github.com/mxhm11cr/WSM), built on [reims-vgpu](https://github.com/steelbrain/reims-vgpu) for GPU acceleration. It is **alpha** software. I test it on Omarchy 4 with Hyprland, and that is the only setup that works so far. An alpha one-file installer, `.deb`, `.rpm` and AppImage exist for Ubuntu, Debian, Fedora and other distros, but they are not verified on real hardware yet. The universal Xcode 26.6 runs too, see [Status](status.md).

::::{grid} 1 1 2 2
:gutter: 3

:::{grid-item-card} Install
:link: install
:link-type: doc
Download one installer file, open it, and follow the LSM app. No terminal needed.
:::

:::{grid-item-card} Set up macOS
:link: setup
:link-type: doc
Download macOS Tahoe from Apple and install it. Takes one to two hours.
:::

:::{grid-item-card} Use it
:link: usage
:link-type: doc
Open apps, install `.dmg` files, add launcher entries.
:::

:::{grid-item-card} Status and roadmap
:link: status
:link-type: doc
What works today, and what I want to build next.
:::
::::

```{toctree}
:hidden:
:caption: Get started

install
setup
usage
launcher
```

```{toctree}
:hidden:
:caption: Configure

hyprland
configuration
```

```{toctree}
:hidden:
:caption: Background

how-it-works
status
roadmap
releases
```
