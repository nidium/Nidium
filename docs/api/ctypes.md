---
title: ctypes
description: "Calls the functions of shared libraries: opens them, declares their functions"
group: Native code
---

# ctypes

Calls the functions of shared libraries: opens them, declares their functions.

```js
const lib = ctypes.open(`${process.cwd()}/libhello.dylib`);
const add = lib.declare("add", ctypes.default_abi, ctypes.int, ctypes.int, ctypes.int);

add(2, 3);      // 5
```

The library is a `.dylib` on macOS, a `.dll` on Windows and a `.so` on Linux.

[Write native code](../guide/native/write-native-code.md) explains how to use it. It's a global of the main context
and of the audio thread. It isn't available in a [`Thread`](thread.md), or on iOS (an application can't load a
library there: link a [native module](../guide/native/native-modules.md) into the application instead).

It's a part of js-ctypes, with the same names: functions whose arguments and result are numbers and pointers.
Structures, callbacks, functions with a variable number of arguments and the ABIs of 32-bit Windows (`stdcall_abi`, `winapi_abi`) aren't supported: use a
native module instead.

## Libraries

### open()

```ts
open(path: string): Library
```

Opens a shared library. If it can't, it throws an error with the system's message.

- `path`: A full path, or the name of a system library. A relative path starts from the directory nidium was started from, not from the application's directory

### declare()

```ts
declare(name: string, abi: ABI, returnType: CType, ...argTypes: CType[]): Function
```

Returns a function of the library, which you call like any other. It's a method of the library `open()` returns.
Throws when the library has no function with that name. A wrong declaration crashes the process.

- `abi`: `ctypes.default_abi`
- `returnType`: The type it returns, `ctypes.void_t` for nothing
- `argTypes`: The types of its arguments

### close()

```ts
close(): void
```

Closes a library. Its functions then throw when you call them. You don't need to close a library that you use until
the end: a function keeps its library open as long as it exists.

### default_abi

```ts
readonly default_abi: ABI
```

The calling convention of C.

## Types

### Numbers

```ts
readonly int: CType
```

Each C type is a property of `ctypes`:

| Types | Values |
|---|---|
| `bool` | a boolean |
| `char`, `signed_char`, `unsigned_char`, `short`, `unsigned_short`, `int`, `unsigned_int`, `long`, `unsigned_long`, `long_long`, `unsigned_long_long` | a number |
| `int8_t`, `int16_t`, `int32_t`, `int64_t`, `uint8_t`, `uint16_t`, `uint32_t`, `uint64_t`, `size_t`, `ssize_t`, `intptr_t`, `uintptr_t` | a number. Those of 64 bits are exact up to 2^53 |
| `float`, `double`, `float32_t`, `float64_t` | a number |
| `void_t` | nothing: the result of a function |
| `voidptr_t` | any pointer |

A number that doesn't fit its type wraps, like a C cast. `CType` and `CData` are the classes of the types and of
the pointers.

### ptr

```ts
readonly ptr: CType
```

The pointer to a type: `ctypes.char.ptr` is `char *`. For a pointer, you can pass a pointer returned by a function,
`null`, a typed array, an `ArrayBuffer` or a `DataView` (the address of its bytes: the function reads and writes
them in place), and a string for a pointer to `char` (its UTF-8 text with a zero after it, which only lasts for the
call).

### array()

```ts
array(length: number): CType
```

Returns the array type for a type: `new (ctypes.int32_t.array(16))()` is an `Int32Array` of 16 elements, which also
has an `address()` method that returns the pointer to its first element. There are arrays of `bool`, of the
integers of up to 32 bits, of `float` and of `double`. For 64-bit integers, use a `BigInt64Array`; an array of
pointers can't be made.

### size

```ts
readonly size: number
readonly name: string
```

The size of the type in bytes (undefined for `void_t`), and its name in `ctypes`: `"int"`, `"char.ptr"`. `toString()` returns `type <name>`.

## Pointers

A pointer returned by a function is an object. You can pass it to other functions as it is.

### isNull()

```ts
isNull(): boolean
```

True for a null pointer.

### readString()

```ts
readString(): string
```

Returns the text it points to, up to its first zero, read as UTF-8.
