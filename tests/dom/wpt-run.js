/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Runs files of web-platform-tests (tests/dom/wpt, see the README) and
    compares the number of tests each one passes with wpt.expected :

        <passed>/<total> <file>
        skip <file>             (not run : hangs, or needs what can't be given)

    Options : --filter <text> (files whose path has it), --verbose (the tests
    that fail), --update (writes wpt.expected again, for the files that ran)
*/

(function() {

const harness = globalThis.__wptHarness;
const HERE = __dirname.replace(/\/?$/, "/");
const ROOT = HERE + "wpt/";
const EXPECTED = HERE + "wpt.expected";

const options = { filter: null, verbose: false, update: false };

for (let i = 0; i < process.argv.length; i++) {
    switch (process.argv[i]) {
        case "--filter": options.filter = process.argv[++i]; break;
        case "--verbose": options.verbose = true; break;
        case "--update": options.update = true; break;
    }
}

function read(path) {
    let content;

    try {
        content = File.readSync(path, { encoding: "utf8" });
    } catch (e) {}

    if (typeof content != "string") {
        throw new Error("Can't read " + path);
    }

    return content;
}

function write(path, content) {
    const file = new File(path);

    file.openSync("w+");
    file.writeSync(content);
    file.closeSync();
}

/* The location of what a test file refers to */
function resolve(from, reference) {
    reference = reference.split("?")[0].split("#")[0];

    if (reference[0] == "/") {
        return ROOT + reference.slice(1);
    }

    const parts = (ROOT + from).split("/");
    parts.pop();

    for (const part of reference.split("/")) {
        if (part == "..") parts.pop();
        else if (part != ".") parts.push(part);
    }

    return parts.join("/");
}

const HARNESS_SCRIPTS = /\/resources\/(testharness|testharnessreport|testdriver|testdriver-vendor|testdriver-actions)\.js$/;

/* What a file runs : {title, timeout, markup, scripts: [{name, code}]} */
function parse(file) {
    const content = read(ROOT + file);
    const ret = { title: file.split("/").pop(), timeout: 4000, markup: "", scripts: [] };

    if (/\.js$/.test(file)) {
        for (const [, key, value] of content.matchAll(/^\/\/\s*META:\s*(\w+)=(.*)$/gm)) {
            if (key == "script") {
                ret.scripts.push({ name: value.trim(), code: read(resolve(file, value.trim())) });
            } else if (key == "title") {
                ret.title = value.trim();
            } else if (key == "timeout" && value.trim() == "long") {
                ret.timeout = 12000;
            }
        }

        ret.scripts.push({ name: file, code: content });

        return ret;
    }

    /* A document : its scripts in order, and what is left is its markup */
    const title = /<title>([\s\S]*?)<\/title>/i.exec(content);

    if (title) {
        ret.title = title[1].trim();
    }

    if (/<meta[^>]+name=["']?timeout["']?[^>]+content=["']?long/i.test(content)) {
        ret.timeout = 12000;
    }

    ret.markup = content.replace(/<script\b([^>]*)>([\s\S]*?)<\/script>/gi, (all, attributes, code) => {
        const src = /\bsrc\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))/i.exec(attributes);

        if (src) {
            const location = resolve(file, src[1] || src[2] || src[3]);

            if (!HARNESS_SCRIPTS.test(location)) {
                ret.scripts.push({ name: src[1] || src[2] || src[3], code: read(location) });
            }
        } else if (!/\btype\s*=\s*["']?(?!text\/javascript|module)[^"'\s>]+/i.test(attributes)) {
            ret.scripts.push({ name: file, code });
        }

        return "";
    });

    /* The whole document without its scripts, for the DOM that has an HTML parser */
    ret.source = ret.markup;

    const body = /<body[^>]*>([\s\S]*)$/i.exec(ret.markup);

    ret.markup = (body ? body[1] : ret.markup)
        .replace(/<!doctype[^>]*>/i, "")
        .replace(/<\/?(html|head|body)\b[^>]*>/gi, "")
        .replace(/<title>[\s\S]*?<\/title>/i, "")
        .replace(/<(meta|link)\b[^>]*>/gi, "")
        .trim();

    return ret;
}

/* Gives the file a document of its own, as far as the DOM allows : a test may have removed anything */
function resetDocument(test) {
    try {
        if (typeof Document == "function" && document instanceof Document) {
            while (document.firstChild) {
                document.removeChild(document.firstChild);
            }

            const html = document.createElement("html");

            document.appendChild(document.implementation.createDocumentType("html", "", ""));
            document.appendChild(html);
            html.appendChild(document.createElement("head"));
            html.appendChild(document.createElement("body"));
        }

        const body = document.body;

        if (body && typeof body.replaceChildren == "function") {
            body.replaceChildren();
        }

        if (test.source && body && typeof DOMParser == "function") {
            /*
                The document as the parser of HTML reads it (with scripting,
                which DOMParser doesn't have) : the content of its <html>
                element, without what would load something
            */
            const html = document.documentElement;
            const tag = /<html\b([^>]*)>/i.exec(test.source);

            html.innerHTML = test.source;

            if (tag && tag[1].trim()) {
                const parsed = new DOMParser().parseFromString(`<html ${tag[1]}>`, "text/html");

                for (const attribute of parsed.documentElement.attributes) {
                    html.setAttribute(attribute.name, attribute.value);
                }
            }

            for (const node of Array.from(document.head.childNodes)) {
                if (node.nodeType != 1 || /^(title|meta|link|base)$/.test(node.localName)) {
                    node.remove();
                }
            }

            /* Without the spaces around the content, that the scripts taken out left */
            const content = document.body;

            while (content.firstChild && content.firstChild.nodeType == 3 && content.firstChild.data.trim() === "") {
                content.firstChild.remove();
            }

            while (content.lastChild && content.lastChild.nodeType == 3 && content.lastChild.data.trim() === "") {
                content.lastChild.remove();
            }

            if (content.firstChild && content.firstChild.nodeType == 3) {
                content.firstChild.data = content.firstChild.data.replace(/^\s+/, "");
            }

            if (content.lastChild && content.lastChild.nodeType == 3) {
                content.lastChild.data = content.lastChild.data.replace(/\s+$/, "");
            }
        } else if (test.markup && body) {
            body.innerHTML = test.markup;
        }

        if ("title" in document) {
            document.title = test.title;
        }
    } catch (e) {}
}

/* What a file may replace on the window, and the next one expects */
const windowEvent = Object.getOwnPropertyDescriptor(globalThis, "event");

/*
    Every file has a new window in a browser. Here they share one : the
    classes are put back as they were when a file changed them (a few do,
    to check that the DOM doesn't call what a page can replace).
*/
const pristine = [];

function snapshot() {
    const seen = new Set();
    const add = (object) => {
        if (object === null || (typeof object != "object" && typeof object != "function") || seen.has(object)) {
            return;
        }

        seen.add(object);

        const properties = new Map();

        for (const key of Reflect.ownKeys(object)) {
            properties.set(key, Object.getOwnPropertyDescriptor(object, key));
        }

        pristine.push({ object, properties });
    };

    for (const name of Object.getOwnPropertyNames(globalThis)) {
        const descriptor = Object.getOwnPropertyDescriptor(globalThis, name);

        if (typeof descriptor.value == "function" && /^[A-Z]/.test(name)) {
            add(descriptor.value);
            add(descriptor.value.prototype);
        }
    }
}

/* The properties of the window before the first file : what a file adds (a variable it didn't declare) is removed */
let globalNames = null;

function restore() {
    for (const key of Reflect.ownKeys(globalThis)) {
        if (!globalNames.has(key)) {
            try {
                delete globalThis[key];
            } catch (e) {
            }
        }
    }

    if (typeof document == "object" && "adoptedStyleSheets" in document) {
        try {
            document.adoptedStyleSheets = [];
        } catch (e) {
        }
    }

    for (const { object, properties } of pristine) {
        for (const key of Reflect.ownKeys(object)) {
            if (!properties.has(key)) {
                try {
                    delete object[key];
                } catch (e) {
                }
            }
        }

        for (const [key, descriptor] of properties) {
            const current = Object.getOwnPropertyDescriptor(object, key);

            if (current === undefined || current.value !== descriptor.value || current.get !== descriptor.get
                || current.set !== descriptor.set) {
                try {
                    Object.defineProperty(object, key, descriptor);
                } catch (e) {
                }
            }
        }
    }
}

async function runFile(file) {
    let test;

    if (windowEvent) {
        Object.defineProperty(globalThis, "event", windowEvent);
    }

    if (pristine.length == 0) {
        snapshot();
        globalNames = new Set(Reflect.ownKeys(globalThis));
    } else {
        restore();
    }

    try {
        test = parse(file);
    } catch (e) {
        return { failure: String(e.message || e), tests: [] };
    }

    resetDocument(test);

    harness.begin({
        title: test.title,
        timeout: Math.min(test.timeout, 3000),
        read: (resource) => read(resolve(file, resource))
    });

    /*
        One function for the scripts of the file : what they declare is
        shared between them, not with the next file
    */
    const code = test.scripts.map((script) => script.code).join("\n;\n");

    try {
        new Function(code + "\n//# sourceURL=" + file).call(globalThis);
    } catch (e) {
        harness.error(e);
    }

    return await harness.end(test.timeout);
}

async function main() {
    const lines = read(EXPECTED).split("\n");
    const counters = { files: 0, passed: 0, total: 0, better: 0, worse: 0, skipped: 0 };
    const started = Date.now();

    for (let i = 0; i < lines.length; i++) {
        const match = /^(skip|(\d+)\/(\d+))\s+(\S+)(.*)$/.exec(lines[i]);

        if (!match) {
            continue;
        }

        const file = match[4];

        if (options.filter && file.indexOf(options.filter) == -1) {
            continue;
        }

        if (match[1] == "skip") {
            counters.skipped++;
            continue;
        }

        const result = await runFile(file);
        const failed = result.tests.filter((test) => test.status != "PASS" && test.status != "PRECONDITION_FAILED");
        const passed = result.tests.length - failed.length;
        const total = result.tests.length + (result.failure ? 1 : 0);
        const expected = +match[2];

        counters.files++;
        counters.passed += passed;
        counters.total += total;

        if (passed != expected || total != +match[3]) {
            const sign = passed < expected ? "-" : passed > expected ? "+" : "~";

            if (passed < expected) counters.worse++;
            if (passed > expected) counters.better++;

            console.log(`${sign} ${file}: ${passed}/${total} (was ${match[2]}/${match[3]})`);
            lines[i] = `${passed}/${total} ${file}${match[5]}`;
        }

        if (options.verbose) {
            console.log(`${passed}/${total} ${file}`);
            if (result.failure) {
                console.log(`    (file) ${result.failure}`);
            }
            for (const test of failed) {
                console.log(`    ${test.status} ${test.name}: ${test.message}`);
            }
        }
    }

    if (options.update) {
        write(EXPECTED, lines.join("\n"));
    }

    console.log(`WPT files=${counters.files} passed=${counters.passed}/${counters.total}`
        + ` better=${counters.better} worse=${counters.worse} skipped=${counters.skipped}`
        + ` seconds=${Math.round((Date.now() - started) / 1000)}`);

    process.exit(counters.worse ? 1 : 0);
}

/* Once the document is there */
window.addEventListener("ready", () => {
    main().catch((e) => {
        console.log("WPT runner failed: " + e + "\n" + (e && e.stack));
        process.exit(2);
    });
});

})();
