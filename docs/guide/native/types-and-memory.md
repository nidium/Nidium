---
title: Types and memory
---

# Types and memory

How values go between JavaScript and [native code](write-native-code.md): numbers, texts, arrays, structures,
pointers, and who frees what.

- [Numbers](#numbers)
- [Texts](#texts)
- [Arrays](#arrays)
- [Structures](#structures)
- [A result given through a pointer](#a-result-given-through-a-pointer)
- [Objects of the library](#objects-of-the-library)
- [Who frees the memory](#who-frees-the-memory)
- [Pitfalls](#pitfalls)

## Numbers

The types have the names of C:

| In C | In JavaScript | Values |
|---|---|---|
| `int`, `short`, `int32_t`, `uint8_t`... | `ctypes.int`, `ctypes.int32_t`... | a number |
| `unsigned int` | `ctypes.unsigned_int` | a number |
| `int64_t`, `long`, `size_t`... | `ctypes.int64_t`, `ctypes.long`, `ctypes.size_t`... | a number, exact up to 2^53 |
| `float`, `double` | `ctypes.float`, `ctypes.double` | a number |
| `bool` | `ctypes.bool` | `true` or `false` |
| `void` | `ctypes.void_t` | nothing: for a result only |
| `void *` | `ctypes.voidptr_t` | any pointer |

A number is converted as a cast of C does: `2.5` given for an `int` is 2, and a number too big for its type wraps.

```js
const strlen = libc.declare("strlen", ctypes.default_abi, ctypes.size_t, ctypes.char.ptr);

strlen("abc") + 1;                      // 4
```

## Texts

A `char *` argument takes a string. It's copied in UTF-8, with a zero after it, and freed after the call:

```js
const puts = libc.declare("puts", ctypes.default_abi, ctypes.int, ctypes.char.ptr);
puts("héllo");
```

A `char *` result is a pointer. Read it, after checking that there is one:

```js
const getenv = libc.declare("getenv", ctypes.default_abi, ctypes.char.ptr, ctypes.char.ptr);

const home = getenv("HOME");
if (!home.isNull()) console.log(home.readString());
```

When the function made the text for you, you also have to [free it](#who-frees-the-memory).

## Arrays

Give a typed array. The function uses its memory, without a copy:

```c
float sum(const float *values, int count);
```

```js
const sum = lib.declare("sum", ctypes.default_abi, ctypes.float, ctypes.float32_t.ptr, ctypes.int);

const values = new Float32Array([1, 2, 3.5]);
sum(values, values.length);             // 6.5
```

Any typed array, `ArrayBuffer` or `DataView` is taken for any pointer, whatever the type of the pointer says: **give
the array whose elements are the ones of C** (a `Float32Array` for `float *`, an `Int32Array` for `int *`). A view
starts where it starts in its buffer: `values.subarray(1)` is the address of the second element.

`ctypes` makes arrays too, filled with zeros: `new (ctypes.float.array(1024))()` is a `Float32Array` of 1024
elements, and `address()` is the pointer to its first one.

The memory of an array lasts as long as JavaScript refers to the array. **A library that keeps the pointer after the
call needs the array to be kept**, in a variable that lives as long as the library uses it.

## Structures

A structure is given through a pointer, as bytes laid out the way C does. When all its fields have the same type, a
typed array of that type is the structure:

```c
typedef struct {
    double x, y;
} Point;

void move(Point *point, double dx, double dy);
```

```js
const move = lib.declare("move", ctypes.default_abi, ctypes.void_t, ctypes.voidptr_t, ctypes.double, ctypes.double);

const point = new Float64Array([1, 2]);         // { x, y }
move(point, 10, 0);
point[0];                                       // 11
```

With fields of several types, a `DataView` writes and reads each one at its offset, with the padding of C (a field
starts at a multiple of its size):

```c
typedef struct {
    int32_t id;         // offset 0
                        // 4 bytes of padding
    double score;       // offset 8
} Entry;                // 16 bytes

void rate(Entry *entry);
```

```js
const entry = new DataView(new ArrayBuffer(16));
entry.setInt32(0, 7, true);                     // little-endian, as arm64 and x86_64
entry.setFloat64(8, 0.5, true);
rate(entry);
entry.getFloat64(8, true);
```

Check the size and the offsets against the ones of the compiler (`sizeof(Entry)`, `offsetof(Entry, score)`): a field
in the wrong place moves all the ones after it.

A function that takes or returns a structure by value, not through a pointer, needs a small C function of your own in
front of it, that takes a pointer.

## A result given through a pointer

Give an array of one element, then read it:

```c
int divide(int a, int b, int *rest);
```

```js
const divide = lib.declare("divide", ctypes.default_abi, ctypes.int,
                           ctypes.int, ctypes.int, ctypes.int.ptr);

const rest = new Int32Array(1);
divide(17, 5, rest);                // 3
rest[0];                            // 2
```

`errno` isn't readable from JavaScript: a function that says by its result that it failed, and has the reason in
`errno`, needs a small C function of your own that returns it.

## Objects of the library

Many libraries give a pointer to an object whose content is their business. A function that returns it gives a
pointer object, given back to the other functions as it is:

```js
const { voidptr_t, char, int, default_abi } = ctypes;

const fopen = libc.declare("fopen", default_abi, voidptr_t, char.ptr, char.ptr);
const fputs = libc.declare("fputs", default_abi, int, char.ptr, voidptr_t);
const fclose = libc.declare("fclose", default_abi, int, voidptr_t);

const file = fopen(`${process.cwd()}notes.txt`, "w");
if (file.isNull()) throw new Error("can't write notes.txt");

fputs("Buy milk\n", file);
fclose(file);
```

A library that gives its object through an argument (`int open(const char *path, Database **db)`) needs a small C
function of your own that returns it: a pointer can only come from a result.

## Who frees the memory

| Memory | Freed |
|---|---|
| a string given to a function | after the call |
| a typed array, an array of `ctypes` | by JavaScript, when nothing refers to it |
| what the library made | by the library: call its function |

For the last one, call the function that frees it when you're done. When the pointer belongs to an object of
JavaScript, a `FinalizationRegistry` can call it once that object is collected:

```c
char *greet(const char *name);      // made with malloc()
void release(char *text);
```

```js
const greet = lib.declare("greet", ctypes.default_abi, ctypes.char.ptr, ctypes.char.ptr);
const release = lib.declare("release", ctypes.default_abi, ctypes.void_t, ctypes.char.ptr);

const text = greet("Zoé");
text.readString();                  // "Hello Zoé"
release(text);

// Or freed after the object that has it
const registry = new FinalizationRegistry((pointer) => release(pointer));

class Greeting {
    constructor(name) {
        this.text = greet(name);
        registry.register(this, this.text);
    }
}
```

Free the memory with the library that made it. `free()` isn't the right function for what Rust or C++ allocated.

## Pitfalls

- The type of a pointer isn't checked against the array given: a `Float64Array` for a `float *` gives wrong values.
- Keep a reference to an array as long as C has its address.
- `readString()` of a null pointer throws, but reading one that was freed doesn't: it gives anything, or crashes.
- A function with a variable number of arguments (`printf`) can't be declared: give it a C function of your own with
  fixed arguments.
