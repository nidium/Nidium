---
title: "node:os"
description: "The system: memory, processors, user, directories, as in Node.js"
group: Node.js modules
---

# node:os

The functions of [the `os` of Node.js](https://nodejs.org/api/os.html), whose documentation applies.

```js
import os from "node:os";

os.platform();            // darwin, linux, win32 or ios
os.homedir();             // /Users/ada
os.cpus().length;         // 10
os.totalmem();            // 34359738368
```

| | |
|---|---|
| The system | `platform()`, `type()`, `release()`, `version()`, `machine()`, `arch()`, `endianness()`, `hostname()`, `uptime()` |
| Resources | `cpus()`, `availableParallelism()`, `loadavg()`, `totalmem()`, `freemem()`, `networkInterfaces()` |
| The user | `userInfo()`, `homedir()`, `tmpdir()` |
| Priority | `getPriority()`, `setPriority()` |
| Values | `EOL`, `devNull`, `constants` (the signals, the numbers of the errors, the priorities) |

The language of the user is in [`navigator.language`](navigator.md#language).
