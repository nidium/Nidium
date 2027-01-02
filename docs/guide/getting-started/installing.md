---
title: Installing
description: "Get and install nidium"
---

# Installing

>Important: nidium is a work in progress. Its features change, and it isn't ready for production yet.

## macOS

nidium runs on Macs with Apple silicon.

1. Download the [latest version for macOS](https://www.nidium.org/downloads/macos), a `.dmg` file.
2. Open it, and drag nidium to `Applications`.
3. Add the `nidium` command to your `PATH`:

```sh
/Applications/nidium.app/Contents/MacOS/nidium install-cli
```

The command runs an application (`nidium path/to/index.nml`), and also makes macOS applications: see
[An application for macOS](macos.md).

## Linux

nidium runs on x86_64, on distributions with glibc 2.35 or later (Ubuntu 22.04, Debian 12, Fedora 36 and newer ones).
It draws its window with OpenGL, so it also needs a driver that gives an **OpenGL 3.2 core** context:
`glxinfo | grep "core profile version"` says what a machine gives (on Intel integrated graphics that means Sandy
Bridge, of 2011, or later). Where the driver of the hardware gives none, the software renderer of Mesa does
(`LIBGL_ALWAYS_SOFTWARE=1`), slowly. Without one a dialog says `The application can't be run : its window needs
OpenGL 3.2 core, which this driver doesn't give`, and nidium run from a terminal also prints what the driver does
give.

1. Download the [latest version for Linux](https://www.nidium.org/downloads/linux), a `.run` file.
2. Run it. It asks where to install nidium: `~/nidium` by default, for your user only.

```sh
sh Nidium-*-linux-x86_64.run
```

Then run an application with `~/nidium/nidium path/to/index.nml`.

## Windows

nidium runs on Windows 11, on x64 processors.

1. Download the [latest version for Windows](https://www.nidium.org/downloads/windows), a `.exe` installer.
2. Run it. It installs nidium for your user only, without asking for an administrator, opens `.nml` files with nidium, and adds
   the `nidium` command to your `PATH`. You can turn off the last two.

The installer isn't signed yet, so Windows warns that it protected your PC, because it doesn't know who published it. Choose "More info",
then "Run anyway". A computer with Smart App Control, or managed by a company, may refuse to run it. You can check
the file you downloaded against the checksums of the [release](https://github.com/nidium/Nidium/releases):

```powershell
Get-FileHash Nidium-*-windows-x64.exe
```

Open a new terminal, then run an application with `nidium path\to\index.nml`. To remove nidium, use "Installed apps" in the settings
of Windows.

There is also a `.zip`, which has the same `nidium.exe`: it contains everything it needs, and runs from any directory.

## Other versions

The [releases on GitHub](https://github.com/nidium/Nidium/releases) have the previous versions, what changed in each one, and
the checksums of the files. To use a change that isn't released yet, or to run nidium on an iPhone, [build it from the
sources](../misc/building.md).

[Your first application](first-application.md) explains how to write the `index.nml` file.
