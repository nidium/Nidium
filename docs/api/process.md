---
title: process
description: "The process of the application"
group: Essentials
products: [frontend, server]
---

# process

The process of the application.

```js
console.log(JSON.stringify(process));
```

## Properties

### argv

```ts
readonly argv: string[]
```

The executable, the file it runs, then the arguments.

```js
console.log(JSON.stringify(process));
```

See also: [`Globals.process`](globals.md#process)

### env

```ts
readonly env: Record<string, string>
```

The environment variables of the process, as they were when it started.

The frontend sets `NODE_ENV` to `"development"` when the environment doesn't have it: the packages of npm read it to pick their build.

```js
console.log(process.env.HOME);
```

See also: [`Globals.process`](globals.md#process)

### workerId

```ts
readonly workerId: number
```

The number of the worker (server).

```js
console.log(JSON.stringify(process));
```

See also: [`Globals.process`](globals.md#process)

## Methods

### exit()

```ts
exit(code?: number): void
```

Ends the process at once, with an exit code.

Nothing runs after it: what was written on the standard output is flushed, the timers and the requests that wait are dropped. `window.quit()` closes a frontend application in order.

- `code`: The exit code of the process. Default: `0`

```js
process.exit(1);
```

See also: [`Globals.process`](globals.md#process), [`setSignalHandler()`](#setsignalhandler)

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

Who runs the process.

- Returns: object with details about the owner

```js
NidiumProcess.setOwner('daemon', 'www-data');
```

See also: [`Globals.process`](globals.md#process), [`setOwner()`](#setowner)

### setOwner()

```ts
setOwner(user: string | number, group?: string | number): void
```

Runs the process as another user, and another group. Throws when it isn't allowed.

- `user`: User whom should run this process
- `group`: Group whom should run this process

```js
NidiumProcess.setOwner('daemon', 'www-data');
```

See also: [`Globals.process`](globals.md#process), [`getOwner()`](#getowner)

### setSignalHandler()

```ts
setSignalHandler(callback: () => void): void
```

Calls a function when the process is asked to end (a signal), instead of ending.

- `cb`: Function to start if the process receives a signal

```js
NidiumProcess.setSignalHandler(function(){
console.log("got Kill");
})
```

See also: [`Globals.process`](globals.md#process), [`exit()`](#exit)

### shutdown()

```ts
shutdown(): void
```

Stops the event loop: the process ends once the current script returns, with the code 1. `exit()` chooses the code.

See also: [`exit()`](#exit), [`Globals.process`](globals.md#process)

### cwd()

```ts
cwd(): string
```

The current directory.

- Returns: the current path

```js
console.log(process.cwd());
```

See also: [`Globals.process`](globals.md#process), [`Globals.__filename`](globals.md#__filename), [`Globals.__dirname`](globals.md#__dirname), [`File.isDir()`](file.md#isdir), [`File.rmrf()`](file.md#rmrf)
