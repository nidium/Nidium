---
title: ctypes
description: "Calls the functions of shared libraries: opens them, declares their functions, makes the values they take"
group: Native code
---

# ctypes

Calls the functions of shared libraries: opens them, declares their functions, makes the values they take.

```js
const lib = ctypes.open(`${process.cwd()}libhello.dylib`);
const add = lib.declare("add", ctypes.default_abi, ctypes.int, ctypes.int, ctypes.int);

add(2, 3);      // 5
```

[Write native code](../guide/native/write-native-code.md) explains how to use it. It's a global of the main context and of the audio thread, not of a [`Thread`](thread.md).

In the signatures, `CType` is a type, `CData` a value of a type, and `CFunction` a native function, which is called as any other.

## Libraries

### open()

```ts
open(path: string): Library
```

Opens a shared library. Throws when it can't, with what the system says.

- `path`: A whole path, or the name of a library of the system. A relative path starts from the directory nidium was started from, not from the one of the application

### libraryName()

```ts
libraryName(name: string): string
```

The name of the file of a library on this system: `"hello"` gives `"libhello.dylib"` on macOS, `"libhello.so"` on Linux.

### declare()

```ts
declare(name: string, abi: ABI, returnType: CType, ...argTypes: (CType | "...")[]): CFunction
declare(name: string, type: CType): CData
```

A function of a library, or one of its variables. It's a method of what `open()` gives. Throws when the library has nothing of that name.

- `abi`: `ctypes.default_abi`
- `returnType`: What it returns, `ctypes.void_t` for nothing
- `argTypes`: Its arguments. `"..."` at the end is for a variable number of them, as `printf()`: each one is then given as a `CData`

```js
const version = lib.declare("version", ctypes.int);     // int version;
version.value;
```

### close()

```ts
close(): void
```

Closes a library. The functions that came from it must not be called anymore: it crashes. There is no need to close one that is used until the end.

### errno

```ts
readonly errno: number
```

The `errno` of C after the last call.

### default_abi

```ts
readonly default_abi: ABI
```

How a function is called: the way of C. `stdcall_abi`, `thiscall_abi` and `winapi_abi` are for Windows.

## Types

### Numbers

```ts
readonly int: CType
```

Each type of C is a property of `ctypes`:

