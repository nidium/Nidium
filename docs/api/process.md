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

The environment variables, as they were when the process started.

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

Nothing runs after it. The standard output is flushed, but pending timers and requests are dropped. To close the application cleanly, use `window.quit()`.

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

Returns the user and the group that run the process.

```js
console.log(process.getOwner().user);
```

### setOwner()

```ts
setOwner(user: string | number, group?: string | number): void
```

Runs the process as another user and group. Throws if this isn't allowed.

- `user`: The user name or ID
- `group`: The group name or ID. Without it, the group doesn't change

```js
process.setOwner('daemon', 'www-data');
```

### cwd()

```ts
cwd(): string
```

Returns the application's directory, which contains its NML file, with a `/` at the end. This isn't the directory nidium was started from.

- Returns: the path of the directory

```js
console.log(process.cwd());
```

See also: [`Globals.process`](globals.md#process), [`Globals.__filename`](globals.md#__filename), [`Globals.__dirname`](globals.md#__dirname), [`File.isDir()`](file.md#isdir), [`File.rmrf()`](file.md#rmrf)
