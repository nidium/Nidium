/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Runs one page of the WebGL conformance tests of Khronos (khronos/sdk/tests), as cts-pages.py
    prepared it in gen/ : the document is made from the steps of the page, its scripts are loaded
    in order as a browser does, and what its harness (js-test-pre.js) reports is counted. One
    page per process : pages declare what they want at the top level.

    The page comes from the environment :

        CTS_PAGE      conformance/attribs/gl-enable-vertex-attrib.html
        CTS_VERSION   2 for a WebGL 2 context (the "webglVersion" the pages read in their URL)
        CTS_TIMEOUT   seconds a page gets (20)
        CTS_VERBOSE   1 : prints the messages of what fails, and what the page logs

    Prints one line, then the failures when asked :

        CTS <page> <passed>/<total> [TIMEOUT | THREW | ERROR <what>]

    THREW : a script of the page stopped on an exception and the page didn't end by itself.
*/
(function () {
    const env = typeof process == "object" && process.env || {};
    const page = env.CTS_PAGE;
    const verbose = env.CTS_VERBOSE === "1";
    const print = console.log.bind(console);
    const TESTS = "khronos/sdk/tests/";
    const origin = "file:///cts/";
    const search = env.CTS_VERSION === "2" ? "?webglVersion=2" : "";
    const failures = [];
    let passed = 0, total = 0, done = false, loading = 0, threw = false, running = false;

    function finish(note) {
        if (done) {
            return;
        }

        done = true;
        print(`CTS ${page} ${passed}/${total}${note ? " " + note : ""}`);

        if (verbose) {
            for (const failure of failures.slice(0, 40)) {
                print("  FAIL " + failure.replace(/\s+/g, " ").slice(0, 300));
            }
        }

        setTimeout(() => process.exit(0), 0);
    }

    function failed(message) {
        total++;
        failures.push(message);
    }

    if (!page) {
        print("CTS ? 0/0 ERROR no CTS_PAGE");
        process.exit(1);
        return;
    }

    /* {{{ Where things are : the URLs of a page are relative to it */
    const pageURL = new URL(origin + page + search);

    /* The file of a URL, from the directory of this application */
    function fileOf(reference) {
        const url = new URL(String(reference), pageURL);

        if (!url.href.startsWith(origin)) {
            return null;
        }

        return TESTS + decodeURIComponent(url.pathname.slice("/cts/".length));
    }

    function read(path, encoding) {
        let content;

        try {
            content = encoding ? File.readSync(path, { encoding }) : File.readSync(path);
        } catch (e) {}

        if (content === undefined || content === null) {
            throw new Error("can't read " + path);
        }

        return content;
    }

    /* A script, run as a script of the page. A failure is one of the page */
    function run(path) {
        running = true;

        try {
            load(path);
        } catch (error) {
            threw = true;
            failed(`uncaught in ${path}: ${error && error.message || error}`);
        }

        running = false;

        if (path.endsWith("/js-test-pre.js")) {
            /*
                What it writes in the page for who reads it : markup of HTML given to innerHTML, which
                nidium reads as XML. Nobody reads the page here.
            */
            globalThis._addSpan = () => {};
        }
    }
    /* }}} */

    /* {{{ What a page asks its window */
    const location = {
        href: pageURL.href, origin: "file://", protocol: "file:", host: "", hostname: "", port: "",
        pathname: pageURL.pathname, search, hash: "",
        assign() {}, replace() {}, reload() {},
        toString() {
            return pageURL.href;
        }
    };

    Object.defineProperty(globalThis, "location", { value: location, writable: true, configurable: true });
    Object.defineProperty(document, "location", { value: location, writable: true, configurable: true });

    /* A page alone is its own parent ("top" is where the window of nidium is on the screen) */
    Object.defineProperty(globalThis, "parent", { value: globalThis, writable: true, configurable: true });

    /* What js-test-pre.js tells */
    globalThis.webglTestHarness = {
        reportResults(url, success, message, skipped) {
            if (skipped) {
                return;
            }

            total++;

            if (success) {
                passed++;
            } else {
                failures.push(String(message));
            }
        },
        notifyFinished() {
            finish();
        }
    };

    if (!verbose) {
        /* Pages log what they do */
        for (const name of ["log", "info", "warn", "error", "debug"]) {
            console[name] = () => {};
        }
    }

    globalThis.addEventListener("error", (event) => {
        /* The one of a script that is being loaded is counted there */
        if (!running) {
            failed(`uncaught: ${event.message || event.error}`);
        }
    });
    globalThis.addEventListener("unhandledrejection", (event) => {
        failed(`unhandled rejection: ${event.reason && event.reason.stack || event.reason}`);
        event.preventDefault();
    });

    /* window.postMessage() to itself : how the pages wait for nothing (setZeroTimeout) */
    if (typeof globalThis.postMessage != "function") {
        globalThis.postMessage = (data) => {
            queueMicrotask(() => {
                setTimeout(() => {
                    globalThis.dispatchEvent(new MessageEvent("message", { data, source: globalThis, origin: "null" }));
                }, 0);
            });
        };
    }

    /* window.name : a script in strict mode that assigns "name" without declaring it counts on it */
    if (!("name" in globalThis)) {
        globalThis.name = "";
    }

    /* The display, for the pages that compare it with what WebGL can draw */
    if (globalThis.screen === undefined) {
        globalThis.screen = { width: globalThis.innerWidth, height: globalThis.innerHeight, colorDepth: 24, pixelDepth: 24 };
    }

    /* The pictures the pages make of their canvases are for who looks at the page */
    if (globalThis.HTMLCanvasElement && !HTMLCanvasElement.prototype.toDataURL) {
        HTMLCanvasElement.prototype.toDataURL = () => "data:image/png;base64,";
    }

    /* Files, read where the page is */
    class LocalRequest extends EventTarget {
        constructor() {
            super();
            this.readyState = 0;
            this.status = 0;
            this.statusText = "";
            this.responseType = "";
            this.response = null;
            this.responseText = "";
            this.onreadystatechange = null;
            this.onload = null;
            this.onerror = null;
            this.onloadend = null;
        }

        open(method, url, async = true) {
            this.url = url;
            this.async = async !== false;
            this.readyState = 1;
        }

        overrideMimeType() {}
        setRequestHeader() {}

        getResponseHeader() {
            return null;
        }

        abort() {}

        send() {
            const complete = () => {
                const path = fileOf(this.url);
                let ok = false;

                try {
                    if (this.responseType == "arraybuffer") {
                        this.response = read(path);
                    } else {
                        this.responseText = read(path, "utf8");
                        this.response = this.responseType == "json" ? JSON.parse(this.responseText) : this.responseText;
                    }

                    ok = true;
                } catch (e) {}

                this.status = ok ? 200 : 404;
                this.readyState = 4;
                this.notify("readystatechange");
                this.notify(ok ? "load" : "error");
                this.notify("loadend");
            };

            if (this.async) {
                loading++;
                setTimeout(() => {
                    loading--;
                    complete();
                }, 0);
            } else {
                complete();
            }
        }

        notify(type) {
            const event = new Event(type);

            if (typeof this["on" + type] == "function") {
                this["on" + type](event);
            }

            this.dispatchEvent(event);
        }
    }

    globalThis.XMLHttpRequest = LocalRequest;
    globalThis.fetch = (url) => new Promise((resolve, reject) => {
        setTimeout(() => {
            try {
                const path = fileOf(url);
                const bytes = read(path);

                resolve({
                    ok: true, status: 200, url: String(url),
                    text: () => Promise.resolve(read(path, "utf8")),
                    json: () => Promise.resolve(JSON.parse(read(path, "utf8"))),
                    arrayBuffer: () => Promise.resolve(bytes),
                    blob: () => Promise.resolve(typeof Blob == "function" ? new Blob([bytes]) : bytes)
                });
            } catch (error) {
                reject(new TypeError("fetch: " + error.message));
            }
        }, 0);
    });

    /* The pictures of a page are next to it, the application is elsewhere */
    for (const cls of [globalThis.HTMLImageElement, globalThis.HTMLVideoElement, globalThis.HTMLSourceElement]) {
        const descriptor = cls && Object.getOwnPropertyDescriptor(cls.prototype, "src")
                           || globalThis.HTMLMediaElement && cls === globalThis.HTMLVideoElement
                              && Object.getOwnPropertyDescriptor(HTMLMediaElement.prototype, "src");

        if (descriptor && descriptor.set) {
            Object.defineProperty(cls.prototype, "src", {
                get: descriptor.get,
                set(value) {
                    const path = /^(data|blob):/.test(value) ? null : fileOf(value);

                    descriptor.set.call(this, path === null ? value : path);
                },
                enumerable: true, configurable: true
            });
        }
    }
    /* }}} */

    /* {{{ Scripts */
    const isScript = (node) => node instanceof HTMLScriptElement
                               && /^(|text\/javascript|application\/javascript)$/i.test((node.getAttribute("type") || "").trim());

    /* A script element added by a script (how a page ends : js-test-post.js) is loaded after the script that adds it */
    for (const name of ["appendChild", "insertBefore"]) {
        const native = Node.prototype[name];

        Node.prototype[name] = { [name](node, ...rest) {
            const result = native.call(this, node, ...rest);

            if (!building && isScript(node) && node.hasAttribute("src")) {
                loading++;
                setTimeout(() => {
                    loading--;

                    const path = fileOf(node.getAttribute("src"));

                    if (path === null) {
                        node.dispatchEvent(new Event("error"));
                        return;
                    }

                    run(path);
                    node.dispatchEvent(new Event("load"));
                }, 0);
            }

            return result;
        } }[name];
    }

    let building = false;

    /*
        An element with an id is a property of the window of its page (<canvas id="canvas"> is
        "canvas" for the scripts), unless something has this name already
    */
    function named(element) {
        const id = element.getAttribute("id");

        if (id && !(id in globalThis)) {
            Object.defineProperty(globalThis, id, {
                configurable: true,
                get: () => document.getElementById(id) || undefined,
                set(value) {
                    Object.defineProperty(globalThis, id, { value, writable: true, configurable: true, enumerable: true });
                }
            });
        }
    }

    function build(steps) {
        const stack = [document.body];

        building = true;

        for (const step of steps) {
            const parent = stack[stack.length - 1];

            switch (step[0]) {
                case "open": {
                    if (step[1] == "title") {
                        /* The text that follows */
                        stack.push(null);
                        break;
                    }

                    const element = document.createElement(step[1]);

                    for (const name in step[2]) {
                        try {
                            element.setAttribute(name, name == "src" && step[1] != "script" ? fileOf(step[2][name]) || step[2][name]
                                                                                                : step[2][name]);
                        } catch (e) {}
                    }

                    (parent || document.body).appendChild(element);
                    stack.push(element);
                    named(element);
                    break;
                }
                case "close":
                    if (stack.length > 1) {
                        stack.pop();
                    }
                    break;
                case "text":
                    if (parent === null) {
                        document.title = step[1].trim();
                    } else {
                        parent.appendChild(document.createTextNode(step[1]));
                    }
                    break;
                case "data":
                case "script": {
                    const element = document.createElement("script");

                    for (const name in step[1]) {
                        element.setAttribute(name, step[1][name]);
                    }

                    if (step[0] == "data") {
                        element.textContent = step[2];
                    }

                    (parent || document.body).appendChild(element);

                    if (step[0] == "script") {
                        /* As when a page is read : the script runs before what follows exists */
                        building = false;
                        run(step[2] !== null ? "gen/" + step[2] : fileOf(step[1].src));
                        building = true;
                    }
                    break;
                }
            }

            if (done) {
                break;
            }
        }

        building = false;
    }
    /* }}} */

    /* The text of a script that is data, as it is : shaders are read with it */
    if (globalThis.HTMLScriptElement) {
        /* Where a script comes from : pages find the other files of the tests from the one of js-test-pre.js */
        Object.defineProperty(HTMLScriptElement.prototype, "src", {
            get() {
                const value = this.getAttribute("src");

                return value === null ? "" : new URL(value, pageURL).href;
            },
            set(value) {
                this.setAttribute("src", String(value));
            },
            enumerable: true, configurable: true
        });

        Object.defineProperty(HTMLScriptElement.prototype, "text", {
            get() {
                return this.textContent;
            },
            set(value) {
                this.textContent = value;
            },
            enumerable: true, configurable: true
        });
    }

    function start() {
        let info;

        try {
            load("gen/" + page + ".page.js");
            info = globalThis.__ctsPage;
        } catch (e) {}

        if (!info) {
            finish("ERROR no such page (cts-pages.py makes them)");
            return;
        }

        setTimeout(() => finish("TIMEOUT"), (Number(env.CTS_TIMEOUT) || 20) * 1000);
        build(info.steps);

        /* The page is read */
        document.dispatchEvent(new Event("DOMContentLoaded", { bubbles: true }));

        if (info.onload) {
            try {
                (0, eval)(info.onload);
            } catch (error) {
                failed(`uncaught in onload: ${error && error.stack || error}`);
            }
        }

        globalThis.dispatchEvent(new Event("load"));

        if (threw) {
            /* A script of the page stopped on an exception : what ends the page was likely after it */
            setTimeout(() => finish("THREW"), 3000);
        }
    }

    if (document.readyState == "complete") {
        start();
    } else {
        globalThis.addEventListener("ready", start, { once: true });
    }
})();
