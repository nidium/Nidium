---
title: Debug
description: "Writes values as bytes, and reads them back."
group: Essentials
products: [frontend, server]
---

# Debug

## Methods

### serialize()

```ts
serialize(value: any): ArrayBuffer
```

The bytes of a value: what `structuredClone()` can copy (objects, arrays, `Date`, `Map`, typed arrays...).

### unserialize()

```ts
unserialize(buffer: ArrayBuffer, offset?: number): any
```

The value `serialize()` was given.

- `offset`: Where it starts in the buffer. Default: `0`
