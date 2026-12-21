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

The bytes of a value: an object, an array, a `Date`, a `Map`, a typed array... A function alone is kept as its source. A native object (a `Canvas`) is read back as an empty object.

### unserialize()

```ts
unserialize(buffer: ArrayBuffer, offset?: number): any
```

The value `serialize()` was given.

- `offset`: Where it starts in the buffer. Default: `0`
