---
title: Debug
description: "Writes values as bytes, and reads them back."
group: Essentials
---

# Debug

## Methods

### serialize()

```ts
serialize(value: any): ArrayBuffer
```

Converts a value to bytes: an object, an array, a `Date`, a `Map`, a typed array... A function on its own is stored as its source. A native object, like a `Canvas`, is read back as an empty object.

### unserialize()

```ts
unserialize(buffer: ArrayBuffer, offset?: number): any
```

Returns the value that was passed to `serialize()`.

- `offset`: The start of the value in the buffer. Default: `0`
