---
title: console
description: "Writes on the standard output."
group: Essentials
---

# console

Writes on the standard output, errors included. Values are converted with `String()`, so an object is `[object Object]`: use `JSON.stringify()` or `console.dump()`.

While the console window is shown (`console.show()`), the output goes there instead of the standard output. There is no console window on iOS.

```js
console.log("loaded", files.length, "files");
```

## Methods

### log()

```ts
log(...values: any[]): void
```

Writes values, separated by spaces.

### info()

```ts
info(...values: any[]): void
```

The same as `log()`.

### warn()

```ts
warn(...values: any[]): void
```

The same as `log()`.

### error()

```ts
error(...values: any[]): void
```

The same as `log()`.

### write()

```ts
write(text: string): void
```

Writes a text, without a line feed.

### debug()

```ts
debug(...values: any[]): void
```

The same as `log()`.

### dir()

```ts
dir(value: any): void
```

Writes one value, as `log()` does.

### dirxml()

```ts
dirxml(...values: any[]): void
```

The same as `log()`.

### table()

```ts
table(value: any): void
```

The same as `log()`: there are no columns.

### dump()

```ts
dump(...values: any[]): void
```

Writes values with their content. Only arrays and plain objects are opened: a `Map` or an instance of a class is converted with `String()`.

### trace()

```ts
trace(...values: any[]): void
```

Writes values, then the stack.

### assert()

```ts
assert(condition: any, ...values: any[]): void
```

Writes values when the condition isn't true.

### count()

```ts
count(label?: string): void
```

Writes how many times it was called with this label.

### countReset()

```ts
countReset(label?: string): void
```

Starts the count of a label again.

### time()

```ts
time(label?: string): void
```

Starts a timer.

### timeLog()

```ts
timeLog(label?: string, ...values: any[]): void
```

Writes the time since `time()`.

### timeEnd()

```ts
timeEnd(label?: string): void
```

Writes the time since `time()`, and ends the timer.

### group()

```ts
group(...values: any[]): void
```

Writes a title. What follows isn't indented.

### groupCollapsed()

```ts
groupCollapsed(...values: any[]): void
```

The same as `group()`.

### groupEnd()

```ts
groupEnd(): void
```

Does nothing: groups aren't indented.

### show()

```ts
show(): void
```

Opens the console window of nidium.

### hide()

```ts
hide(): void
```

Hides the console window.

### clear()

```ts
clear(): void
```

Clears the console window.

### parse()

```ts
parse(value: any): string
```

The text `dump()` writes.
