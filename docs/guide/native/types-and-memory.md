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
- [An example: SQLite](#an-example-sqlite)
- [Who frees the memory](#who-frees-the-memory)
- [Pitfalls](#pitfalls)

## Numbers

The types have the names of C:

| In C | In JavaScript | Values |
|---|---|---|
| `int`, `short`, `int32_t`, `uint8_t`... | `ctypes.int`, `ctypes.int32_t`... | a number |
| `unsigned int` | `ctypes.unsigned_int` | a number |
| `float`, `double` | `ctypes.float`, `ctypes.double` | a number |
| `bool` | `ctypes.bool` | `true` or `false` |
| `int64_t`, `long`, `size_t`... | `ctypes.int64_t`, `ctypes.long`, `ctypes.size_t`... | an object: see below |
| `void` | `ctypes.void_t` | nothing: for a result only |
| `void *` | `ctypes.voidptr_t` | any pointer |

A number that doesn't fit is refused, not cut: `2.5` or `2 ** 40` for an `int` throws.

**The types of 64 bits give an object**, as a number of JavaScript can't hold all their values. Convert it before
anything else, or `+` joins texts:

```js
const strlen = libc.declare("strlen", ctypes.default_abi, ctypes.size_t, ctypes.char.ptr);

strlen("abc") + 1;                      // "31"
Number(strlen("abc")) + 1;              // 4
BigInt(strlen("abc").toString());       // 3n, for the ones over 2 ** 53
```

An argument of 64 bits takes a number, or `ctypes.Int64("9007199254740993")` for a big one. A `BigInt` is refused.

## Texts

A `char *` argument takes a string. It's copied in UTF-8, and freed after the call:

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

**Declare the pointer with the exact type**: `float32_t.ptr` for a `Float32Array`, `int32_t.ptr` for an `Int32Array`,
`uint8_t.ptr` for a `Uint8Array`. The types `float` and `int` are the same in C, but are refused here. `voidptr_t`
takes any typed array.

The function must not keep the pointer: the memory is the one of JavaScript, which can move it or free it after the
call. For an array that stays, make it with `ctypes`, and keep a reference to it:

```js
const buffer = ctypes.float.array(1024)();      // float buffer[1024], filled with zeros
buffer[0] = 1.5;
keep(buffer);                                   // the library uses its memory
buffer.readTypedArray();                        // a Float32Array, which is a copy
```

## Structures

Declare the fields in the order of C, with their types:

```c
typedef struct {
    double x, y;
} Point;

typedef struct {
    Point origin;
    int32_t id;
    char name[8];
} Shape;

double distance(Point a, Point b);
void move(Point *point, double dx, double dy);
```

```js
const Point = new ctypes.StructType("Point", [
    { x: ctypes.double },
    { y: ctypes.double }
]);
const Shape = new ctypes.StructType("Shape", [
    { origin: Point },
    { id: ctypes.int32_t },
    { name: ctypes.char.array(8) }
]);
```

A function that takes a structure takes an object with the same fields. One that takes a pointer to it needs its
address:

```js
const distance = lib.declare("distance", ctypes.default_abi, ctypes.double, Point, Point);
const move = lib.declare("move", ctypes.default_abi, ctypes.void_t, Point.ptr, ctypes.double, ctypes.double);

distance({ x: 0, y: 0 }, { x: 3, y: 4 });       // 5

const point = new Point(1, 2);
move(point.address(), 10, 0);
point.x;                                        // 11
```

`Shape.size` is its size in bytes, to compare with `sizeof(Shape)`. A field that is missing, or in the wrong place,
moves all the ones after it.

## A result given through a pointer

Make a value, give its address, then read it:

```c
int divide(int a, int b, int *rest);
```

```js
const divide = lib.declare("divide", ctypes.default_abi, ctypes.int,
                           ctypes.int, ctypes.int, ctypes.int.ptr);

const rest = new ctypes.int();
divide(17, 5, rest.address());      // 3
rest.value;                         // 2
```

A function that says by its result that it failed often has the reason in `errno`: read `ctypes.errno` right after the
call.

## Objects of the library

Many libraries give a pointer to an object whose content is their business. Give its type a name, and no field:

```js
const Database = new ctypes.StructType("sqlite3");

const db = new Database.ptr();      // sqlite3 *db = NULL
db.address();                       // &db
```

`ctypes.voidptr_t` would work everywhere, but with a name a pointer can't be given in the place of another.

## An example: SQLite

SQLite is in macOS, and in every Linux with the `libsqlite3-0` package. With what is above, this is enough to use it:

```js
const sqlite = ctypes.open("libsqlite3.dylib");         // "libsqlite3.so.0" on Linux
const Database = new ctypes.StructType("sqlite3");
const Statement = new ctypes.StructType("sqlite3_stmt");
const { int, char, voidptr_t, default_abi } = ctypes;

const c = {
    open: sqlite.declare("sqlite3_open", default_abi, int, char.ptr, Database.ptr.ptr),
    close: sqlite.declare("sqlite3_close", default_abi, int, Database.ptr),
    error: sqlite.declare("sqlite3_errmsg", default_abi, char.ptr, Database.ptr),
    prepare: sqlite.declare("sqlite3_prepare_v2", default_abi, int,
                            Database.ptr, char.ptr, int, Statement.ptr.ptr, voidptr_t),
    bind: sqlite.declare("sqlite3_bind_text", default_abi, int, Statement.ptr, int, char.ptr, int, voidptr_t),
    step: sqlite.declare("sqlite3_step", default_abi, int, Statement.ptr),
    columns: sqlite.declare("sqlite3_column_count", default_abi, int, Statement.ptr),
    text: sqlite.declare("sqlite3_column_text", default_abi, char.ptr, Statement.ptr, int),
    finalize: sqlite.declare("sqlite3_finalize", default_abi, int, Statement.ptr)
};
const ROW = 100, COPY = voidptr_t(ctypes.Int64(-1));    // SQLITE_ROW, SQLITE_TRANSIENT

export class SQLite {
    constructor(path) {
        this.db = new Database.ptr();
        this.check(c.open(path, this.db.address()));
    }

    check(code) {
        if (code != 0) throw new Error(c.error(this.db).readString());
    }

    query(sql, ...values) {
        const statement = new Statement.ptr(), rows = [];

        this.check(c.prepare(this.db, sql, -1, statement.address(), null));
        values.forEach((value, i) => c.bind(statement, i + 1, String(value), -1, COPY));
        while (c.step(statement) == ROW) {
            rows.push(Array.from({ length: c.columns(statement) }, (_, i) => {
                const text = c.text(statement, i);
                return text.isNull() ? null : text.readString();
            }));
        }
        this.check(c.finalize(statement));

        return rows;
    }

    close() {
        c.close(this.db);
    }
}
```

```js
const db = new SQLite("notes.db");

db.query("CREATE TABLE IF NOT EXISTS notes (title TEXT)");
db.query("INSERT INTO notes VALUES (?)", "Buy milk");
db.query("SELECT rowid, title FROM notes");             // [["1", "Buy milk"]]
db.close();
```

To store objects by key, [`DB`](../../api/db.md) is in nidium and needs none of this.

## Who frees the memory

| Memory | Freed |
|---|---|
| a string given to a function | after the call |
| a typed array | by JavaScript, when nothing refers to it |
| what `ctypes` made (`new Point()`, `ctypes.int.array(4)()`) | by JavaScript, when nothing refers to it. A pointer to it doesn't count |
| what the library made | by the library: call its function |

For the last one, give the pointer to `CDataFinalizer()` with the function that frees it. It's called when JavaScript
doesn't use the pointer anymore, or at once with `dispose()`:

```c
char *greet(const char *name);      // made with malloc()
void release(char *text);
```

```js
const greet = lib.declare("greet", ctypes.default_abi, ctypes.char.ptr, ctypes.char.ptr);
const release = lib.declare("release", ctypes.default_abi, ctypes.void_t, ctypes.char.ptr);

const text = ctypes.CDataFinalizer(greet("Zoé"), release);
text.readString();                  // "Hello Zoé"
text.dispose();                     // release(text)
```

Free the memory with the library that made it. `free()` isn't the right function for what Rust or C++ allocated.

## Pitfalls

- `size_t`, `long` and `int64_t` give objects: `Number()` first.
- A `Float32Array` needs a `float32_t.ptr`, not a `float.ptr`.
- Keep a reference to a value as long as C has its address. `fn(new Point(1, 2).address())` is fine for the time of
  the call, not for a function that remembers the pointer.
- Reading a null pointer throws, but reading one that was freed doesn't: it gives anything, or crashes.
- The functions with a variable number of arguments (`printf`) are declared with `"..."` at the end, and need a typed
  value for each of them: `ctypes.int(5)`.
