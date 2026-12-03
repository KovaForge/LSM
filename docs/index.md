# LSM

**Linux Subsystem for macOS.** LSM boots macOS Tahoe in a VM and shows each Mac app as its own window on your Linux desktop.

```{image} ../assets/screenshots/linux/safari-system-settings.png
:alt: Safari and System Settings in separate windows next to a Linux terminal on Omarchy
:width: 100%
```

It is a Linux port of [WSM](https://github.com/mxhm11cr/WSM), built on [reims-vgpu](https://github.com/steelbrain/reims-vgpu) for GPU acceleration. It is an early preview. I test it on Omarchy 4 with Hyprland, and that is the only setup that works so far. Ubuntu, Debian and Fedora are next.

::::{grid} 1 1 2 2
:gutter: 3

:::{grid-item-card} Install
:link: install
:link-type: doc
Build LSM and its dependencies on Omarchy.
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

:::{grid-item-card} Status
:link: status
:link-type: doc
What works, what is coming, and the known limits.
:::
::::

```{toctree}
:hidden:
:caption: Get started

install
setup
usage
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
```
