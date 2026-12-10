/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The document of an application that asks for the DOM of the web
    (<application dom="standard">) : install() replaces the document of nidium
    by a Document, before the scripts of the application run, and ready()
    fills its body with the <layout> of the NML file.
*/

const DOMException = require("./DOMException.js");
const events = require("./events.js");
const tree = require("./tree.js");
const html = require("./html.js");
const documents = require("./document.js");
const style = require("./style.js");
const windows = require("./window.js");
const markup = require("./markup.js");
const css = require("./css.js");
const cascade = require("./cascade.js");

const { s_NodeType } = tree.symbols;
const { s_URL, s_Window, s_ReadyState } = documents.symbols;

let main = null;

function expose(name, value) {
    Object.defineProperty(globalThis, name, { value, writable: true, configurable: true, enumerable: false });
}

/* Where the application is : what its relative URLs are relative to */
function applicationURL() {
    const cwd = typeof process == "object" && typeof process.cwd == "function" ? `${process.cwd()}` : "";

    if (cwd === "") {
        return "about:blank";
    }

    const url = URL.parse(cwd.startsWith("/") ? "file://" + cwd : cwd);

    if (url === null) {
        return "about:blank";
    }

    if (!url.pathname.endsWith("/")) {
        url.pathname += "/";
    }

    return url.href;
}

function install() {
    const native = globalThis.document;

    main = documents.createDocument(documents.HTMLDocument, {
        html: true, contentType: "text/html", url: applicationURL()
    });

    documents.populate(main, null);

    main[s_Window] = globalThis;
    main[s_ReadyState] = "loading";

    tree.internals.setMainDocument(main);

    /* What the document of nidium does and a Document doesn't (loadFont(), getFrameStats()...) */
    for (const name of Object.getOwnPropertyNames(Object.getPrototypeOf(native))) {
        if (name != "constructor" && typeof native[name] == "function" && !(name in main)) {
            Object.defineProperty(main, name, {
                value: native[name].bind(native), writable: true, configurable: true, enumerable: false
            });
        }
    }

    for (const name of ["Node", "NodeList", "HTMLCollection", "CharacterData", "Text", "CDATASection", "Comment",
                        "ProcessingInstruction", "DocumentFragment", "DocumentType", "Attr", "NamedNodeMap",
                        "DOMTokenList", "Element"]) {
        expose(name, tree[name]);
    }

    for (const name of ["Document", "HTMLDocument", "XMLDocument", "DOMImplementation", "SVGElement"]) {
        expose(name, documents[name]);
    }

    for (const name of Object.keys(html.interfaces)) {
        expose(name, html.interfaces[name]);
    }

    expose("CSSStyleDeclaration", style.CSSStyleDeclaration);

    for (const name of Object.keys(css.interfaces)) {
        expose(name, css.interfaces[name]);
    }

    /* What media queries and the lengths relative to the window are computed with */
    const nativeWindow = globalThis;

    css.hooks.environment = () => ({
        width: Number(nativeWindow.innerWidth) || 0, height: Number(nativeWindow.innerHeight) || 0,
        resolution: Number(nativeWindow.devicePixelRatio) || 1, dark: false
    });

    /* The sheets of <link> and @import : only the files of the application */
    css.hooks.read = (url) => {
        const location = URL.parse(url);

        if (location === null || location.protocol !== "file:" || typeof File != "function") {
            return null;
        }

        try {
            const content = File.readSync(decodeURIComponent(location.pathname), { encoding: "utf8" });

            return typeof content == "string" ? content : null;
        } catch (e) {
            return null;
        }
    };

    expose("getComputedStyle", cascade.getComputedStyle);
    expose("matchMedia", function matchMedia(query) {
        if (arguments.length < 1) {
            throw new TypeError("matchMedia: 1 argument required");
        }

        return css.createMediaQueryList(query);
    });
    expose("DOMParser", markup.DOMParser);
    expose("XMLSerializer", markup.XMLSerializer);
    expose("document", main);

    windows.install(main);

    return main;
}

/* The tree NML gives for <layout> : { type, attributes, children } and { type: "textNode", text } */
function build(items, parent) {
    for (const item of items) {
        if (item.type == "textNode") {
            parent.appendChild(main.createTextNode(item.text));
            continue;
        }

        let element;

        try {
            element = main.createElement(item.type);
        } catch (e) {
            console.error(`<${item.type}> can't be created: ${e.message}`);
            continue;
        }

        const attributes = item.attributes || {};

        for (const name of Object.keys(attributes)) {
            try {
                element.setAttribute(name, attributes[name]);
            } catch (e) {
                console.error(`The "${name}" attribute of <${item.type}> can't be set: ${e.message}`);
            }
        }

        parent.appendChild(element);

        if (item.children) {
            build(item.children, element);
        }
    }
}

function setReadyState(state) {
    main[s_ReadyState] = state;
    events.fire(main, new events.Event("readystatechange"));
}

function ready(layout) {
    try {
        layout = layout || [];

        /* The content of <layout> : what it has itself is for the body */
        if (layout.length == 1 && layout[0].type == "layout") {
            const attributes = layout[0].attributes || {};

            for (const name of Object.keys(attributes)) {
                main.body.setAttribute(name, attributes[name]);
            }

            layout = layout[0].children || [];
        }

        build(layout, main.body);
    } catch (e) {
        events.report(e);
    }

    setReadyState("interactive");
    events.fire(main, new events.Event("DOMContentLoaded", { bubbles: true }));
    setReadyState("complete");
    windows.loaded(main);
}

module.exports = { install, ready };
