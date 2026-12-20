/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    fetch(), Headers, Request and Response, as the web has them (the Fetch standard), over HTTP for
    http: and https:, File.read() for the files of the application (file: in its directory, and
    nidium's private://, user://, system://, embed://), and data: URLs. docs/api/fetch.md says what
    differs from a browser: no streams (body is null, the body comes whole), no Blob nor FormData,
    no cookies, no CORS (nothing to protect), no cache.
*/

const HTTP_SCHEMES = new Set(["http:", "https:"]);
const FILE_SCHEMES = new Set(["file:", "private:", "user:", "system:", "embed:"]);
const NULL_BODY_STATUS = new Set([101, 103, 204, 205, 304]);
const REDIRECT_STATUS = new Set([301, 302, 303, 307, 308]);
/* The methods of HTTP, which a browser writes in capitals whatever the case they're given in */
const NORMALIZED_METHODS = new Set(["DELETE", "GET", "HEAD", "OPTIONS", "POST", "PUT"]);
const FORBIDDEN_METHODS = new Set(["CONNECT", "TRACE", "TRACK"]);
/* What nidium's HTTP writes itself, as a browser does (the others are sent as they are given) */
const MANAGED_HEADERS = new Set(["content-length", "host", "connection", "keep-alive", "transfer-encoding",
                                 "te", "trailer", "upgrade"]);
/*
    Without anything from the server : as Firefox (network.http.response.timeout). An
    AbortSignal.timeout() is the way to wait less
*/
const SILENCE_TIMEOUT = 300000;

const TOKEN = /^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/;

const s_List = Symbol("list");
const s_Guard = Symbol("guard");
const s_Body = Symbol("body");
const s_Used = Symbol("used");
const s_State = Symbol("state");

/* The base of a relative URL : the one of the document, or of the application without one */
function baseURL() {
    if (typeof location == "object" && location !== null && typeof location.href == "string") {
        return location.href;
    }

    const cwd = typeof process == "object" && typeof process.cwd == "function" ? `${process.cwd()}` : "";

    if (cwd === "") {
        return undefined;
    }

    const base = cwd.startsWith("/") ? "file://" + cwd : cwd;

    return base.endsWith("/") ? base : base + "/";
}

function parseURL(input, what) {
    const url = URL.parse(`${input}`, baseURL());

    if (url === null) {
        throw new TypeError(`${what}: "${input}" isn't a valid URL`);
    }

    return url;
}

// {{{ Headers
function normalizeValue(value) {
    return `${value}`.replace(/^[\t\n\r ]+|[\t\n\r ]+$/g, "");
}

function checkName(name, what) {
    name = `${name}`;

    if (!TOKEN.test(name)) {
        throw new TypeError(`${what}: "${name}" is an invalid header name`);
    }

    return name.toLowerCase();
}

function checkValue(value, what) {
    value = normalizeValue(value);

    if (/[\0\n\r]/.test(value)) {
        throw new TypeError(`${what}: an invalid header value`);
    }

    return value;
}

class Headers {
    constructor(init = undefined) {
        this[s_List] = [];
        this[s_Guard] = "none";

        if (init === undefined || init === null) {
            if (init === null) {
                throw new TypeError("Headers constructor: null can't be the headers");
            }
            return;
        }

        fillHeaders(this, init, "Headers constructor");
    }

    append(name, value) {
        checkGuard(this, "Headers.append");
        this[s_List].push([checkName(name, "Headers.append"), checkValue(value, "Headers.append")]);
    }

    delete(name) {
        checkGuard(this, "Headers.delete");
        name = checkName(name, "Headers.delete");
        this[s_List] = this[s_List].filter(([n]) => n !== name);
    }

    get(name) {
        name = checkName(name, "Headers.get");

        const values = this[s_List].filter(([n]) => n === name).map(([, v]) => v);

        return values.length == 0 ? null : values.join(", ");
    }

    getSetCookie() {
        return this[s_List].filter(([n]) => n === "set-cookie").map(([, v]) => v);
    }

    has(name) {
        name = checkName(name, "Headers.has");

        return this[s_List].some(([n]) => n === name);
    }

    set(name, value) {
        checkGuard(this, "Headers.set");
        name = checkName(name, "Headers.set");
        value = checkValue(value, "Headers.set");

        const list = this[s_List];
        const at = list.findIndex(([n]) => n === name);

        if (at == -1) {
            list.push([name, value]);
            return;
        }

        list[at] = [name, value];
        this[s_List] = list.filter(([n], i) => i <= at || n !== name);
    }

    forEach(callback, thisArg = undefined) {
        if (typeof callback != "function") {
            throw new TypeError("Headers.forEach: Argument 1 is not callable");
        }

        for (const [name, value] of this) {
            callback.call(thisArg, value, name, this);
        }
    }

    *entries() {
        /* Sorted by name, the values of a name joined but the ones of set-cookie */
        const names = [...new Set(this[s_List].map(([n]) => n))].sort();

        for (const name of names) {
            if (name === "set-cookie") {
                for (const value of this.getSetCookie()) {
                    yield [name, value];
                }
            } else {
                yield [name, this.get(name)];
            }
        }
    }

    *keys() {
        for (const [name] of this.entries()) {
            yield name;
        }
    }

    *values() {
        for (const [, value] of this.entries()) {
            yield value;
        }
    }

    [Symbol.iterator]() {
        return this.entries();
    }
}

function checkGuard(headers, what) {
    if (headers[s_Guard] === "immutable") {
        throw new TypeError(`${what}: the headers are immutable`);
    }
}

function fillHeaders(headers, init, what) {
    if (typeof init != "object" && typeof init != "function") {
        throw new TypeError(`${what}: the headers must be an object`);
    }

    if (init instanceof Headers) {
        for (const [name, value] of init[s_List]) {
            headers[s_List].push([name, value]);
        }
        return;
    }

    if (typeof init[Symbol.iterator] == "function") {
        for (const pair of init) {
            const items = typeof pair == "object" && pair !== null && typeof pair[Symbol.iterator] == "function"
                ? [...pair] : null;

            if (items === null || items.length != 2) {
                throw new TypeError(`${what}: a header must be a pair of a name and a value`);
            }

            headers.append(items[0], items[1]);
        }
        return;
    }

    for (const name of Object.keys(init)) {
        headers.append(name, init[name]);
    }
}

function immutableHeaders(list) {
    const headers = new Headers();

    headers[s_List] = list;
    headers[s_Guard] = "immutable";

    return headers;
}
// }}}

// {{{ Bodies
/* The bytes of what can be a body, and the Content-Type it gives when there is none */
function extractBody(body) {
    if (typeof body == "string") {
        return { bytes: new TextEncoder().encode(body), type: "text/plain;charset=UTF-8" };
    }

    if (body instanceof ArrayBuffer) {
        return { bytes: new Uint8Array(body.slice(0)), type: null };
    }

    if (ArrayBuffer.isView(body)) {
        return { bytes: new Uint8Array(body.buffer.slice(body.byteOffset, body.byteOffset + body.byteLength)),
                 type: null };
    }

    if (body instanceof URLSearchParams) {
        return { bytes: new TextEncoder().encode(body.toString()),
                 type: "application/x-www-form-urlencoded;charset=UTF-8" };
    }

    /* Anything else is a string, as for a browser (BodyInit has USVString) */
    return { bytes: new TextEncoder().encode(`${body}`), type: "text/plain;charset=UTF-8" };
}

function consume(object, what) {
    if (object[s_Used]) {
        return Promise.reject(new TypeError(`${what}: the body was already read`));
    }

    const bytes = object[s_Body];

    if (bytes !== null) {
        object[s_Used] = true;
    }

    return Promise.resolve(bytes === null ? new Uint8Array(0) : bytes);
}

/* What Request and Response have : the body, read once */
const bodyMethods = {
    get body() {
        /* No ReadableStream in nidium : the body is read with the methods below */
        return null;
    },

    get bodyUsed() {
        return this[s_Used];
    },

    arrayBuffer() {
        return consume(this, `${this.constructor.name}.arrayBuffer`).then((bytes) => bytes.slice().buffer);
    },

    bytes() {
        return consume(this, `${this.constructor.name}.bytes`).then((bytes) => bytes.slice());
    },

    text() {
        return consume(this, `${this.constructor.name}.text`).then((bytes) => new TextDecoder().decode(bytes));
    },

    json() {
        return this.text().then((text) => JSON.parse(text));
    }
};

function mixBody(cls) {
    for (const name of Object.getOwnPropertyNames(bodyMethods)) {
        Object.defineProperty(cls.prototype, name, Object.getOwnPropertyDescriptor(bodyMethods, name));
    }
}
// }}}

// {{{ Request
const REQUEST_DEFAULTS = {
    mode: "cors", credentials: "same-origin", cache: "default", redirect: "follow", referrer: "about:client",
    referrerPolicy: "", integrity: "", keepalive: false, priority: "auto", destination: ""
};

function normalizeMethod(method) {
    method = `${method}`;

    if (!TOKEN.test(method)) {
        throw new TypeError(`Request constructor: "${method}" is an invalid method`);
    }

    const upper = method.toUpperCase();

    if (FORBIDDEN_METHODS.has(upper)) {
        throw new TypeError(`Request constructor: the method ${upper} is forbidden`);
    }

    return NORMALIZED_METHODS.has(upper) ? upper : method;
}

class Request {
    constructor(input, init = {}) {
        if (init === null || (typeof init != "object" && typeof init != "function")) {
            init = {};
        }

        const from = input instanceof Request ? input : null;
        const state = from === null
            ? Object.assign({ url: null, method: "GET", headers: null, signal: null }, REQUEST_DEFAULTS)
            : Object.assign({}, from[s_State]);

        if (from === null) {
            const url = parseURL(input, "Request constructor");

            if (url.username !== "" || url.password !== "") {
                throw new TypeError(`Request constructor: "${input}" has credentials`);
            }

            state.url = url.href;
        } else if (from[s_Used] && init.body === undefined) {
            throw new TypeError("Request constructor: the body of the Request was already read");
        }

        if (init.method !== undefined) {
            state.method = normalizeMethod(init.method);
        }

        for (const name of ["mode", "credentials", "cache", "redirect", "referrer", "referrerPolicy", "integrity",
                            "priority"]) {
            if (init[name] !== undefined) {
                state[name] = `${init[name]}`;
            }
        }

        if (init.keepalive !== undefined) {
            state.keepalive = Boolean(init.keepalive);
        }

        if (!["follow", "error", "manual"].includes(state.redirect)) {
            throw new TypeError(`Request constructor: "${state.redirect}" isn't a value of redirect`);
        }

        const headers = new Headers(init.headers !== undefined ? init.headers
                                    : from !== null ? from.headers : undefined);
        let body = from === null ? null : from[s_Body];

        if (init.body !== undefined && init.body !== null) {
            if (state.method === "GET" || state.method === "HEAD") {
                throw new TypeError("Request constructor: a GET or HEAD request can't have a body");
            }

            const extracted = extractBody(init.body);

            body = extracted.bytes;

            if (extracted.type !== null && !headers.has("content-type")) {
                headers.append("content-type", extracted.type);
            }
        } else if (init.body === null) {
            body = null;
        }

        /* The signal of a request follows the one it was given, as a browser's does */
        const controller = new AbortController();
        const given = init.signal !== undefined ? init.signal : from !== null ? from.signal : null;

        if (given !== null && given !== undefined) {
            if (!(given instanceof AbortSignal)) {
                throw new TypeError("Request constructor: signal isn't an AbortSignal");
            }

            if (given.aborted) {
                controller.abort(given.reason);
            } else {
                given.addEventListener("abort", () => controller.abort(given.reason), { once: true });
            }
        }

        state.signal = controller.signal;
        state.headers = headers;

        this[s_State] = state;
        this[s_Body] = body;
        this[s_Used] = false;

        if (from !== null && init.body === undefined && body !== null) {
            /* The body moves to the new request */
            from[s_Used] = true;
        }
    }

    get method() { return this[s_State].method; }
    get url() { return this[s_State].url; }
    get headers() { return this[s_State].headers; }
    get destination() { return this[s_State].destination; }
    get referrer() { return this[s_State].referrer; }
    get referrerPolicy() { return this[s_State].referrerPolicy; }
    get mode() { return this[s_State].mode; }
    get credentials() { return this[s_State].credentials; }
    get cache() { return this[s_State].cache; }
    get redirect() { return this[s_State].redirect; }
    get integrity() { return this[s_State].integrity; }
    get keepalive() { return this[s_State].keepalive; }
    get isReloadNavigation() { return false; }
    get isHistoryNavigation() { return false; }
    get signal() { return this[s_State].signal; }
    get duplex() { return "half"; }

    clone() {
        if (this[s_Used]) {
            throw new TypeError("Request.clone: the body was already read");
        }

        return new Request(this, { body: this[s_Body] === null ? undefined : this[s_Body].slice() });
    }
}

mixBody(Request);
// }}}

// {{{ Response
function newResponse(fields) {
    const response = Object.create(Response.prototype);

    response[s_State] = Object.assign({ type: "default", url: "", redirected: false, status: 200,
                                        statusText: "", headers: immutableHeaders([]) }, fields);
    response[s_Body] = fields.body === undefined ? null : fields.body;
    response[s_Used] = false;

    return response;
}

class Response {
    constructor(body = null, init = {}) {
        if (init === null || (typeof init != "object" && typeof init != "function")) {
            init = {};
        }

        const status = init.status === undefined ? 200 : Number(init.status);
        const statusText = init.statusText === undefined ? "" : `${init.statusText}`;

        if (!Number.isInteger(status) || status < 200 || status > 599) {
            throw new RangeError(`Response constructor: ${init.status} isn't a status between 200 and 599`);
        }

        if (/[\r\n]/.test(statusText) || /[^\t\x20-\x7e\x80-\xff]/.test(statusText)) {
            throw new TypeError("Response constructor: an invalid statusText");
        }

        const headers = new Headers(init.headers);
        let bytes = null;

        if (body !== null && body !== undefined) {
            if (NULL_BODY_STATUS.has(status)) {
                throw new TypeError(`Response constructor: a response of status ${status} can't have a body`);
            }

            const extracted = extractBody(body);

            bytes = extracted.bytes;

            if (extracted.type !== null && !headers.has("content-type")) {
                headers.append("content-type", extracted.type);
            }
        }

        this[s_State] = { type: "default", url: "", redirected: false, status, statusText, headers };
        this[s_Body] = bytes;
        this[s_Used] = false;
    }

    static error() {
        return newResponse({ type: "error", status: 0 });
    }

    static redirect(url, status = 302) {
        const target = parseURL(url, "Response.redirect");

        if (!REDIRECT_STATUS.has(Number(status))) {
            throw new RangeError(`Response.redirect: ${status} isn't a status of redirection`);
        }

        return newResponse({ status: Number(status), headers: immutableHeaders([["location", target.href]]) });
    }

    static json(data, init = {}) {
        const text = JSON.stringify(data);

        if (text === undefined) {
            throw new TypeError("Response.json: the data can't be written as JSON");
        }

        const response = new Response(text, init);

        response.headers.set("content-type", "application/json");

        return response;
    }

    get type() { return this[s_State].type; }
    get url() { return this[s_State].url; }
    get redirected() { return this[s_State].redirected; }
    get status() { return this[s_State].status; }
    get ok() { return this[s_State].status >= 200 && this[s_State].status <= 299; }
    get statusText() { return this[s_State].statusText; }
    get headers() { return this[s_State].headers; }

    clone() {
        if (this[s_Used]) {
            throw new TypeError("Response.clone: the body was already read");
        }

        const headers = this[s_State].headers;
        const copy = newResponse(Object.assign({}, this[s_State], {
            headers: headers[s_Guard] === "immutable" ? immutableHeaders(headers[s_List].slice())
                                                      : new Headers(headers),
            body: this[s_Body] === null ? null : this[s_Body].slice()
        }));

        return copy;
    }
}

mixBody(Response);
// }}}

// {{{ fetch()
/* The Content-Type of a file of the application, from its extension */
const FILE_TYPES = {
    html: "text/html", htm: "text/html", css: "text/css", js: "text/javascript", mjs: "text/javascript",
    json: "application/json", txt: "text/plain", xml: "application/xml", svg: "image/svg+xml",
    png: "image/png", jpg: "image/jpeg", jpeg: "image/jpeg", gif: "image/gif", webp: "image/webp",
    wasm: "application/wasm", mp3: "audio/mpeg", ogg: "audio/ogg", wav: "audio/wav", flac: "audio/flac",
    mp4: "video/mp4", webm: "video/webm", woff: "font/woff", woff2: "font/woff2", ttf: "font/ttf",
    otf: "font/otf", nml: "application/xml"
};

function networkError(message, cause) {
    const error = new TypeError(`fetch failed: ${message}`);

    if (cause !== undefined) {
        error.cause = cause;
    }

    return error;
}

function fetchHTTP(request, resolve, reject) {
    const state = request[s_State];
    const headers = {};
    const http = new HTTP(state.url);
    const signal = state.signal;
    let done = false;

    for (const [name, value] of state.headers[s_List]) {
        if (MANAGED_HEADERS.has(name)) {
            continue;
        }
        headers[name] = name in headers ? `${headers[name]}, ${value}` : value;
    }

    if (!("accept" in headers)) {
        headers.accept = "*/*";
    }

    const onAbort = () => {
        if (!done) {
            done = true;
            http.stop();
            reject(signal.reason);
        }
    };

    const finish = () => {
        done = true;
        signal.removeEventListener("abort", onAbort);
    };

    signal.addEventListener("abort", onAbort);

    http.addEventListener("error", (event) => {
        if (done) {
            return;
        }
        finish();
        reject(networkError(event.error, { error: event.error, errorCode: event.errorCode }));
    });

    http.addEventListener("response", (event) => {
        if (done) {
            return;
        }
        finish();

        const status = event.statusCode;

        if (state.redirect !== "follow" && REDIRECT_STATUS.has(status)) {
            if (state.redirect === "error") {
                reject(networkError(`the response is a redirection (${status}) and redirect is "error"`));
                return;
            }

            /* "manual" : what a browser gives, a response that says nothing of the redirection */
            resolve(newResponse({ type: "opaqueredirect", url: state.url, status: 0 }));
            return;
        }

        const list = [];

        for (const name of Object.keys(event.headers || {})) {
            list.push([name.toLowerCase(), `${event.headers[name]}`]);
        }

        const body = event.data instanceof ArrayBuffer && state.method !== "HEAD" && !NULL_BODY_STATUS.has(status)
            ? new Uint8Array(event.data) : null;

        resolve(newResponse({
            type: "basic", url: event.url || state.url, redirected: Boolean(event.redirected), status,
            statusText: event.statusText || "", headers: immutableHeaders(list), body
        }));
    });

    try {
        http.request({
            method: state.method,
            headers,
            data: request[s_Body] === null ? undefined : request[s_Body],
            raw: true,
            timeout: SILENCE_TIMEOUT,
            followLocation: state.redirect === "follow",
            /* What browsers follow */
            maxRedirects: 20
        });
    } catch (e) {
        finish();
        reject(networkError(e && e.message ? e.message : `${e}`, e));
    }
}

/* A file of the application (file: in its directory) or a location of nidium (private://...) */
function fetchFile(request, url, resolve, reject) {
    const state = request[s_State];

    if (state.method !== "GET" && state.method !== "HEAD") {
        reject(networkError(`${url.protocol} only knows GET and HEAD, not ${state.method}`));
        return;
    }

    const location = url.protocol === "file:" ? decodeURIComponent(url.pathname) : url.href;
    const signal = state.signal;
    let done = false;

    const onAbort = () => {
        if (!done) {
            done = true;
            reject(signal.reason);
        }
    };

    signal.addEventListener("abort", onAbort);

    try {
        File.read(location, (error, data) => {
            signal.removeEventListener("abort", onAbort);

            if (done) {
                return;
            }
            done = true;

            if (error) {
                reject(networkError(`${error}`, { error }));
                return;
            }

            const bytes = new Uint8Array(data);
            const extension = /\.([a-z0-9]+)$/i.exec(url.pathname);
            const type = extension === null ? undefined : FILE_TYPES[extension[1].toLowerCase()];
            const list = [["content-length", `${bytes.byteLength}`]];

            if (type !== undefined) {
                list.unshift(["content-type", type]);
            }

            resolve(newResponse({
                type: "basic", url: url.href, status: 200, statusText: "OK", headers: immutableHeaders(list),
                body: state.method === "HEAD" ? null : bytes
            }));
        });
    } catch (e) {
        /* A path out of the directory of the application, a location nidium doesn't know */
        signal.removeEventListener("abort", onAbort);
        done = true;
        reject(networkError(e && e.message ? e.message : `${e}`, e));
    }
}

/* data:[<type>][;base64],<data> */
function fetchData(request, url, resolve, reject) {
    const state = request[s_State];
    const href = url.href;
    const comma = href.indexOf(",");

    if (comma == -1) {
        reject(networkError("a data: URL without a comma"));
        return;
    }

    let type = decodeURIComponent(href.slice(5, comma)).trim();
    const payload = href.slice(comma + 1).replace(/#.*$/, "");
    const base64 = /;\s*base64$/i.test(type);
    let bytes;

    if (base64) {
        type = type.replace(/;\s*base64$/i, "");

        let binary;

        try {
            binary = atob(decodeURIComponent(payload).replace(/[\t\n\f\r ]/g, ""));
        } catch (e) {
            reject(networkError("the base64 of a data: URL isn't valid"));
            return;
        }

        bytes = new Uint8Array(binary.length);
        for (let i = 0; i < binary.length; i++) {
            bytes[i] = binary.charCodeAt(i);
        }
    } else {
        /* Percent-decoded to bytes, not to characters */
        const out = [];

        for (let i = 0; i < payload.length; i++) {
            const c = payload.charCodeAt(i);

            if (payload[i] === "%" && /^[0-9a-fA-F]{2}$/.test(payload.slice(i + 1, i + 3))) {
                out.push(parseInt(payload.slice(i + 1, i + 3), 16));
                i += 2;
            } else if (c < 0x80) {
                out.push(c);
            } else {
                out.push(...new TextEncoder().encode(payload[i]));
            }
        }
        bytes = new Uint8Array(out);
    }

    if (type === "" || type.startsWith(";")) {
        type = "text/plain" + (type === "" ? ";charset=US-ASCII" : type);
    }

    resolve(newResponse({
        type: "basic", url: href, status: 200, statusText: "OK",
        headers: immutableHeaders([["content-type", type]]), body: state.method === "HEAD" ? null : bytes
    }));
}

function fetch(input, init = undefined) {
    return new Promise((resolve, reject) => {
        const request = new Request(input, init);
        const signal = request.signal;

        if (signal.aborted) {
            reject(signal.reason);
            return;
        }

        const url = new URL(request.url);

        if (HTTP_SCHEMES.has(url.protocol)) {
            fetchHTTP(request, resolve, reject);
        } else if (FILE_SCHEMES.has(url.protocol)) {
            fetchFile(request, url, resolve, reject);
        } else if (url.protocol === "data:") {
            fetchData(request, url, resolve, reject);
        } else {
            reject(networkError(`nidium doesn't fetch ${url.protocol} URLs`));
        }
    });
}
// }}}

function expose(name, value) {
    Object.defineProperty(globalThis, name, { value, writable: true, configurable: true, enumerable: false });
}

for (const cls of [Headers, Request, Response]) {
    Object.defineProperty(cls.prototype, Symbol.toStringTag, { value: cls.name, configurable: true });
}

expose("Headers", Headers);
expose("Request", Request);
expose("Response", Response);
expose("fetch", fetch);

export { fetch, Headers, Request, Response };