| Types | Values |
|---|---|
| `bool` | a boolean |
| `int8_t`, `int16_t`, `int32_t`, `uint8_t`, `uint16_t`, `uint32_t` | a number |
| `short`, `unsigned_short`, `int`, `unsigned_int`, `unsigned` | a number |
| `float`, `double`, `float32_t`, `float64_t` | a number |
| `char`, `signed_char`, `unsigned_char` | a number. Their pointers and their arrays are texts |
| `char16_t`, `jschar` | a character of 16 bits, as the ones of JavaScript |
| `int64_t`, `long`, `long_long`, `ssize_t`, `off_t`, `intptr_t` | an [`Int64`](#int64) |
| `uint64_t`, `unsigned_long`, `unsigned_long_long`, `size_t`, `uintptr_t` | a `UInt64` |
| `void_t` | nothing: the result of a function |
| `voidptr_t` | any pointer, a typed array, an `ArrayBuffer`, `null` |

A type is also a function: `ctypes.int(5)` makes a value.

### StructType()

```ts
new StructType(name: string, fields?: { [name: string]: CType }[]): CType
```

A structure. Each field is an object with one property, its name, whose value is its type. Without `fields` the structure is opaque: only its pointer can be used.

```js
const Point = new ctypes.StructType("Point", [{ x: ctypes.double }, { y: ctypes.double }]);
const point = new Point(1, 2);
```

### define()

```ts
define(fields: { [name: string]: CType }[]): void
```

Gives its fields to an opaque structure, once. For a structure that has a pointer to itself.

```js
const Node = new ctypes.StructType("Node");
Node.define([{ value: ctypes.int }, { next: Node.ptr }]);
```

### FunctionType()

```ts
FunctionType(abi: ABI, returnType: CType, argTypes: CType[]): CType
```

The type of a function. Its `ptr` makes the [callbacks](../guide/native/callbacks-and-threads.md#giving-a-function-to-c):

```js
const Compare = ctypes.FunctionType(ctypes.default_abi, ctypes.int, [ctypes.int.ptr, ctypes.int.ptr]).ptr;
const compare = Compare((a, b) => a.contents - b.contents);
```

`Compare(fn, thisObject, errorValue)` also takes the `this` of the function, and what it returns to C when it throws.

### PointerType()

```ts
PointerType(target: CType): CType
```

The type of a pointer. `type.ptr` is shorter.

### ArrayType()

```ts
ArrayType(element: CType, length?: number): CType
```

The type of an array. `type.array(length)` is shorter.

### ptr

```ts
readonly ptr: CType
```

The pointer to a type: `ctypes.char.ptr` is `char *`.

### array()

```ts
array(length?: number): CType
```

The array of a type. Without a length, it's the one of what it's made from.

```js
const buffer = ctypes.uint8_t.array(16)();              // 16 zeros
const values = ctypes.int.array()([1, 2, 3]);           // int values[3] = { 1, 2, 3 }
const text = ctypes.char.array()("héllo");              // char text[] = "héllo"
```

### size

```ts
readonly size: number | undefined
readonly name: string
```

Its size in bytes, and its name in C. The size of an opaque structure is undefined.

### fields

```ts
readonly fields: { [name: string]: CType }[]
readonly targetType: CType
readonly elementType: CType
readonly length: number
readonly returnType: CType
readonly argTypes: CType[]
readonly abi: ABI
readonly isVariadic: boolean
```

What a type is made of: the fields of a structure, the target of a pointer, the element and the length of an array, the result and the arguments of a function.

## Values

### value

```ts
value: any
```

The value, for JavaScript. Setting it converts the new one.

```js
const count = new ctypes.int();
read_count(count.address());
count.value;
```

### address()

```ts
address(): CData
```

A pointer to it. Keep the value as long as something uses the pointer.

### contents

```ts
contents: any
```

What a pointer points to. Throws for a null one.

### isNull()

```ts
isNull(): boolean
```

True for a null pointer.

### increment()

```ts
increment(): CData
decrement(): CData
```

A pointer to the next element, or to the one before.

### readString()

```ts
readString(): string
readStringReplaceMalformed(): string
```

The text of a `char *` or of an array of `char`, up to its first zero, read as UTF-8. The second one puts a `�` where it isn't valid, instead of throwing.

### readTypedArray()

```ts
readTypedArray(): TypedArray
```

A copy of an array of numbers, as a typed array. For a pointer, say how many elements there are first:

```js
const view = ctypes.cast(pointer, ctypes.float.array(count).ptr).contents;
const samples = view.readTypedArray();      // a Float32Array
```

### addressOfElement()

```ts
addressOfElement(index: number): CData
addressOfField(name: string): CData
```

A pointer to an element of an array, or to a field of a structure.

### cast()

```ts
cast(value: CData, type: CType): CData
```

The same memory, as another type. Nothing is converted, and nothing is checked but the size.

### CDataFinalizer()

```ts
CDataFinalizer(value: CData, release: CFunction): Finalizer
```

Calls a function of the library when JavaScript doesn't use a value anymore: see [Who frees the memory](../guide/native/types-and-memory.md#who-frees-the-memory). It can be given to a function in the place of the value.

### dispose()

```ts
dispose(): any
forget(): CData
```

For a finalizer: calls its function now, or gives the value back and never calls it.

## 64 bits

### Int64()

```ts
Int64(value: number | string): Int64
UInt64(value: number | string): UInt64
```

An integer of 64 bits. Give a string for what a number can't hold: `"9007199254740993"`, `"0xffffffffffffffff"`. `Number(value)` and `BigInt(value.toString())` convert it back.

### compare()

```ts
compare(a: Int64, b: Int64): number
```

`ctypes.Int64.compare()`: -1, 0 or 1. `==` compares the objects, not their values.

### lo()

```ts
lo(value: Int64): number
hi(value: Int64): number
join(hi: number, lo: number): Int64
```

Its two halves of 32 bits, and how to make one from them. They are functions of `ctypes.Int64` and `ctypes.UInt64`.
