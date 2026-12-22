---
title: CanvasGradient
description: "A gradient, created by createLinearGradient() or createRadialGradient()"
group: Canvas
---

# CanvasGradient

A gradient, created by `createLinearGradient()` or `createRadialGradient()`.

## Methods

### addColorStop()

```ts
addColorStop(position: number, color: string): void
```

Adds a color to the gradient. A gradient needs at least two: with fewer, setting it as a style logs an error and changes nothing.

- `position`: From 0 (the start) to 1 (the end)
