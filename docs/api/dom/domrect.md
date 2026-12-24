---
title: DOMRect
description: "A rectangle, as element.getBoundingClientRect() returns it."
---

# DOMRect

A rectangle, as [`element.getBoundingClientRect()`](element.md#getboundingclientrect) returns it. It's a copy: it doesn't change when the element moves.

### new DOMRect()

```ts
new DOMRect(x?: number, y?: number, width?: number, height?: number)
```

Creates a rectangle. Everything is 0 by default.

### x

```ts
x: number
y: number
width: number
height: number
```

The corner of the rectangle and its size, in points.

### left

```ts
readonly left: number
readonly top: number
readonly right: number
readonly bottom: number
```

The four edges, computed from the corner and the size.

### toJSON()

```ts
toJSON(): object
```

Returns an object with all of these numbers.

### DOMRect.fromRect()

```ts
DOMRect.fromRect(other?: { x?: number, y?: number, width?: number, height?: number }): DOMRect
```

Creates a rectangle from an object that has the same fields.
