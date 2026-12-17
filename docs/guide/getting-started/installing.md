---
title: Installing
description: "Get and install nidium"
---

# Installing

>Important: nidium is a work in progress: what it has changes, and it isn't ready for production yet.

There is no binary to download: nidium is built from its sources, with a few commands. See
[Building from the sources](../misc/building.md).

Once it's built, run an application with:

```sh
./bin/nidium.app/Contents/MacOS/nidium path/to/index.nml     # macOS
./bin/nidium path/to/index.nml                               # Linux
./bin/nidium-server script.js                                # without a window
```

[Your first application](first-application.md) explains what these files are.
