/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebscript_h__
#define binding_jswebscript_h__

/*
    The classes of JSWeb.cpp : the body of a function that returns the
    function to call with the natives, the global object as |this|.
    Kept here, and not in src/Embed, because the server has them too.
*/
static const char g_WebScript[] = R"NIDIUMJS(
return function(native) {
"use strict";

const global = this;
const { parseURL, setURL, encode, encodeInto, decode } = native;

const HREF = 0, ORIGIN = 1, PROTOCOL = 2, USERNAME = 3, PASSWORD = 4, HOST = 5, HOSTNAME = 6, PORT = 7,
      PATHNAME = 8, SEARCH = 9, HASH = 10;

const s_Parts = Symbol("parts"), s_Params = Symbol("searchParams"), s_List = Symbol("list"), s_URL = Symbol("url"),
      s_State = Symbol("state"), s_Fatal = Symbol("fatal"), s_IgnoreBOM = Symbol("ignoreBOM"),
      s_Pending = Symbol("pending"), s_BOMSeen = Symbol("BOMSeen");

// As the interfaces of the web : enumerable members, a class name for Object.prototype.toString
function expose(cls, name) {
    const proto = cls.prototype;

    for (const key of Object.getOwnPropertyNames(proto)) {
        if (key != "constructor") {
            Object.defineProperty(proto, key, { enumerable: true });
        }
    }

    for (const key of Object.getOwnPropertyNames(cls)) {
        if (key != "prototype" && key != "name" && key != "length") {
            Object.defineProperty(cls, key, { enumerable: true });
        }
    }

    Object.defineProperty(proto, Symbol.toStringTag, { value: name, configurable: true });
    Object.defineProperty(global, name, { value: cls, writable: true, configurable: true });
}

function need(count, min, what) {
    if (count < min) {
        throw new TypeError(`${what} : ${min} argument${min > 1 ? "s" : ""} required, but only ${count} given`);
    }
}

function check(obj, slot, what) {
    if (obj === null || typeof obj != "object" || !(slot in obj)) {
        throw new TypeError(`${what} called on an object that isn't one`);
    }
}

// A string without lone surrogates
function usv(value) {
    return `${value}`.toWellFormed();
}

// {{{ application/x-www-form-urlencoded
function hexValue(byte) {
    if (byte >= 0x30 && byte <= 0x39) return byte - 0x30;
    if (byte >= 0x41 && byte <= 0x46) return byte - 0x41 + 10;
    if (byte >= 0x61 && byte <= 0x66) return byte - 0x61 + 10;
    return -1;
}

function formDecode(str) {
    if (str.indexOf("%") == -1) {
        return str.indexOf("+") == -1 ? str : str.replaceAll("+", " ");
    }

    const input = encode(str.replaceAll("+", " "));
    const out = new Uint8Array(input.length);
    let length = 0;

    for (let i = 0; i < input.length; i++) {
        const byte = input[i];

        if (byte == 0x25 && i + 2 < input.length) {
            const high = hexValue(input[i + 1]), low = hexValue(input[i + 2]);

            if (high != -1 && low != -1) {
                out[length++] = high * 16 + low;
                i += 2;
                continue;
            }
        }

        out[length++] = byte;
    }

    return decode(out.subarray(0, length), false, true)[0];
}

function formEncode(str) {
    return encodeURIComponent(str)
        .replace(/[!'()~]/g, (c) => "%" + c.charCodeAt(0).toString(16).toUpperCase())
        .replaceAll("%20", "+");
}

function parseQuery(query) {
    const list = [];

    if (query === "") {
        return list;
    }

    for (const part of query.split("&")) {
        if (part === "") {
            continue;
        }

        const eq = part.indexOf("=");

        list.push(eq == -1 ? [formDecode(part), ""] : [formDecode(part.slice(0, eq)), formDecode(part.slice(eq + 1))]);
    }

    return list;
}

function serializeQuery(list) {
    let out = "";

    for (let i = 0; i < list.length; i++) {
        out += (i ? "&" : "") + formEncode(list[i][0]) + "=" + formEncode(list[i][1]);
    }

    return out;
}
// }}}

// {{{ URL
class URL {
    constructor(url, base) {
        need(arguments.length, 1, "URL constructor");

        const parts = parseURL(url, base);

        if (parts === null) {
            throw new TypeError(`URL constructor : ${url} is not a valid URL`);
        }

        this[s_Parts] = parts;
        this[s_Params] = null;
    }

    static parse(url, base) {
        need(arguments.length, 1, "URL.parse");

        const parts = parseURL(url, base);

        if (parts === null) {
            return null;
        }

        const instance = Object.create(URL.prototype);

        instance[s_Parts] = parts;
        instance[s_Params] = null;

        return instance;
    }

    static canParse(url, base) {
        need(arguments.length, 1, "URL.canParse");

        return parseURL(url, base) !== null;
    }

    get href() {
        check(this, s_Parts, "URL.href");
        return this[s_Parts][HREF];
    }

    set href(value) {
        check(this, s_Parts, "URL.href");

        const parts = setURL(this[s_Parts][HREF], HREF, value);

        if (parts === null) {
            throw new TypeError(`URL.href : ${value} is not a valid URL`);
        }

        this[s_Parts] = parts;

        if (this[s_Params]) {
            this[s_Params][s_List] = parseQuery(parts[SEARCH].slice(1));
        }
    }

    get origin() {
        check(this, s_Parts, "URL.origin");
        return this[s_Parts][ORIGIN];
    }

    get searchParams() {
        check(this, s_Parts, "URL.searchParams");

        if (this[s_Params] === null) {
            const params = new URLSearchParams(this[s_Parts][SEARCH]);

            params[s_URL] = this;
            this[s_Params] = params;
        }

        return this[s_Params];
    }

    toString() {
        check(this, s_Parts, "URL.toString");
        return this[s_Parts][HREF];
    }

    toJSON() {
        check(this, s_Parts, "URL.toJSON");
        return this[s_Parts][HREF];
    }
}

for (const [name, index] of [["protocol", PROTOCOL], ["username", USERNAME], ["password", PASSWORD], ["host", HOST],
                             ["hostname", HOSTNAME], ["port", PORT], ["pathname", PATHNAME], ["search", SEARCH],
                             ["hash", HASH]]) {
    Object.defineProperty(URL.prototype, name, {
        configurable: true,
        get: {[name]() {
            check(this, s_Parts, "URL." + name);
            return this[s_Parts][index];
        }}[name],
        set: {[name](value) {
            check(this, s_Parts, "URL." + name);

            const parts = setURL(this[s_Parts][HREF], index, value);

            if (parts !== null) {
                this[s_Parts] = parts;

                if (index == SEARCH && this[s_Params]) {
                    this[s_Params][s_List] = parseQuery(parts[SEARCH].slice(1));
                }
            }
        }}[name]
    });
}

expose(URL, "URL");
// }}}

// {{{ URLSearchParams
class URLSearchParams {
    constructor(init = "") {
        const list = [];

        this[s_List] = list;
        this[s_URL] = null;

        if (init !== null && (typeof init == "object" || typeof init == "function")) {
            const iterator = init[Symbol.iterator];

            if (iterator !== undefined && iterator !== null) {
                // A sequence of pairs
                if (typeof iterator != "function") {
                    throw new TypeError("URLSearchParams constructor : the argument can't be iterated");
                }

                for (const pair of init) {
                    if (pair === null || (typeof pair != "object" && typeof pair != "function")) {
                        throw new TypeError("URLSearchParams constructor : each item must be a [name, value] pair");
                    }

                    const items = Array.from(pair);

                    if (items.length != 2) {
                        throw new TypeError("URLSearchParams constructor : each item must be a [name, value] pair");
                    }

                    list.push([usv(items[0]), usv(items[1])]);
                }
            } else {
                // A record
                const seen = new Map();

                for (const key of Reflect.ownKeys(init)) {
                    const desc = Reflect.getOwnPropertyDescriptor(init, key);

                    if (desc === undefined || !desc.enumerable) {
                        continue;
                    }

                    const name = usv(key), value = usv(init[key]);

                    if (seen.has(name)) {
                        seen.get(name)[1] = value;
                    } else {
                        const pair = [name, value];

                        seen.set(name, pair);
                        list.push(pair);
                    }
                }
            }
        } else {
            let query = usv(init);

            if (query[0] == "?") {
                query = query.slice(1);
            }

            this[s_List] = parseQuery(query);
        }
    }

    get size() {
        check(this, s_List, "URLSearchParams.size");
        return this[s_List].length;
    }

    append(name, value) {
        check(this, s_List, "URLSearchParams.append");
        need(arguments.length, 2, "URLSearchParams.append");

        this[s_List].push([usv(name), usv(value)]);
        updateURL(this);
    }

    delete(name, value) {
        check(this, s_List, "URLSearchParams.delete");
        need(arguments.length, 1, "URLSearchParams.delete");

        name = usv(name);

        if (value !== undefined) {
            value = usv(value);
            this[s_List] = this[s_List].filter((pair) => pair[0] !== name || pair[1] !== value);
        } else {
            this[s_List] = this[s_List].filter((pair) => pair[0] !== name);
        }

        updateURL(this);
    }

    get(name) {
        check(this, s_List, "URLSearchParams.get");
        need(arguments.length, 1, "URLSearchParams.get");

        name = usv(name);

        for (const pair of this[s_List]) {
            if (pair[0] === name) {
                return pair[1];
            }
        }

        return null;
    }

    getAll(name) {
        check(this, s_List, "URLSearchParams.getAll");
        need(arguments.length, 1, "URLSearchParams.getAll");

        name = usv(name);

        return this[s_List].filter((pair) => pair[0] === name).map((pair) => pair[1]);
    }

    has(name, value) {
        check(this, s_List, "URLSearchParams.has");
        need(arguments.length, 1, "URLSearchParams.has");

        name = usv(name);

        if (value !== undefined) {
            value = usv(value);
            return this[s_List].some((pair) => pair[0] === name && pair[1] === value);
        }

        return this[s_List].some((pair) => pair[0] === name);
    }

    set(name, value) {
        check(this, s_List, "URLSearchParams.set");
        need(arguments.length, 2, "URLSearchParams.set");

        name = usv(name);
        value = usv(value);

        // The first one takes the value, the others go
        let found = false;

        this[s_List] = this[s_List].filter((pair) => {
            if (pair[0] !== name) {
                return true;
            }

            if (found) {
                return false;
            }

            found = true;
            pair[1] = value;

            return true;
        });

        if (!found) {
            this[s_List].push([name, value]);
        }

        updateURL(this);
    }

    sort() {
        check(this, s_List, "URLSearchParams.sort");

        // By code units, and stable
        this[s_List].sort((a, b) => (a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0));
        updateURL(this);
    }

    forEach(callback, thisArg) {
        check(this, s_List, "URLSearchParams.forEach");
        need(arguments.length, 1, "URLSearchParams.forEach");

        if (typeof callback != "function") {
            throw new TypeError("URLSearchParams.forEach : the argument is not a function");
        }

        // The list can change while it's read
        for (let i = 0; i < this[s_List].length; i++) {
            const pair = this[s_List][i];

            callback.call(thisArg, pair[1], pair[0], this);
        }
    }

    keys() {
        check(this, s_List, "URLSearchParams.keys");
        return iterate(this, 0);
    }

    values() {
        check(this, s_List, "URLSearchParams.values");
        return iterate(this, 1);
    }

    entries() {
        check(this, s_List, "URLSearchParams.entries");
        return iterate(this, 2);
    }

    toString() {
        check(this, s_List, "URLSearchParams.toString");
        return serializeQuery(this[s_List]);
    }
}

// The URL the parameters are the ones of follows them
function updateURL(params) {
    const url = params[s_URL];

    if (url !== null) {
        const parts = setURL(url[s_Parts][HREF], SEARCH, serializeQuery(params[s_List]));

        if (parts !== null) {
            url[s_Parts] = parts;
        }
    }
}

const IteratorPrototype = Object.getPrototypeOf(Object.getPrototypeOf([][Symbol.iterator]()));
const ParamsIteratorPrototype = Object.create(IteratorPrototype, {
    next: {
        writable: true, enumerable: true, configurable: true,
        value: function next() {
            check(this, s_State, "URLSearchParams Iterator.next");

            const state = this[s_State];
            const list = state.params[s_List];

            if (state.index >= list.length) {
                return { value: undefined, done: true };
            }

            const pair = list[state.index++];

            return { value: state.kind == 2 ? [pair[0], pair[1]] : pair[state.kind], done: false };
        }
    },
    [Symbol.toStringTag]: { value: "URLSearchParams Iterator", configurable: true }
});

function iterate(params, kind) {
    const iterator = Object.create(ParamsIteratorPrototype);

    iterator[s_State] = { params, kind, index: 0 };

    return iterator;
}

expose(URLSearchParams, "URLSearchParams");

Object.defineProperty(URLSearchParams.prototype, Symbol.iterator, {
    value: URLSearchParams.prototype.entries, writable: true, configurable: true
});
// }}}

// {{{ TextEncoder, TextDecoder (UTF-8)
class TextEncoder {
    constructor() {
        this[s_State] = true;
    }

    get encoding() {
        check(this, s_State, "TextEncoder.encoding");
        return "utf-8";
    }

    encode(input = "") {
        check(this, s_State, "TextEncoder.encode");
        return encode(input);
    }

    encodeInto(source, destination) {
        check(this, s_State, "TextEncoder.encodeInto");
        need(arguments.length, 2, "TextEncoder.encodeInto");

        if (!(destination instanceof Uint8Array)) {
            throw new TypeError("TextEncoder.encodeInto : the destination is not a Uint8Array");
        }

        const [read, written] = encodeInto(source, destination);

        return { read, written };
    }
}

expose(TextEncoder, "TextEncoder");

const utf8Labels = ["utf-8", "utf8", "unicode-1-1-utf-8", "unicode11utf8", "unicode20utf8", "x-unicode20utf8"];

function dictionary(options, what) {
    if (options === undefined || options === null) {
        return {};
    }

    if (typeof options != "object" && typeof options != "function") {
        throw new TypeError(`${what} : the options are not an object`);
    }

    return options;
}

class TextDecoder {
    constructor(label = "utf-8", options = undefined) {
        const name = `${label}`.replace(/^[\t\n\f\r ]+|[\t\n\f\r ]+$/g, "").toLowerCase();

        if (!utf8Labels.includes(name)) {
            throw new RangeError(`TextDecoder constructor : the "${label}" encoding is not supported (only UTF-8 is)`);
        }

        options = dictionary(options, "TextDecoder constructor");

        this[s_Fatal] = Boolean(options.fatal);
        this[s_IgnoreBOM] = Boolean(options.ignoreBOM);
        this[s_Pending] = null;
        this[s_BOMSeen] = false;
    }

    get encoding() {
        check(this, s_Fatal, "TextDecoder.encoding");
        return "utf-8";
    }

    get fatal() {
        check(this, s_Fatal, "TextDecoder.fatal");
        return this[s_Fatal];
    }

    get ignoreBOM() {
        check(this, s_Fatal, "TextDecoder.ignoreBOM");
        return this[s_IgnoreBOM];
    }

    decode(input = undefined, options = undefined) {
        check(this, s_Fatal, "TextDecoder.decode");

        const stream = Boolean(dictionary(options, "TextDecoder.decode").stream);
        let bytes = input === undefined ? new Uint8Array(0) : input;
        const pending = this[s_Pending];

        this[s_Pending] = null;

        if (pending !== null) {
            // The start of a character the last call ended with
            const view = ArrayBuffer.isView(bytes) ? new Uint8Array(bytes.buffer, bytes.byteOffset, bytes.byteLength)
                                                   : new Uint8Array(bytes);
            const merged = new Uint8Array(pending.length + view.length);

            merged.set(pending, 0);
            merged.set(view, pending.length);
            bytes = merged;
        }

        let text, left;

        try {
            [text, left] = decode(bytes, this[s_Fatal], !stream);
        } catch (e) {
            this[s_BOMSeen] = false;
            throw e;
        }

        if (left > 0) {
            const view = ArrayBuffer.isView(bytes) ? new Uint8Array(bytes.buffer, bytes.byteOffset, bytes.byteLength)
                                                   : new Uint8Array(bytes);

            this[s_Pending] = view.slice(view.length - left);
        }

        if (!this[s_BOMSeen] && text.length > 0) {
            this[s_BOMSeen] = true;

            if (!this[s_IgnoreBOM] && text.charCodeAt(0) == 0xFEFF) {
                text = text.slice(1);
            }
        }

        if (!stream) {
            this[s_BOMSeen] = false;
        }

        return text;
    }
}

expose(TextDecoder, "TextDecoder");
// }}}
};
)NIDIUMJS";

#endif
