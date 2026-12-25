/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The document of an application (all of them but <application dom="none">) :
    install() replaces the document of nidium by a Document, before the scripts
    of the application run, ready() fills its body with the <layout> of the NML
    file, and loaded() fires its events once the module scripts ran.
*/

import * as events from "./events.js";
import * as tree from "./tree.js";
import * as html from "./html.js";
import * as documents from "./document.js";
import * as style from "./style.js";
import * as windows from "./window.js";
import * as markup from "./markup.js";
import * as sheets from "./stylesheets.js";
import * as display from "./display.js";
import * as animations from "./animations.js";
import * as geometry from "./geometry.js";
/* Times what the two above do, when nidium is asked for a profile */
import "./profile.js";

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

    /* "C:/directory" on Windows */
    const url = URL.parse(cwd.startsWith("/") ? "file://" + cwd : /^[a-z]:\//i.test(cwd) ? "file:///" + cwd : cwd);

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

    /*
        new Audio(url), as in HTML : an <audio> element. The Audio of nidium keeps
        what it has (Audio.getContext(), its audio graph) on this one.
    */
    const NativeAudio = globalThis.Audio;
    const HTMLAudioElement = html.interfaces.HTMLAudioElement;

    function Audio(src) {
        if (new.target === undefined) {
            throw new TypeError("Audio is a constructor : new Audio()");
        }

        const element = main.createElement("audio");

        element.setAttribute("preload", "auto");

        if (src !== undefined) {
            element.setAttribute("src", `${src}`);
        }

        return element;
    }

    Audio.prototype = HTMLAudioElement.prototype;

    if (typeof NativeAudio == "object" && NativeAudio !== null) {
        /* An object of nidium : its functions and properties are the ones of its class */
        const proto = Object.getPrototypeOf(NativeAudio);

        for (const name of Object.getOwnPropertyNames(proto)) {
            const descriptor = Object.getOwnPropertyDescriptor(proto, name);

            if (name == "constructor" || name in Audio) {
                continue;
            }

            if (descriptor.get !== undefined) {
                /* sessionType : read and set on the native one */
                Object.defineProperty(Audio, name, {
                    get: () => NativeAudio[name],
                    set: descriptor.set !== undefined ? (value) => { NativeAudio[name] = value; } : undefined,
                    enumerable: true, configurable: true
                });
            } else if (typeof NativeAudio[name] == "function") {
                Audio[name] = NativeAudio[name].bind(NativeAudio);
            }
        }
    }

    expose("Audio", Audio);

    /*
        new Image(width, height), as in HTML : an <img> element. The Image class of nidium
        (what loads the pictures, see images.js) isn't a global of a standard application.
    */
    const HTMLImageElement = html.interfaces.HTMLImageElement;

    function Image(width = undefined, height = undefined) {
        if (new.target === undefined) {
            throw new TypeError("Image is a constructor : new Image()");
        }

        const element = main.createElement("img");

        if (width !== undefined) {
            element.setAttribute("width", `${width >>> 0}`);
        }

        if (height !== undefined) {
            element.setAttribute("height", `${height >>> 0}`);
        }

        return element;
    }

    Image.prototype = HTMLImageElement.prototype;

    expose("Image", Image);

    /*
        Nothing makes an ImageBitmap (there is no createImageBitmap()) : the interface is there for
        what asks whether a picture is one, as three.js does for the textures of its WebGL 2 renderer
    */
    class ImageBitmap {
        constructor() {
            throw new TypeError("Illegal constructor");
        }
    }

    expose("ImageBitmap", ImageBitmap);

    expose("CSSStyleDeclaration", style.CSSStyleDeclaration);

    for (const name of Object.keys(sheets.interfaces)) {
        expose(name, sheets.interfaces[name]);
    }

    for (const name of Object.keys(animations.interfaces)) {
        expose(name, animations.interfaces[name]);
    }

    /* The sheets of <link> and @import : only the files of the application */
    sheets.hooks.read = (url) => {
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

    expose("getComputedStyle", sheets.getComputedStyle);
    expose("DOMRect", geometry.DOMRect);
    expose("matchMedia", function matchMedia(query) {
        if (arguments.length < 1) {
            throw new TypeError("matchMedia: 1 argument required");
        }

        return sheets.createMediaQueryList(query);
    });
    expose("document", main);

    windows.install(main);
    animations.install(main);

    /* The elements are displayed in the window (there is none for a script without one) */
    if (typeof Canvas == "function" && typeof main.addToRootCanvas == "function") {
        display.install(main);
    }

    return main;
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

        markup.build(layout, main.body);
    } catch (e) {
        events.report(e);
    }

    /* The module scripts of <assets> run now, as the deferred scripts of HTML, then loaded() */
    setReadyState("interactive");
}

/* After the module scripts */
function loaded() {
    events.fire(main, new events.Event("DOMContentLoaded", { bubbles: true }));
    setReadyState("complete");

    try {
        /* The element of the layout that asks for the focus */
        const first = main.querySelector("[autofocus]");

        if (first !== null && typeof first.focus == "function") {
            first.focus();
        }
    } catch (e) {
        events.report(e);
    }

    windows.loaded(main);
}

export { install, ready, loaded };
