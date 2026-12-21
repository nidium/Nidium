---
title: DB
description: "Key/Value store backed by LevelDB"
group: Files and data
---

# DB

Key/Value store backed by LevelDB.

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

Opens a database: a directory, made if it isn't there. Give it a location in `private://`, where an application keeps its data (in an application made with `nidium build`, `~/Library/Application Support/<its identifier>/`). A relative path is in the directory of the application, among its files: inside the bundle of a built application, which it must not change.

> You cannot open more than once the same DB.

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

Force the database to be closed

> The `DB` instance will automatically be closed when the DB instance is GCed.

```js
import DB from "DB";
var db = new DB("private://mydb_close");
db.set("foo", "bar");
db.close();

try {
    db.get("foo");
} catch (e) {
    // Operation on a closed DB throws exception
    console.log(e);
}

// It's okay to re-use the same DB once it has been closed
var otherInstance = new DB("private://mydb_close");
```

### delete()

```ts
delete(key: string): void
```

Deletes a key from the DB.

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

Drop the database (delete it).

```js
import DB from "DB";
var db = new DB("private://mydb_drop");
db.drop();

try {
    db.get("foo");
} catch (e) {
    // Operation on a dropped DB throws exception
    console.log(e);
}
```

### get()

```ts
get(key: string): any
```

A copy of the value of a key, or `undefined`.

- `key`: The key to get

```js
import DB from "DB";
var db = new DB("private://mydb_get");
db.set("foo", "bar");
console.log(db.get("foo"));
```

### set()

```ts
set(key: string, value: any): void
```

Stores a value: what `structuredClone()` can copy.

- `key`: The key to set
- `value`: The value to set

```js
import DB from "DB";
var db = new DB("private://mydb_set");
db.set("foo", "bar");

// You can store complex JS object too
db.set("foo", {"foo": "bar"});
console.log(JSON.stringify(db.get("foo")));

db.set("foo", function() { console.log("hello world") });
var fn = db.get("foo");
fn(); // Will print "hello world"
```
