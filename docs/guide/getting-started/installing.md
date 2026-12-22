---
title: Installing
description: "Get and install nidium"
---

# Installing

>Important: nidium is a work in progress. Its features change, and it isn't ready for production yet.

There is no binary to download: you build nidium from its sources, with a few commands. See [Building from the
sources](../misc/building.md).

Once it's built, run an application with:

```sh
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml     # macOS
./bin/nidium path/to/index.nml                               # Linux
```

[Your first application](first-application.md) explains what this file is.

On macOS the executable is also the `nidium` command, which makes macOS applications. `install-cli` puts it in the
`PATH`, and [An application for macOS](macos.md) explains how to use it.

```sh
./bin/nidium.app/Contents/MacOS/nidium install-cli
nidium help
```
