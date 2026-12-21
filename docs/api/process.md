---
title: process
description: "The process of the application"
group: Essentials
---

# process

The process of the application.

```js
console.log(process.argv[1], process.cwd());
```

## Properties

### argv

```ts
readonly argv: string[]
```

The executable, the file it runs, then the arguments.

```js
console.log(process.argv);    // /path/to/nidium,/path/to/index.nml
```

### env

```ts
readonly env: Record<string, string>
```

The environment variables of the process, as they were when it started.

nidium sets `NODE_ENV` to `"development"` when the environment doesn't have it: the packages of npm read it to pick their build.

```js
console.log(process.env.HOME);
```

## Methods

### exit()

```ts
exit(code?: number): void
```

Ends the process at once, with an exit code.

Nothing runs after it: what was written on the standard output is flushed, the timers and the requests that wait are dropped. `window.quit()` closes the application in order.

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

Who runs the process.

```js
console.log(process.getOwner().user);
```

### setOwner()

```ts
setOwner(user: string | number, group?: string | number): void
```

Runs the process as another user, and another group. Throws when it isn't allowed.

- `user`: Its name or its number
- `group`: Its name or its number. Without it, the group of the process doesn't change

```js
process.setOwner('daemon', 'www-data');
```

### cwd()

```ts
cwd(): string
```

The directory of the application (the one its NML file is in), with a `/` at the end. It isn't the directory nidium was started from.

- Returns: the current path

```js
console.log(process.cwd());
```

See also: [`Globals.process`](globals.md#process), [`Globals.__filename`](globals.md#__filename), [`Globals.__dirname`](globals.md#__dirname), [`File.isDir()`](file.md#isdir), [`File.rmrf()`](file.md#rmrf)
