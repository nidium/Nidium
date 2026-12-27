/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    localStorage and sessionStorage, for the libraries that keep something. What is kept on the disk is a DB
    (LevelDB), one entry for each key, read once when it's first used : then it's in memory, and only what
    changes is written.
*/

import DB from "DB";
import DOMException from "./DOMException.js";

const LOCATION = "private://localStorage";

/* The Area of each Storage : the methods are called on the Proxy */
const areas = new WeakMap();
let making = false;

class Area {
    #entries = null;
    #db = null;
    #persistent;
    /* For key(i), until a key comes or goes */
    #keys = null;

    constructor(persistent) {
        this.#persistent = persistent;
    }

    get entries() {
        if (this.#entries === null) {
            this.#entries = new Map();

            if (this.#persistent) {
                this.#open();
            }
        }

        return this.#entries;
    }

    #open() {
        try {
            this.#db = new DB(LOCATION);

            for (const key of this.#db.keys()) {
                this.#entries.set(key, String(this.#db.get(key)));
            }
        } catch (error) {
            /* A database is opened once : another instance of the application has it */
            console.warn(`localStorage: nothing will be kept, its database can't be opened (is the application already running?): ${error.message}`);
            this.#entries.clear();
            this.#db = null;
        }
    }

    #write(what) {
        if (this.#db !== null) {
            try {
                what(this.#db);
            } catch (error) {
                throw new DOMException(`localStorage: can't write: ${error.message}`, "QuotaExceededError");
            }
        }
    }

    keys() {
        const entries = this.entries;

        return this.#keys ??= [...entries.keys()];
    }

    set(key, value) {
        const entries = this.entries;

        if (entries.get(key) === value) {
            return;
        }

        this.#write((db) => db.set(key, value));

        if (!entries.has(key)) {
            this.#keys = null;
        }

        entries.set(key, value);
    }

    delete(key) {
        if (this.entries.has(key)) {
            this.#write((db) => db.delete(key));
            this.#entries.delete(key);
            this.#keys = null;
        }
    }

    clear() {
        for (const key of this.keys()) {
            this.delete(key);
        }
    }
}

function areaOf(storage) {
    const area = areas.get(storage);

    if (area === undefined) {
        throw new TypeError("Illegal invocation");
    }

    return area;
}

function needs(name, list, count) {
    if (list.length < count) {
        throw new TypeError(`Storage.${name}: ${count} argument${count > 1 ? "s" : ""} required, but only ${list.length} present`);
    }
}

export class Storage {
    constructor() {
        if (!making) {
            throw new TypeError("Illegal constructor");
        }
    }

    get length() { return areaOf(this).entries.size; }

    key(index) {
        needs("key", arguments, 1);

        return areaOf(this).keys()[index >>> 0] ?? null;
    }

    getItem(key) {
        needs("getItem", arguments, 1);

        return areaOf(this).entries.get(`${key}`) ?? null;
    }

    setItem(key, value) {
        needs("setItem", arguments, 2);
        areaOf(this).set(`${key}`, `${value}`);
    }

    removeItem(key) {
        needs("removeItem", arguments, 1);
        areaOf(this).delete(`${key}`);
    }

    clear() { areaOf(this).clear(); }

    get [Symbol.toStringTag]() { return "Storage"; }
}

for (const name of ["length", "key", "getItem", "setItem", "removeItem", "clear"]) {
    Object.defineProperty(Storage.prototype, name, { enumerable: true });
}

/* Its keys are properties, but the ones that have the name of a method : they are only read with getItem() */
function make(persistent) {
    const area = new Area(persistent);
    const shows = (target, name) => typeof name == "string" && !(name in target) && area.entries.has(name);

    making = true;
    const target = new Storage();
    making = false;

    const storage = new Proxy(target, {
        get(target, name, receiver) {
            return shows(target, name) ? area.entries.get(name) : Reflect.get(target, name, receiver);
        },
        set(target, name, value, receiver) {
            if (typeof name != "string" || receiver !== storage) {
                return Reflect.set(target, name, value, receiver);
            }

            area.set(name, `${value}`);
            return true;
        },
        has(target, name) {
            return shows(target, name) || name in target;
        },
        deleteProperty(target, name) {
            if (shows(target, name)) {
                area.delete(name);
                return true;
            }

            return Reflect.deleteProperty(target, name);
        },
        ownKeys(target) {
            return [...area.keys().filter((name) => !(name in target)), ...Reflect.ownKeys(target)];
        },
        getOwnPropertyDescriptor(target, name) {
            return shows(target, name)
                ? { value: area.entries.get(name), writable: true, enumerable: true, configurable: true }
                : Reflect.getOwnPropertyDescriptor(target, name);
        },
        defineProperty(target, name, descriptor) {
            if (typeof name != "string") {
                return Reflect.defineProperty(target, name, descriptor);
            }

            if (!("value" in descriptor)) {
                return false;
            }

            area.set(name, `${descriptor.value}`);
            return true;
        },
        preventExtensions() {
            return false;
        }
    });

    areas.set(storage, area);

    return storage;
}

export const localStorage = make(true);
export const sessionStorage = make(false);
