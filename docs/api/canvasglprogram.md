---
title: CanvasGLProgram
description: "The program of a shader applied to a canvas, returned by CanvasRenderingContext2D.attachFragmentShader()"
group: Canvas
---

# CanvasGLProgram

The program of a shader applied to a canvas, returned by `CanvasRenderingContext2D.attachFragmentShader()`.

## Methods

### getActiveUniforms()

```ts
getActiveUniforms(): {
  /** variable */
  name: string
  /** its location, for `uniform1f()` */
  location: number
  /** its type, as WebGL numbers them */
  type: number
}[]
```

Returns the uniforms the program uses.

- Returns: an array of objects

See also: [`Canvas`](canvas.md)

### getUniformLocation()

```ts
getUniformLocation(name: string): number
```

Returns the location of a uniform in the program.

- `name`: Name of the uniform
- Returns: the location, or -1 if the program has no such uniform

See also: [`Canvas`](canvas.md)

### uniform1f()

```ts
uniform1f(location: number, value: number): void
```

Sets a uniform of one float.

### uniform1fv()

```ts
uniform1fv(location: number, values: number[]): void
```

Sets a uniform of one float, or an array of them.

- `location`: The location returned by `getUniformLocation()`
- `values`: An array or a typed array

### uniform1i()

```ts
uniform1i(location: number, value: number): void
```

Sets a uniform of one integer (an `int`, a `bool`, a `sampler2D`).

### uniform1iv()

```ts
uniform1iv(location: number, values: number[]): void
```

Sets a uniform of one integer, or an array of them.

- `location`: The location returned by `getUniformLocation()`
- `values`: An array or a typed array

### uniform2fv()

```ts
uniform2fv(location: number, values: number[]): void
```

Sets a uniform of 2 floats, or an array of them.

- `location`: The location returned by `getUniformLocation()`
- `values`: An array or a typed array

### uniform2iv()

```ts
uniform2iv(location: number, values: number[]): void
```

Sets a uniform of 2 integers, or an array of them.

- `location`: The location returned by `getUniformLocation()`
- `values`: An array or a typed array

### uniform3fv()

```ts
uniform3fv(location: number, values: number[]): void
```

Sets a uniform of 3 floats, or an array of them.

- `location`: The location returned by `getUniformLocation()`
- `values`: An array or a typed array

### uniform3iv()

```ts
uniform3iv(location: number, values: number[]): void
```

Sets a uniform of 3 integers, or an array of them.

- `location`: The location returned by `getUniformLocation()`
- `values`: An array or a typed array

### uniform4fv()

```ts
uniform4fv(location: number, values: number[]): void
```

Sets a uniform of 4 floats, or an array of them.

- `location`: The location returned by `getUniformLocation()`
- `values`: An array or a typed array

### uniform4iv()

```ts
uniform4iv(location: number, values: number[]): void
```

Sets a uniform of 4 integers, or an array of them.

- `location`: The location returned by `getUniformLocation()`
- `values`: An array or a typed array
