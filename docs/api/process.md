---
title: process
description: "The application's process"
group: Essentials
---

# process

The application's process.

```js
console.log(process.argv[1], process.cwd());
```

## Properties

### argv

```ts
readonly argv: string[]
```

The path of the executable, the file it runs, then the arguments.

```js
console.log(process.argv);    // /path/to/nidium,/path/to/index.nml
```

### env

```ts
readonly env: Record<string, string>
```

The environment variables, as they were when the process started. You can change them: a value becomes a string, and the programs started with [`node:child_process`](node-child-process.md) get them.

If `NODE_ENV` isn't set, nidium sets it to `"development"`, because npm packages read it to pick their build.

```js
console.log(process.env.HOME);
```

## Methods

### exit()

```ts
exit(code?: number): void
```

Ends the process immediately, with an exit code.

The listeners of the `exit` event run, and nothing after them: pending timers and requests are dropped. To close the application cleanly, use `window.quit()`.

- `code`: The exit code of the process. Default: `0`

```js
process.exit(1);
```

### getOwner()

```ts
getOwner(): {
  /** User ID */
  uid: number
  /** Group ID */
  gid: number
  /** User name */
  user: string
  /** Group name */
  group: string
}
```

Returns the user and the group that run the process. Throws on Windows.

```js
console.log(process.getOwner().user);
```

### setOwner()

```ts
setOwner(user: string | number, group?: string | number): void
```

Runs the process as another user and group. Throws if this isn't allowed, and on Windows.

- `user`: The user name or ID
- `group`: The group name or ID. Without it, the group doesn't change

```js
process.setOwner('daemon', 'www-data');
```

### cwd()

```ts
cwd(): string
```

Returns the current directory: the application's directory, which contains its NML file, until `process.chdir()` changes it. This isn't the directory nidium was started from.

- Returns: the path of the directory

```js
console.log(process.cwd());
```

## As in Node.js

`process` is also the module `node:process`, and has most of what [the one of Node.js](https://nodejs.org/api/process.html) has: what is in the table below, for which its documentation applies. It's an [`EventEmitter`](node-events.md).

```js
process.nextTick(() => console.log("once this code is done"));
process.on("SIGTERM", () => window.quit());
process.on("uncaughtException", (error) => console.log("not caught:", error.message));
process.stdout.write("without a new line");
```

| | |
|---|---|
| The process | `pid`, `ppid`, `title`, `argv0`, `execPath`, `execArgv`, `exitCode`, `uptime()`, `umask()`, `chdir()`, `kill()`, `abort()`, `reallyExit()`, `debugPort` |
| The system | `platform` (`darwin`, `linux`, `win32` or `ios`), `arch`, `version`, `versions`, `release`, `features`, `config` |
| Input and output | `stdin`, `stdout`, `stderr` |
| Time | `nextTick()`, `hrtime()`, `hrtime.bigint()` |
| Resources | `memoryUsage()`, `cpuUsage()`, `resourceUsage()`, `availableMemory()`, `constrainedMemory()`, `getActiveResourcesInfo()` |
| Errors | `emitWarning()`, `setUncaughtExceptionCaptureCallback()`, `hasUncaughtExceptionCaptureCallback()` |
| Users (not on Windows) | `getuid()`, `geteuid()`, `getgid()`, `getegid()`, `getgroups()`, `setuid()`, `seteuid()`, `setgid()`, `setegid()` |
| Modules | `getBuiltinModule()` |

As in Node.js, what `nextTick()` is given runs before the promises that wait, except at the top level of a module, where the promises go first.

Its events are `exit`, `uncaughtException`, `uncaughtExceptionMonitor`, `unhandledRejection`, `warning`, and the signals (`SIGINT`, `SIGTERM`...). There is no `beforeExit`: an application waits for its window to close.

What isn't in the table doesn't exist, for example `loadEnvFile()`, `execve()`, `setgroups()`, `initgroups()`, `threadCpuUsage()`, `finalization` and `report`.

`process.versions.node` isn't defined, because packages look at it to know if they run in Node.js. `process.versions.nidium` and `process.versions.v8` are.

See also: [`Globals.process`](globals.md#process), [`Globals.__filename`](globals.md#__filename), [`Globals.__dirname`](globals.md#__dirname), [`File.isDir()`](file.md#isdir), [`File.rmrf()`](file.md#rmrf)
