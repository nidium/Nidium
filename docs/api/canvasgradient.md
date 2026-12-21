---
title: CanvasGradient
description: "A gradient, made by createLinearGradient() and createRadialGradient()"
group: Canvas
---

# CanvasGradient

A gradient, made by `createLinearGradient()` and `createRadialGradient()`.

## Methods

### addColorStop()

```ts
addColorStop(position: number, color: string): void
```

Adds a color to the gradient. It needs at least two: with fewer, setting it as a style logs an error and changes nothing.

- `position`: From 0 (the start) to 1 (the end)
