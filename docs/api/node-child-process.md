---
title: "node:child_process"
description: "Runs other programs, as in Node.js"
group: Node.js modules
---

# node:child_process

Runs other programs, with the functions of [the `child_process` of Node.js](https://nodejs.org/api/child_process.html), whose documentation applies. Not on iOS, which doesn't allow it.

```js
import { execFile, spawn } from "node:child_process";

execFile("git", ["--version"], (error, stdout) => {
    console.log(error ? error.message : stdout);
});

const ping = spawn("ping", ["-c", "3", "127.0.0.1"]);

ping.stdout.setEncoding("utf8");
ping.stdout.on("data", (text) => console.log(text));
ping.on("close", (code) => console.log("ended with", code));
```

- `spawn()` starts a program and returns a `ChildProcess`: its `stdin`, `stdout` and `stderr` are streams, it has `pid`, `exitCode`, `signalCode`, `kill()`, `ref()` and `unref()`, and the events `spawn`, `exit`, `close` and `error`.
- `execFile()` runs a program and gives what it wrote. `exec()` does the same with a line for the shell: don't put what a user typed in it.
- `spawnSync()`, `execFileSync()` and `execSync()` wait for the end of the program. The interface doesn't move in the meantime.

A program that doesn't exist is an `error` event (or the error of the callback) with the code `ENOENT`.

An application opened from the Finder doesn't have the `PATH` of your shell: give the full path of what isn't in `/usr/bin` or `/bin`.

## What differs from Node.js

- `fork()` and the `"ipc"` channel throw: there is no Node.js to run. Use a [`Thread`](thread.md), or `spawn()`.
- The stream of another child can't be given as `stdio`. Use `one.stdout.pipe(two.stdin)`.
