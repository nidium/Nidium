---
title: CanvasGLProgram
description: "The program of a shader put on a canvas, given by CanvasRenderingContext2D.attachFragmentShader()"
group: Canvas
products: [frontend]
---

# CanvasGLProgram

The program of a shader put on a canvas, given by `CanvasRenderingContext2D.attachFragmentShader()`.

## Static methods

### getActiveUniforms()

```ts
getActiveUniforms(): {
  /** variable */
  name: string
  /** where it is, for `uniform1f()` */
  location: number
  /** its type, as WebGL numbers them */
  type: number
}[]
```

The uniforms the program uses.

- Returns: array of objects

See also: [`Canvas`](canvas.md), [`getUniformLocation()`](#getuniformlocation)

### getUniformLocation()

```ts
getUniformLocation(name: string): number
```

Where a uniform is in the program.

- `name`: Name of the uniform
- Returns: the location, -1 when the program has no such uniform

See also: [`Canvas`](canvas.md), [`getActiveUniforms()`](#getactiveuniforms)

### uniform1f()

```ts
uniform1f(location: number, value: number): void
```

Sets a uniform of one float.

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1i()`](#uniform1i), [`uniform4fv()`](#uniform4fv)

### uniform1fv()

```ts
uniform1fv(location: number, values: number[]): void
```

Sets a uniform of 1 float, or an array of them.

- `location`: What `getUniformLocation()` returned
- `values`: An array or a typed array

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1i()`](#uniform1i), [`uniform1f()`](#uniform1f), [`uniform4fv()`](#uniform4fv)

### uniform1i()

```ts
uniform1i(location: number, value: number): void
```

Sets a uniform of one integer (an `int`, a `bool`, a `sampler2D`).

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1f()`](#uniform1f), [`uniform4fv()`](#uniform4fv)

### uniform1iv()

```ts
uniform1iv(location: number, values: number[]): void
```

Sets a uniform of 1 integer, or an array of them.

- `location`: What `getUniformLocation()` returned
- `values`: An array or a typed array

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1i()`](#uniform1i), [`uniform1f()`](#uniform1f), [`uniform4fv()`](#uniform4fv)

### uniform2fv()

```ts
uniform2fv(location: number, values: number[]): void
```

Sets a uniform of 2 floats, or an array of them.

- `location`: What `getUniformLocation()` returned
- `values`: An array or a typed array

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1i()`](#uniform1i), [`uniform1f()`](#uniform1f), [`uniform4fv()`](#uniform4fv)

### uniform2iv()

```ts
uniform2iv(location: number, values: number[]): void
```

Sets a uniform of 2 integers, or an array of them.

- `location`: What `getUniformLocation()` returned
- `values`: An array or a typed array

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1i()`](#uniform1i), [`uniform1f()`](#uniform1f), [`uniform4fv()`](#uniform4fv)

### uniform3fv()

```ts
uniform3fv(location: number, values: number[]): void
```

Sets a uniform of 3 floats, or an array of them.

- `location`: What `getUniformLocation()` returned
- `values`: An array or a typed array

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1i()`](#uniform1i), [`uniform1f()`](#uniform1f), [`uniform4fv()`](#uniform4fv)

### uniform3iv()

```ts
uniform3iv(location: number, values: number[]): void
```

Sets a uniform of 3 integers, or an array of them.

- `location`: What `getUniformLocation()` returned
- `values`: An array or a typed array

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1i()`](#uniform1i), [`uniform1f()`](#uniform1f), [`uniform4fv()`](#uniform4fv)

### uniform4fv()

```ts
uniform4fv(location: number, values: number[]): void
```

Sets a uniform of 4 floats, or an array of them.

- `location`: What `getUniformLocation()` returned
- `values`: An array or a typed array

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1i()`](#uniform1i), [`uniform1f()`](#uniform1f)

### uniform4iv()

```ts
uniform4iv(location: number, values: number[]): void
```

Sets a uniform of 4 integers, or an array of them.

- `location`: What `getUniformLocation()` returned
- `values`: An array or a typed array

See also: [`getUniformLocation()`](#getuniformlocation), [`getActiveUniforms()`](#getactiveuniforms), [`uniform1i()`](#uniform1i), [`uniform1f()`](#uniform1f), [`uniform4fv()`](#uniform4fv)
