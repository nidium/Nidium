---
title: DB
description: "A key/value store on disk, backed by LevelDB"
group: Files and data
---

# DB

A key/value store on disk, backed by LevelDB.

```js
import DB from "DB";
var db = new DB("private://settings");
db.set("foo", "bar");
console.log(db.get("foo"));
```

## Constructor

### new DB()

```ts
new DB(location: string)
```

Opens a database. It's a directory, created if it doesn't exist.

Use a location in `private://`, where an application stores its data (`~/Library/Application Support/<its identifier>/` for an application made with `nidium build`). A relative path points to the application's directory, among its own files. In a built application, that's inside the bundle, which must not be modified.

> You can't open the same database twice at the same time.

```js
import DB from "DB";
var db = new DB("private://mydb_open");
db.set("foo", "bar");
console.log(db.get("foo"));
```

## Methods

### close()

```ts
close(): void
```

Closes the database.

> A database is also closed when its `DB` instance is garbage collected.

```js
import DB from "DB";
var db = new DB("private://mydb_close");
db.set("foo", "bar");
db.close();

try {
    db.get("foo");
} catch (e) {
    // Using a closed database throws
    console.log(e);
}

// Once closed, the same database can be opened again
var otherInstance = new DB("private://mydb_close");
```

### delete()

```ts
delete(key: string): void
```

Deletes a key from the database.

- `key`: The key to delete

```js
import DB from "DB";
var db = new DB("private://mydb_delete");

db.set("foo", "bar");
console.log(db.get("foo"));

db.delete("foo");
console.log(db.get("foo"));
```

### drop()

```ts
drop(): void
```

Closes the database and deletes it from disk.

```js
import DB from "DB";
var db = new DB("private://mydb_drop");
db.drop();

try {
    db.get("foo");
} catch (e) {
    // Using a dropped database throws
    console.log(e);
}
```

### get()

```ts
get(key: string): any
```

Returns a copy of the value of a key, or `undefined` if the key doesn't exist.

- `key`: The key to read

```js
import DB from "DB";
var db = new DB("private://mydb_get");
db.set("foo", "bar");
console.log(db.get("foo"));
```

### keys()

```ts
keys(): string[]
```

Returns the names of all the keys, sorted.

```js
import DB from "DB";
var db = new DB("private://mydb_keys");
db.set("b", 1);
db.set("a", 2);
console.log(db.keys().join()); // Prints "a,b"
```

### set()

```ts
set(key: string, value: any): void
```

Stores a copy of a value, which can be anything `structuredClone()` accepts.

- `key`: The key to set
- `value`: The value to store

```js
import DB from "DB";
var db = new DB("private://mydb_set");
db.set("foo", "bar");

// Objects can be stored too
db.set("foo", {"foo": "bar"});
console.log(JSON.stringify(db.get("foo")));

db.set("foo", function() { console.log("hello world") });
var fn = db.get("foo");
fn(); // Prints "hello world"
```
