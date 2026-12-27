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

`node:os` (or `os`) isn't the [`OS`](os.md) of nidium, in capitals, which has the language of the user.
