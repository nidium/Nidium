/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The classes of the HTML elements (https://html.spec.whatwg.org) : their
    properties that are attributes, the state of the form controls, the
    content of <template>. How they are displayed and how the controls are
    used is not here.
*/

import OS from "OS";
import DOMException from "./DOMException.js";
import * as events from "./events.js";
import * as tree from "./tree.js";
import * as style from "./style.js";
import * as focusing from "./focus.js";
import * as images from "./images.js";
import * as media from "./media.js";
import * as uievents from "./uievents.js";

const { Element, HTMLCollection } = tree;
const { defineEventHandler, finishInterface } = events;
const {
    s_NodeType, s_Doc, s_Parent, s_First, s_Next, s_Local, s_NS, s_Host, s_AttrChanged, s_ChildrenChanged, s_Cloned,
    s_ChildVersion, s_TemplateDocument, s_Adopted
} = tree.symbols;
const { ELEMENT_NODE, HTML_NS } = tree.constants;
const {
    getAttr, setAttr, dropAttr, findAttr, textOf, replaceAll, createText, createFragment, tokenList, liveList,
    following, need, isConnected, treeVersion, clone, link, setDocument
} = tree.internals;

/* {{{ Properties that are attributes */
function reflectString(cls, property, attribute = property.toLowerCase()) {
    Object.defineProperty(cls.prototype, property, {
        get() {
            const value = getAttr(this, attribute);

            return value === null ? "" : value;
        },
        set(value) {
            setAttr(this, attribute, `${value}`);
        },
        enumerable: true, configurable: true
    });
}

function reflectBoolean(cls, property, attribute = property.toLowerCase()) {
    Object.defineProperty(cls.prototype, property, {
        get() {
            return getAttr(this, attribute) !== null;
        },
        set(value) {
            if (value) {
                if (getAttr(this, attribute) === null) {
                    setAttr(this, attribute, "");
                }
            } else {
                dropAttr(this, attribute);
            }
        },
        enumerable: true, configurable: true
    });
}

function parseInteger(value) {
    if (value === null) {
        return NaN;
    }

    const match = /^[\t\n\f\r ]*([+-]?[0-9]+)/.exec(value);

    return match === null ? NaN : parseInt(match[1], 10);
}

function reflectInteger(cls, property, fallback = 0, attribute = property.toLowerCase(), min = -2147483648) {
    Object.defineProperty(cls.prototype, property, {
        get() {
            const value = parseInteger(getAttr(this, attribute));

            return Number.isNaN(value) || value < min || value > 2147483647 ? fallback : value;
        },
        set(value) {
            value = value | 0;

            if (value < min) {
                throw new DOMException(`${property} can't be ${value}`, "IndexSizeError");
            }

            setAttr(this, attribute, String(value));
        },
        enumerable: true, configurable: true
    });
}

/* One of |values|, in lowercase : |missing| without attribute, |invalid| for anything else */
function reflectEnumerated(cls, property, attribute, values, missing, invalid = missing) {
    Object.defineProperty(cls.prototype, property, {
        get() {
            const value = getAttr(this, attribute);

            if (value === null) {
                return missing;
            }

            const lowered = value.toLowerCase();

            return values.includes(lowered) ? lowered : invalid;
        },
        set(value) {
            setAttr(this, attribute, `${value}`);
        },
        enumerable: true, configurable: true
    });
}
/* }}} */

/* {{{ dataset */
class DOMStringMap {
    constructor() {
        throw new TypeError("Illegal constructor");
    }
}

Object.defineProperty(DOMStringMap.prototype, Symbol.toStringTag, { value: "DOMStringMap", configurable: true });

/* "fooBar" is the "data-foo-bar" attribute */
function dataAttribute(property) {
    if (/-[a-z]/.test(property)) {
        throw new DOMException(`"${property}" is not a valid property name`, "SyntaxError");
    }

    return "data-" + property.replace(/[A-Z]/g, (c) => "-" + c.toLowerCase());
}

function dataProperty(attribute) {
    return attribute.substring(5).replace(/-([a-z])/g, (match, c) => c.toUpperCase());
}

const s_Element = Symbol("element");

const datasetHandler = {
    get(target, key) {
    if (typeof key == "string" && !(key in target)) {
        const value = /-[a-z]/.test(key) ? null : getAttr(target[s_Element], dataAttribute(key));

        return value === null ? undefined : value;
    }

    return Reflect.get(target, key, target);
    },

    has(target, key) {
    if (typeof key == "string" && !/-[a-z]/.test(key) && getAttr(target[s_Element], dataAttribute(key)) !== null) {
        return true;
    }

    return Reflect.has(target, key);
    },

    set(target, key, value) {
    if (typeof key != "string") {
        return Reflect.set(target, key, value, target);
    }

    const name = dataAttribute(key);

    value = `${value}`;

    if (!/^[^\t\n\f\r \0/=>]+$/.test(name)) {
        throw new DOMException(`"${key}" is not a valid property name`, "InvalidCharacterError");
    }

    setAttr(target[s_Element], name, value);

    return true;
    },

    defineProperty(target, key, descriptor) {
    if (typeof key != "string") {
        return Reflect.defineProperty(target, key, descriptor);
    }

    if (!("value" in descriptor)) {
        return false;
    }

    return datasetHandler.set(target, key, descriptor.value);
    },

    deleteProperty(target, key) {
    if (typeof key == "string" && !/-[a-z]/.test(key)) {
        dropAttr(target[s_Element], dataAttribute(key));

        return true;
    }

    return Reflect.deleteProperty(target, key);
    },

    ownKeys(target) {
    const keys = [];

    for (const name of target[s_Element].getAttributeNames()) {
        if (name.startsWith("data-") && !/[A-Z]/.test(name)) {
            keys.push(dataProperty(name));
        }
    }

    return keys;
    },

    getOwnPropertyDescriptor(target, key) {
    if (typeof key == "string" && !/-[a-z]/.test(key)) {
        const value = getAttr(target[s_Element], dataAttribute(key));

        if (value !== null) {
            return { value, writable: true, enumerable: true, configurable: true };
        }
    }

    return undefined;
    }
};
/* }}} */

/* {{{ HTMLElement */
const s_Dataset = Symbol("dataset");

class HTMLElement extends Element {
    constructor() {
    super();
    this[s_Dataset] = null;
    this[style.symbols.s_Style] = null;
    }

    get dataset() {
    let dataset = this[s_Dataset];

    if (dataset === null) {
        const target = Object.create(DOMStringMap.prototype);

        target[s_Element] = this;
        dataset = this[s_Dataset] = new Proxy(target, datasetHandler);
    }

    return dataset;
    }

    get innerText() {
    return textOf(this);
    }

    set innerText(value) {
    value = value === null ? "" : `${value}`;

    replaceAll(value === "" ? null : createText(this[s_Doc], value), this);
    }

    get outerText() {
    return textOf(this);
    }

    get isContentEditable() {
    return false;
    }

    get contentEditable() {
    const value = getAttr(this, "contenteditable");

    return value === null ? "inherit" : (value === "" || value.toLowerCase() == "true" ? "true"
                                            : (value.toLowerCase() == "false" ? "false" : "inherit"));
    }

    set contentEditable(value) {
    setAttr(this, "contenteditable", `${value}`);
    }

    focus(options = undefined) {
    focusing.focus(this);
    }

    blur() {
    focusing.blur(this);
    }

    /* A click made by a script : the event, as if the user had clicked */
    click() {
    if (this.disabled === true) {
        return;
    }

    const MouseEvent = globalThis.MouseEvent || events.Event;
    const event = new MouseEvent("click", { bubbles: true, cancelable: true, composed: true, view: globalThis });

    events.dispatch(this, event);
    }
}

style.inlineStyle(HTMLElement);
reflectString(HTMLElement, "title");
reflectString(HTMLElement, "lang");
reflectString(HTMLElement, "accessKey");
reflectString(HTMLElement, "nonce");
reflectBoolean(HTMLElement, "hidden");
reflectBoolean(HTMLElement, "inert");
reflectBoolean(HTMLElement, "autofocus");
reflectEnumerated(HTMLElement, "dir", "dir", ["ltr", "rtl", "auto"], "", "");

Object.defineProperty(HTMLElement.prototype, "tabIndex", {
    get() {
    const value = parseInteger(getAttr(this, "tabindex"));

    /* The elements that take the focus by themselves */
    return Number.isNaN(value) ? (focusable.has(this[s_Local]) ? 0 : -1) : value;
    },
    set(value) {
    setAttr(this, "tabindex", String(value | 0));
    },
    enumerable: true, configurable: true
});

Object.defineProperty(HTMLElement.prototype, "draggable", {
    get() {
    const value = getAttr(this, "draggable");

    return value !== null && value.toLowerCase() == "true";
    },
    set(value) {
    setAttr(this, "draggable", value ? "true" : "false");
    },
    enumerable: true, configurable: true
});

Object.defineProperty(HTMLElement.prototype, "spellcheck", {
    get() {
    const value = getAttr(this, "spellcheck");

    return value === null || value.toLowerCase() != "false";
    },
    set(value) {
    setAttr(this, "spellcheck", value ? "true" : "false");
    },
    enumerable: true, configurable: true
});

const focusable = new Set(["a", "button", "input", "select", "textarea", "iframe", "summary"]);

/* The "onclick" properties : the events of every element and of the document */
const globalEvents = [
    "abort", "animationcancel", "animationend", "animationiteration", "animationstart", "auxclick", "beforeinput",
    "beforetoggle", "blur", "cancel", "canplay", "canplaythrough", "change", "click", "close", "contextmenu",
    "copy", "cuechange", "cut", "dblclick", "drag", "dragend", "dragenter", "dragleave", "dragover", "dragstart",
    "drop", "durationchange", "emptied", "ended", "error", "focus", "focusin", "focusout", "formdata",
    "gotpointercapture", "input", "invalid", "keydown", "keypress", "keyup", "load", "loadeddata", "loadedmetadata",
    "loadstart", "lostpointercapture", "mousedown", "mouseenter", "mouseleave", "mousemove", "mouseout",
    "mouseover", "mouseup", "paste", "pause", "play", "playing", "pointercancel", "pointerdown", "pointerenter",
    "pointerleave", "pointermove", "pointerout", "pointerover", "pointerup", "progress", "ratechange", "reset",
    "resize", "scroll", "scrollend", "securitypolicyviolation", "seeked", "seeking", "select", "selectionchange",
    "selectstart", "slotchange", "stalled", "submit", "suspend", "timeupdate", "toggle", "touchcancel", "touchend",
    "touchmove", "touchstart", "transitioncancel", "transitionend", "transitionrun", "transitionstart",
    "volumechange", "waiting", "wheel"
];

for (const type of globalEvents) {
    defineEventHandler(HTMLElement.prototype, type);
}

finishInterface(HTMLElement, "HTMLElement");
/* }}} */

/* {{{ The elements that only have a class */
const classes = new Map();
const interfaces = { HTMLElement, DOMStringMap };

/* Declares the class of some elements */
function define(name, tags, cls = null) {
    if (cls === null) {
    cls = { [name]: class extends HTMLElement {} }[name];
    }

    finishInterface(cls, name);
    interfaces[name] = cls;

    for (const tag of tags) {
    classes.set(tag, cls);
    }

    return cls;
}

/* The elements that are an HTMLElement */
for (const tag of ["abbr", "address", "article", "aside", "b", "bdi", "bdo", "cite", "code", "dd", "dfn", "dt", "em",
               "figcaption", "figure", "footer", "header", "hgroup", "i", "kbd", "main", "mark", "nav",
               "noscript", "rp", "rt", "ruby", "s", "samp", "search", "section", "small", "strong", "sub",
               "summary", "sup", "u", "var", "wbr", "acronym", "basefont", "big", "center", "nobr", "noembed",
               "noframes", "plaintext", "rb", "rtc", "strike", "tt"]) {
    classes.set(tag, HTMLElement);
}

define("HTMLUnknownElement", []);

const HTMLHtmlElement = define("HTMLHtmlElement", ["html"]);
const HTMLHeadElement = define("HTMLHeadElement", ["head"]);
const HTMLBodyElement = define("HTMLBodyElement", ["body"]);
const HTMLDivElement = define("HTMLDivElement", ["div"]);
const HTMLSpanElement = define("HTMLSpanElement", ["span"]);
const HTMLParagraphElement = define("HTMLParagraphElement", ["p"]);
const HTMLHeadingElement = define("HTMLHeadingElement", ["h1", "h2", "h3", "h4", "h5", "h6"]);
const HTMLUListElement = define("HTMLUListElement", ["ul"]);
const HTMLOListElement = define("HTMLOListElement", ["ol"]);
const HTMLLIElement = define("HTMLLIElement", ["li"]);
const HTMLDListElement = define("HTMLDListElement", ["dl"]);
const HTMLPreElement = define("HTMLPreElement", ["pre", "listing", "xmp"]);
const HTMLQuoteElement = define("HTMLQuoteElement", ["blockquote", "q"]);
const HTMLBRElement = define("HTMLBRElement", ["br"]);
const HTMLHRElement = define("HTMLHRElement", ["hr"]);
const HTMLMenuElement = define("HTMLMenuElement", ["menu"]);
const HTMLModElement = define("HTMLModElement", ["ins", "del"]);
const HTMLPictureElement = define("HTMLPictureElement", ["picture"]);
const HTMLDetailsElement = define("HTMLDetailsElement", ["details"]);
const HTMLDialogElement = define("HTMLDialogElement", ["dialog"]);
const HTMLLegendElement = define("HTMLLegendElement", ["legend"]);
const HTMLFieldSetElement = define("HTMLFieldSetElement", ["fieldset"]);
const HTMLDataListElement = define("HTMLDataListElement", ["datalist"]);
const HTMLOptGroupElement = define("HTMLOptGroupElement", ["optgroup"]);
const HTMLOutputElement = define("HTMLOutputElement", ["output"]);
const HTMLProgressElement = define("HTMLProgressElement", ["progress"]);
const HTMLMeterElement = define("HTMLMeterElement", ["meter"]);
const HTMLDataElement = define("HTMLDataElement", ["data"]);
const HTMLTimeElement = define("HTMLTimeElement", ["time"]);
const HTMLTableElement = define("HTMLTableElement", ["table"]);
const HTMLTableCaptionElement = define("HTMLTableCaptionElement", ["caption"]);
const HTMLTableSectionElement = define("HTMLTableSectionElement", ["thead", "tbody", "tfoot"]);
const HTMLTableRowElement = define("HTMLTableRowElement", ["tr"]);
const HTMLTableCellElement = define("HTMLTableCellElement", ["td", "th"]);
const HTMLTableColElement = define("HTMLTableColElement", ["col", "colgroup"]);
const HTMLMetaElement = define("HTMLMetaElement", ["meta"]);
const HTMLBaseElement = define("HTMLBaseElement", ["base"]);
const HTMLLinkElement = define("HTMLLinkElement", ["link"]);
const HTMLMapElement = define("HTMLMapElement", ["map"]);
const HTMLAreaElement = define("HTMLAreaElement", ["area"]);
const HTMLIFrameElement = define("HTMLIFrameElement", ["iframe"]);
const HTMLEmbedElement = define("HTMLEmbedElement", ["embed"]);
const HTMLObjectElement = define("HTMLObjectElement", ["object"]);
const HTMLParamElement = define("HTMLParamElement", ["param"]);
const HTMLSourceElement = define("HTMLSourceElement", ["source"]);
const HTMLTrackElement = define("HTMLTrackElement", ["track"]);
const HTMLSlotElement = define("HTMLSlotElement", ["slot"]);
const HTMLFontElement = define("HTMLFontElement", ["font"]);
const HTMLDirectoryElement = define("HTMLDirectoryElement", ["dir"]);
const HTMLFrameElement = define("HTMLFrameElement", ["frame"]);
const HTMLFrameSetElement = define("HTMLFrameSetElement", ["frameset"]);
const HTMLMarqueeElement = define("HTMLMarqueeElement", ["marquee"]);

/* <video> and <audio> : media.js */
const { HTMLMediaElement, HTMLVideoElement, HTMLAudioElement } = media.create(HTMLElement);

define("HTMLMediaElement", [], HTMLMediaElement);
define("HTMLAudioElement", ["audio"], HTMLAudioElement);
define("HTMLVideoElement", ["video"], HTMLVideoElement);

for (const name of Object.keys(media.interfaces)) {
    interfaces[name] = media.interfaces[name];
}

reflectString(HTMLMetaElement, "name");
reflectString(HTMLMetaElement, "content");
reflectString(HTMLMetaElement, "httpEquiv", "http-equiv");
reflectString(HTMLLinkElement, "rel");
reflectString(HTMLLinkElement, "type");
reflectString(HTMLLinkElement, "media");
reflectString(HTMLBaseElement, "href");
reflectString(HTMLBaseElement, "target");
reflectString(HTMLQuoteElement, "cite");
reflectString(HTMLModElement, "cite");
reflectString(HTMLModElement, "dateTime");
reflectString(HTMLTimeElement, "dateTime");
reflectString(HTMLDataElement, "value");
reflectString(HTMLIFrameElement, "src");
reflectString(HTMLIFrameElement, "name");
reflectString(HTMLSourceElement, "src");
reflectString(HTMLSourceElement, "type");
reflectString(HTMLSlotElement, "name");
reflectString(HTMLMediaElement, "preload");
reflectBoolean(HTMLMediaElement, "controls");
reflectBoolean(HTMLMediaElement, "autoplay");
reflectBoolean(HTMLMediaElement, "loop");
reflectBoolean(HTMLMediaElement, "defaultMuted", "muted");
reflectBoolean(HTMLDetailsElement, "open");
reflectBoolean(HTMLDialogElement, "open");
reflectBoolean(HTMLOListElement, "reversed");
reflectInteger(HTMLOListElement, "start", 1);
reflectInteger(HTMLLIElement, "value");
reflectInteger(HTMLTableCellElement, "colSpan", 1);
reflectInteger(HTMLTableCellElement, "rowSpan", 1);
reflectBoolean(HTMLFieldSetElement, "disabled");
reflectString(HTMLFieldSetElement, "name");
reflectBoolean(HTMLOptGroupElement, "disabled");
reflectString(HTMLOptGroupElement, "label");

function reflectTokens(cls, property, attribute) {
    Object.defineProperty(cls.prototype, property, {
    get() {
        return tokenList(this, attribute);
    },
    set(value) {
        setAttr(this, attribute, `${value}`);
    },
    enumerable: true, configurable: true
    });
}

reflectTokens(HTMLLinkElement, "relList", "rel");
reflectTokens(HTMLLinkElement, "sizes", "sizes");
reflectTokens(HTMLAreaElement, "relList", "rel");
reflectTokens(HTMLIFrameElement, "sandbox", "sandbox");
reflectTokens(HTMLOutputElement, "htmlFor", "for");
/* }}} */

/* {{{ Links, images */
const HTMLAnchorElement = define("HTMLAnchorElement", ["a"]);

reflectString(HTMLAnchorElement, "target");
reflectString(HTMLAnchorElement, "download");
reflectString(HTMLAnchorElement, "rel");
reflectString(HTMLAnchorElement, "hreflang");
reflectString(HTMLAnchorElement, "type");
reflectString(HTMLAnchorElement, "name");

/* The attribute as an absolute URL, when it is one */
function reflectURL(cls, property, attribute = property.toLowerCase()) {
    Object.defineProperty(cls.prototype, property, {
    get() {
        const value = getAttr(this, attribute);

        if (value === null) {
            return "";
        }

        const url = URL.parse(value, this.baseURI);

        return url === null ? value : url.href;
    },
    set(value) {
        setAttr(this, attribute, `${value}`);
    },
    enumerable: true, configurable: true
    });
}

reflectURL(HTMLAnchorElement, "href");
/* Resolved, as in HTML : what looks for a stylesheet that is already there compares it to a URL (Vite) */
reflectURL(HTMLLinkElement, "href");
reflectURL(HTMLMediaElement, "src");
reflectURL(HTMLVideoElement, "poster");
reflectBoolean(HTMLVideoElement, "playsInline");
reflectInteger(HTMLVideoElement, "width", 0, "width", 0);
reflectInteger(HTMLVideoElement, "height", 0, "height", 0);
reflectTokens(HTMLAnchorElement, "relList", "rel");
reflectURL(HTMLAreaElement, "href");

Object.defineProperties(HTMLAnchorElement.prototype, {
    text: {
    get() {
        return textOf(this);
    },
    set(value) {
        this.textContent = value;
    },
    enumerable: true, configurable: true
    },
    toString: {
    value: function toString() {
        return this.href;
    },
    writable: true, enumerable: true, configurable: true
    }
});

/* The image of an <img> : an entry of images.js, null without a "src" */
const s_Picture = Symbol("picture");

class HTMLImageElement extends HTMLElement {
    constructor() {
    super();
    this[s_Picture] = null;
    }

    get naturalWidth() {
    const picture = this[s_Picture];

    return picture !== null && picture.state === images.READY ? picture.width : 0;
    }

    get naturalHeight() {
    const picture = this[s_Picture];

    return picture !== null && picture.state === images.READY ? picture.height : 0;
    }

    get complete() {
    const picture = this[s_Picture];

    return picture === null || picture.state !== images.LOADING;
    }

    get currentSrc() {
    const picture = this[s_Picture];

    return picture === null ? "" : picture.url;
    }

    decode() {
    return new Promise((resolve, reject) => {
        const check = () => {
            const picture = this[s_Picture];

            if (picture !== null && picture.state === images.READY) {
                resolve();
            } else if (picture === null || picture.state === images.FAILED) {
                reject(new DOMException("The image can't be decoded", "EncodingError"));
            } else {
                picture.waiting.push(check);
            }
        };

        check();
    });
    }

    [s_AttrChanged](name, oldValue, value) {
    super[s_AttrChanged](name, oldValue, value);

    if (name === "src") {
        loadPicture(this);
    } else if (name === "width" || name === "height") {
        pictureChanged(this);
    }
    }
}

/* What displays the document is told that the image of an <img> isn't the same */
function pictureChanged(element) {
    const observer = element[s_Doc][tree.symbols.s_Observer];

    if (observer !== null && observer !== undefined && observer.control !== undefined) {
    observer.control(element);
    }
}

/* Loads the image the "src" of an <img> names : "load" or "error" is fired once it's known */
function loadPicture(element) {
    const src = getAttr(element, "src");
    const url = src === null || src === "" ? null : URL.parse(src, element.baseURI);

    if (url === null || !images.available) {
    if (element[s_Picture] !== null) {
        element[s_Picture] = null;
        pictureChanged(element);
    }

    return;
    }

    const done = (entry) => {
    if (element[s_Picture] !== entry) {
        /* Another one was asked since */
        return;
    }

    pictureChanged(element);
    events.fire(element, new events.Event(entry.state === images.READY ? "load" : "error"));
};

    const picture = images.get(url.href, done);

    element[s_Picture] = picture;

    if (picture.state !== images.LOADING) {
        /* Already there : the events come later, as when it's loaded */
        queueMicrotask(() => done(picture));
    }
}

define("HTMLImageElement", ["img", "image"], HTMLImageElement);

/* {{{ <canvas> */
/* The class of nidium : what a <canvas> draws on is one of its canvases */

/* The canvas of nidium a <canvas> draws on, once a context was asked : null before */
const s_Surface = Symbol("surface"), s_Effect = Symbol("background effect");
/* Its context, and what it is ("2d", "webgl", "webgl2", "webgpu") */
const s_Context = Symbol("context");
const s_ContextType = Symbol("contextType");
/* Its surface follows its box (see autoSize), as it was when its context was made */
const s_Fitted = Symbol("fitted");

/*
    A <canvas> is a bitmap of "width" by "height" pixels, as in HTML : what is drawn has these pixels
    as units, and the bitmap is stretched to the box of the element (on a display that has two pixels
    per point, a bitmap twice as big as its box is as sharp as the rest). With the "autosize"
    attribute (of nidium, read when the first context is asked) the bitmap is the box instead : it
    has the pixels of the display, follows the size of the box, and a unit is a point.
*/
class HTMLCanvasElement extends HTMLElement {
    constructor() {
        super();
        this[s_Surface] = null;
        this[s_Context] = null;
        this[s_ContextType] = null;
        this[s_Fitted] = false;
        this[s_Effect] = null;
    }

    /*
        An addition of nidium : what is drawn behind it, in its box or around it. A BackgroundEffect (the window under
        it blurred, a shader...) or null. It shows once the element has a context
    */
    get backgroundEffect() {
        return this[s_Effect];
    }

    set backgroundEffect(effect) {
        effect = effect === undefined ? null : effect;

        if (effect !== null && !(effect instanceof BackgroundEffect)) {
            throw new TypeError("backgroundEffect is a BackgroundEffect, or null");
        }

        this[s_Effect] = effect;

        if (this[s_Surface] !== null) {
            this[s_Surface].backgroundEffect = effect;
        }
    }

    getContext(type, attributes) {
        type = String(type);

        if (type === "experimental-webgl") {
            type = "webgl";
        }

        /* WebGPU is an option of the build */
        const webgl = type === "webgl" || type === "webgl2";
        const known = type === "2d" || webgl || (type === "webgpu" && __nidium__.gpu !== undefined);

        if (!known) {
            return null;
        }

        if (this[s_Context] !== null) {
            return this[s_ContextType] === type ? this[s_Context] : null;
        }

        const surface = new Canvas(this.width, this.height);
        const fitted = getAttr(this, "autosize") !== null;
        const asked = (typeof attributes === "object" || typeof attributes === "function") && attributes !== null;

        /*
            What the canvas of nidium takes with the attributes of the web : the size of its surface, which is
            the bitmap of the element unless it follows its box, never a size the application gives. "record"
            is the one of the application : a bitmap has a surface, so it's for a canvas that follows its box.
        */
        attributes = Object.assign({}, asked ? attributes : null,
                                   { surfaceSize: fitted ? undefined : { width: this.width, height: this.height } });

        if (webgl) {
            /*
                The context attributes of WebGL. A canvas of nidium keeps what was drawn in it ; as on the web,
                the one of the DOM is cleared once it was shown, unless it's asked not to be
            */
            attributes.preserveDrawingBuffer = asked ? !!attributes.preserveDrawingBuffer : false;
        }

        const context = surface.getContext(type, attributes);

        if (context === null || context === undefined) {
            return null;
        }

        /* What the libraries read on a context */
        Object.defineProperty(context, "canvas", { value: this, enumerable: true, configurable: true });

        if (type === "2d") {
            /* The font a context of HTML starts with */
            context.font = "10px sans-serif";
        }

        if (webgl) {
            /*
                What viewport() takes to cover it : points when it follows its box, and otherwise the pixels of
                the drawing buffer, which is the bitmap unless that is more than the GPU can draw
            */
            const proto = Object.getPrototypeOf(context);
            const native = (name, size) => {
                const getter = Object.getOwnPropertyDescriptor(proto, name)?.get;

                return getter ? getter.call(context) : Math.max(size, 1);
            };

            Object.defineProperties(context, {
                drawingBufferWidth: {
                    get: () => (this[s_Fitted] ? Math.round(surface.layoutWidth || surface.width || 0)
                                               : native("drawingBufferWidth", this.width)),
                    enumerable: true, configurable: true
                },
                drawingBufferHeight: {
                    get: () => (this[s_Fitted] ? Math.round(surface.layoutHeight || surface.height || 0)
                                               : native("drawingBufferHeight", this.height)),
                    enumerable: true, configurable: true
                }
            });
        }

        if (fitted) {
            /* The box got another size : what was drawn has to be drawn again */
            surface.addEventListener("resize", () => {
                events.fire(this, new events.Event("resize"));
            });
        }

        if (type === "2d") {
            /* The GPU was lost : what was drawn is, and the bitmap is another one already */
            surface.addEventListener("contextrestored", () => {
                events.fire(this, new events.Event("contextlost"));
                events.fire(this, new events.Event("contextrestored"));
            });
        }

        if (webgl) {
            /*
                A context that is lost (WEBGL_lose_context) : the canvas of nidium is told, and waits
                for its listeners to say if it can be restored, which the ones of the element do
            */
            const { WebGLContextEvent } = uievents.interfaces;

            surface.addEventListener("webglcontextlost", (lost) => {
                if (!events.fire(this, new WebGLContextEvent("webglcontextlost", { cancelable: true }))) {
                    lost.preventDefault();
                }
            });
            surface.addEventListener("webglcontextrestored", () => {
                events.fire(this, new WebGLContextEvent("webglcontextrestored"));
            });
        }

        surface.backgroundEffect = this[s_Effect];
        this[s_Surface] = surface;
        this[s_Context] = context;
        this[s_ContextType] = type;
        this[s_Fitted] = fitted;
        controlChanged(this);

        return context;
    }

    /*
        What the bitmap has, as a PNG in a data: URL : the type every canvas has, which is what any other
        type gives too, as HTML says. A WebGL canvas gives its drawing buffer, which is empty after a
        frame unless it's preserved ; a WebGPU one has nothing to read ("data:,").
    */
    toDataURL() {
        const width = this.width, height = this.height;

        if (!(width > 0 && height > 0)) {
            return "data:,";
        }

        let surface = this[s_Surface];

        if (surface === null) {
            /* Nothing was drawn : a picture of this size with nothing in it */
            surface = new Canvas(width, height);
            surface.getContext("2d", { surfaceSize: { width, height } });
        }

        return surface.toDataURL();
    }

    [s_AttrChanged](name, oldValue, value) {
        super[s_AttrChanged](name, oldValue, value);

        if (name !== "width" && name !== "height") {
            return;
        }

        const surface = this[s_Surface];

        if (surface !== null && !this[s_Fitted]) {
            /* Another bitmap, empty, even when it has the same size */
            const width = this.width, height = this.height;

            surface.setSurfaceSize(width, height);

            if (this[s_ContextType] === "webgpu") {
                /* The context has other textures, of this size : nothing to clear */
            } else if (this[s_ContextType] === "2d") {
                const context = this[s_Context];

                context.setTransform(1, 0, 0, 1, 0, 0);
                context.clearRect(0, 0, Math.max(width, 1), Math.max(height, 1));
            }
            /*
                WebGL : a size that changed gives the context another drawing buffer, cleared
                (Canvas3DContext::createFBO()) ; the same size changes nothing, unlike a 2D canvas. Nothing of
                the state of the context changes either : the viewport is the one the application gave.
            */
        }

        controlChanged(this);
    }
}

define("HTMLCanvasElement", ["canvas"], HTMLCanvasElement);

reflectInteger(HTMLCanvasElement, "width", 300, "width", 0);
reflectInteger(HTMLCanvasElement, "height", 150, "height", 0);
reflectBoolean(HTMLCanvasElement, "autoSize");

/* What a context of nidium is given for an element : its canvas or its image, undefined when it has none yet */
function nativeSource(source) {
    if (source instanceof HTMLCanvasElement) {
        return source[s_Surface] === null ? undefined : source[s_Surface];
    }

    if (source instanceof HTMLImageElement) {
        const picture = source[s_Picture];

        return picture !== null && picture.state === images.READY ? picture.image : undefined;
    }

    if (source instanceof HTMLVideoElement) {
        /* The picture where it is */
        return media.sourceOf(source);
    }

    return source;
}

/* The contexts of nidium take the elements where they take a canvas or an image */
function wrapSources(cls, names) {
    if (typeof cls != "function") {
        return;
    }

    for (const [name, where] of names) {
        const native = cls.prototype[name];

        if (typeof native != "function") {
            continue;
        }

        cls.prototype[name] = { [name](...args) {
            /* The form that has a source where it's expected : first, or last at one of these places */
            const index = where === 0 ? 0 : args.length - 1;

            if (index >= 0 && index < args.length && typeof args[index] == "object" && args[index] !== null
                && (where === 0 || where === index || (Array.isArray(where) && where.includes(index)))) {
                let source = nativeSource(args[index]);

                if (source === undefined && args[index] instanceof HTMLCanvasElement && name.startsWith("tex")) {
                    /* A canvas nothing was drawn in is a transparent picture, which a texture can be made of */
                    const width = args[index].width, height = args[index].height;

                    source = { data: new Uint8ClampedArray(width * height * 4), width, height };
                }

                if (source === undefined && cls === globalThis.WebGL2RenderingContext
                    && this.getParameter(this.PIXEL_UNPACK_BUFFER_BINDING) !== null) {
                    /* WebGL 2 : a picture while a buffer is bound for the pixels is an error, which the context makes */
                    source = { data: new Uint8ClampedArray(4), width: 1, height: 1 };
                }

                if (source === undefined) {
                    /* Nothing to draw yet */
                    return name === "createPattern" ? null : undefined;
                }

                args[index] = source;
            }

            return native.apply(this, args);
        } }[name];
    }
}

/*
    The fonts the names of CSS are for the 2D context, which has one font and no list : the ones of macOS, and
    elsewhere the generic names, which fontconfig knows
*/
const contextFonts = ["mac", "osx", "darwin", "ios"].includes(`${OS.platform}`.toLowerCase()) ? {
    "serif": "Times New Roman", "monospace": "Menlo", "ui-monospace": "Menlo", "cursive": "Apple Chancery",
    "fantasy": "Papyrus", "sans-serif": "Helvetica Neue", "system-ui": "Helvetica Neue",
    "ui-sans-serif": "Helvetica Neue", "-apple-system": "Helvetica Neue", "ui-serif": "Times New Roman",
    "ui-rounded": "Helvetica Neue"
} : {
    "ui-monospace": "monospace", "ui-serif": "serif", "ui-rounded": "sans-serif", "system-ui": "sans-serif",
    "ui-sans-serif": "sans-serif", "-apple-system": "sans-serif"
};

/* What a "font" of CSS says, as nidium reads it : null for what isn't one. Asked once per text. */
const contextFontTexts = new Map();

function fontOf(value) {
    let font = contextFontTexts.get(value);

    if (font !== undefined) {
        return font;
    }

    const text = `font: ${value}`;

    font = null;

    if (!value.includes(";") && DisplayTree.declared(text, "font-size") !== "") {
        font = {};

        for (const name of ["font-size", "font-family", "font-weight", "font-style"]) {
            font[name] = DisplayTree.declared(text, name);
        }
    }

    if (contextFontTexts.size >= 256) {
        contextFontTexts.clear();
    }

    contextFontTexts.set(value, font);

    return font;
}

/* The size of a font of CSS in pixels : undefined for what isn't known without an element */
function fontPixels(size) {
    const match = /^([0-9.]+)(px|pt|pc|in|cm|mm|q|em|rem)?$/i.exec(size);
    const factors = { px: 1, pt: 4 / 3, pc: 16, in: 96, cm: 96 / 2.54, mm: 96 / 25.4, q: 96 / 101.6, em: 16, rem: 16 };

    if (match === null || (match[2] === undefined && Number(match[1]) !== 0)) {
        return undefined;
    }

    return Number(match[1]) * factors[(match[2] || "px").toLowerCase()];
}

/*
    What the 2D context of HTML has and the one of nidium doesn't : "font" (a font of CSS : its size,
    its first family, bold and italic), resetTransform() and ellipse().
*/
function completeContext2D(cls) {
    if (typeof cls != "function") {
        return;
    }

    const proto = cls.prototype;

    if (!("font" in proto)) {
        Object.defineProperty(proto, "font", {
            get() {
                /* What it was set to : nidium keeps it with the state of the context */
                return this.fontText || "10px sans-serif";
            },
            set(value) {
                value = String(value);

                const font = fontOf(value);

                if (font === null) {
                    /* Not a font : it stays what it was */
                    return;
                }

                const size = fontPixels(font["font-size"]);
                const first = /^\s*(?:"([^"]*)"|'([^']*)'|([^,]*))/.exec(font["font-family"]);
                const family = (first[1] || first[2] || first[3] || "").trim();
                const weight = font["font-weight"];
                const bold = weight === "bold" || weight === "bolder" || Number(weight) >= 600;

                if (size === undefined || family === "") {
                    return;
                }

                this.fontSize = size;
                this.fontFamily = contextFonts[family.toLowerCase()] || family;
                this.fontStyle = `${bold ? "bold" : ""} ${font["font-style"] === "normal" ? "" : "italic"}`;
                this.fontText = value;
            },
            enumerable: true, configurable: true
        });
    }

    if (proto.resetTransform === undefined) {
        proto.resetTransform = function resetTransform() {
            this.setTransform(1, 0, 0, 1, 0, 0);
        };
    }

    if (proto.ellipse === undefined) {
        /* A circle of radius 1, scaled : the points of a path have the transform of the time they are added */
        proto.ellipse = function ellipse(x, y, radiusX, radiusY, rotation, start, end, counterclockwise = false) {
            if (!(radiusX >= 0) || !(radiusY >= 0)) {
                throw new DOMException("The radius of an ellipse can't be negative", "IndexSizeError");
            }

            this.save();
            this.translate(x, y);
            this.rotate(rotation);
            this.scale(radiusX, radiusY);
            this.arc(0, 0, 1, start, end, counterclockwise);
            this.restore();
        };
    }
}

completeContext2D(globalThis.CanvasRenderingContext2D);
wrapSources(globalThis.CanvasRenderingContext2D, [["drawImage", 0], ["createPattern", 0]]);
wrapSources(globalThis.WebGLRenderingContext, [["texImage2D", 5], ["texSubImage2D", 6]]);
/* WebGL 2 : also the forms that take a part of the picture, of a size that is given */
wrapSources(globalThis.WebGL2RenderingContext, [["texImage2D", [5, 8]], ["texSubImage2D", [6, 8]],
                                                ["texImage3D", 9], ["texSubImage3D", 10]]);

/* WebGPU : the picture is a member of the first argument */
if (typeof globalThis.GPUQueue == "function") {
    const native = GPUQueue.prototype.copyExternalImageToTexture;

    GPUQueue.prototype.copyExternalImageToTexture = { copyExternalImageToTexture(source, ...rest) {
        if (typeof source == "object" && source !== null && typeof source.source == "object" && source.source !== null) {
            const picture = nativeSource(source.source);

            if (picture === undefined) {
                throw new DOMException("GPUQueue.copyExternalImageToTexture: the source has no picture yet",
                                       "InvalidStateError");
            }

            if (picture !== source.source) {
                source = { source: picture, origin: source.origin, flipY: source.flipY };
            }
        }

        return native.call(this, source, ...rest);
    } }.copyExternalImageToTexture;
}
/* }}} */

reflectString(HTMLImageElement, "alt");
reflectString(HTMLImageElement, "srcset");
reflectString(HTMLImageElement, "sizes");
reflectString(HTMLImageElement, "crossOrigin");
reflectString(HTMLImageElement, "useMap");
reflectString(HTMLImageElement, "name");
reflectString(HTMLImageElement, "loading");
reflectString(HTMLImageElement, "decoding");
reflectBoolean(HTMLImageElement, "isMap");
reflectURL(HTMLImageElement, "src");
reflectInteger(HTMLImageElement, "width", 0, "width", 0);
reflectInteger(HTMLImageElement, "height", 0, "height", 0);

/*
    Without the attribute, the size of the image : what an <img> that isn't displayed has, and what tells the size
    of a picture to who draws it elsewhere (a texture of three.js). Not the size of its box.
*/
for (const [property, natural] of [["width", "naturalWidth"], ["height", "naturalHeight"]]) {
    const reflected = Object.getOwnPropertyDescriptor(HTMLImageElement.prototype, property);

    Object.defineProperty(HTMLImageElement.prototype, property, {
        get() {
            return getAttr(this, property) !== null ? reflected.get.call(this) : this[natural];
        },
        set: reflected.set, enumerable: true, configurable: true
    });
}
/* }}} */

/* {{{ Scripts, styles, title, template */
const HTMLScriptElement = define("HTMLScriptElement", ["script"]);

reflectString(HTMLScriptElement, "type");
reflectString(HTMLScriptElement, "charset");
reflectString(HTMLScriptElement, "crossOrigin");
reflectString(HTMLScriptElement, "integrity");
reflectString(HTMLScriptElement, "event");
reflectString(HTMLScriptElement, "htmlFor", "for");
reflectBoolean(HTMLScriptElement, "defer");
reflectBoolean(HTMLScriptElement, "async");
reflectBoolean(HTMLScriptElement, "noModule");
reflectURL(HTMLScriptElement, "src");

function textProperty(cls) {
    Object.defineProperty(cls.prototype, "text", {
        get() {
            let text = "";

            for (let child = this[s_First]; child !== null; child = child[s_Next]) {
                if (child[s_NodeType] === 3) {
                    text += child.data;
                }
            }

            return text;
        },
        set(value) {
            this.textContent = value;
        },
        enumerable: true, configurable: true
    });
}

textProperty(HTMLScriptElement);

const HTMLStyleElement = define("HTMLStyleElement", ["style"]);

reflectString(HTMLStyleElement, "media");
reflectString(HTMLStyleElement, "type");

const HTMLTitleElement = define("HTMLTitleElement", ["title"]);

textProperty(HTMLTitleElement);

const s_Content = Symbol("content");

class HTMLTemplateElement extends HTMLElement {
    constructor() {
        super();
        this[s_Content] = null;
    }

    /* What a template contains isn't its children : a fragment of its own */
    get content() {
        let content = this[s_Content];

        if (content === null) {
            content = this[s_Content] = createFragment(this[s_Doc][s_TemplateDocument]());
            content[s_Host] = this;
        }

        return content;
    }

    /* The content follows its template in the document of the templates of the new one */
    [s_Adopted]() {
        const content = this[s_Content];

        if (content !== null) {
            const doc = this[s_Doc][s_TemplateDocument]();

            if (content[s_Doc] !== doc) {
                setDocument(content, doc);
            }
        }
    }

    [s_Cloned](copy, deep) {
        if (deep && this[s_Content] !== null) {
            const content = copy.content;

            for (let child = this[s_Content][s_First]; child !== null; child = child[s_Next]) {
                link(clone(child, copy[s_Doc], true), content, null);
            }

            content[s_ChildVersion]++;
        }
    }
}

define("HTMLTemplateElement", ["template"], HTMLTemplateElement);
/* }}} */

/* {{{ Form controls */
/*
    The state a control has apart from its attributes : the value the user (or
    a script) gave it. Showing and editing it comes with the forms.
*/
const s_Value = Symbol("value");
const s_Checked = Symbol("checked");
const s_Dirty = Symbol("dirtyChecked");
const s_Selected = Symbol("selected");
const s_Indeterminate = Symbol("indeterminate");
const s_Before = Symbol("beforeActivation");

const { s_Activation, s_PreActivation, s_CanceledActivation } = events.symbols;

function formOwner(element) {
    const id = getAttr(element, "form");

    if (id !== null) {
        const form = isConnected(element) ? element[s_Doc].getElementById(id) : null;

        return form !== null && form[s_Local] === "form" ? form : null;
    }

    for (let parent = element[s_Parent]; parent !== null; parent = parent[s_Parent]) {
        if (parent[s_NodeType] === ELEMENT_NODE && parent[s_Local] === "form" && parent[s_NS] === HTML_NS) {
            return parent;
        }
    }

    return null;
}

function labelsOf(element) {
    return liveList(tree.NodeList, treeVersion, (items) => {
        const root = tree.internals.rootOf(element);

        for (let node = root; node !== null; node = following(node, root)) {
            if (node[s_NodeType] === ELEMENT_NODE && node[s_Local] === "label" && node.control === element) {
                items.push(node);
            }
        }
    });
}

/* What every control has */
function control(cls) {
    reflectString(cls, "name");
    reflectBoolean(cls, "disabled");

    Object.defineProperties(cls.prototype, {
        form: {
            get() {
                return formOwner(this);
            },
            enumerable: true, configurable: true
        },
        labels: {
            get() {
                return labelsOf(this);
            },
            enumerable: true, configurable: true
        },
        willValidate: {
            get() {
                return !this.disabled;
            },
            enumerable: true, configurable: true
        },
        validationMessage: {
            get() {
                return "";
            },
            enumerable: true, configurable: true
        },
        checkValidity: {
            value: function checkValidity() {
                return true;
            },
            writable: true, enumerable: true, configurable: true
        },
        reportValidity: {
            value: function reportValidity() {
                return true;
            },
            writable: true, enumerable: true, configurable: true
        },
        setCustomValidity: {
            value: function setCustomValidity(message) {},
            writable: true, enumerable: true, configurable: true
        }
    });
}

/* {{{ The selection of a text control */
/* {start, end, direction} in the value : undefined until something asks, the caret is then at the end */
const s_Selection = Symbol("selection");

/* The value of a control, whatever a script defined on the element (React wraps the property) */
function rawValue(element) {
    return (element[s_Local] === "textarea" ? textAreaValue : inputValue).call(element);
}

/* True for the controls that have a text to select */
function hasSelection(element) {
    return element[s_Local] === "textarea" || focusing.textTypes.has(element.type);
}

function selectionOf(element) {
    const length = rawValue(element).length;
    let selection = element[s_Selection];

    if (selection === undefined) {
        selection = element[s_Selection] = { start: length, end: length, direction: "none" };
    } else if (selection.end > length) {
        selection.end = length;
        selection.start = Math.min(selection.start, length);
    }

    return selection;
}

function setSelection(element, start, end, direction = "none") {
    const selection = selectionOf(element);
    const length = rawValue(element).length;

    end = Math.min(end, length);
    start = Math.min(start, end);

    if (direction !== "forward" && direction !== "backward") {
        direction = "none";
    }

    if (selection.start !== start || selection.end !== end || selection.direction !== direction) {
        selection.start = start;
        selection.end = end;
        selection.direction = direction;

        controlChanged(element);
    }
}

/* What the user typed : the value and where the caret is, without the events (see editing.js) */
function setText(element, value, start, end, direction = "none") {
    element[s_Value] = value;
    element[s_Selection] = { start: Math.min(start, end, value.length), end: Math.min(end, value.length), direction };

    controlChanged(element);
}

function toOffset(value) {
    value = Number(value);

    return Number.isNaN(value) || value < 0 ? 0 : (value > 0xFFFFFFFF ? 0xFFFFFFFF : Math.floor(value));
}

function needSelection(element) {
    if (!hasSelection(element)) {
        throw new DOMException("This control has no text to select", "InvalidStateError");
    }
}

/*
    Not of the web : how parts of the text of a field look, a list of {start, end, bold, italic,
    underline, strike, color, background, size} (offsets in the value, the later ones win). It's
    what a rich text editor needs of a field that stays a plain one : the value, the selection
    and what edits them don't know them, and who gives them moves them when the value changes.
*/
const s_Formats = Symbol("formats");

function formatsOf(list) {
    if (list === null || list === undefined) {
        return null;
    }

    const formats = [];

    for (const item of list) {
        const start = Math.max(Math.trunc(Number(item.start)) || 0, 0);
        const end = Math.trunc(Number(item.end)) || 0;

        if (end <= start) {
            continue;
        }

        const format = { start, end };

        for (const name of ["bold", "italic", "underline", "strike"]) {
            if (item[name] !== undefined && item[name] !== null) {
                format[name] = Boolean(item[name]);
            }
        }

        for (const name of ["color", "background"]) {
            if (item[name] !== undefined && item[name] !== null) {
                format[name] = `${item[name]}`;
            }
        }

        if (Number(item.size) > 0) {
            format.size = Number(item.size);
        }

        formats.push(Object.freeze(format));
    }

    /* Stable : the ones that start at the same place stay in their order */
    formats.sort((a, b) => a.start - b.start);

    return formats.length === 0 ? null : Object.freeze(formats);
}

function textControl(cls) {
    Object.defineProperties(cls.prototype, {
        textFormats: {
            get() {
                const formats = this[s_Formats];

                return formats === undefined || formats === null ? [] : formats;
            },
            set(value) {
                if (value !== null && value !== undefined && typeof value[Symbol.iterator] != "function") {
                    throw new TypeError("textFormats is a list of formats");
                }

                this[s_Formats] = formatsOf(value);
                controlChanged(this);
            },
            enumerable: true, configurable: true
        },
        selectionStart: {
            get() {
                return hasSelection(this) ? selectionOf(this).start : null;
            },
            set(value) {
                needSelection(this);

                const selection = selectionOf(this);
                const start = toOffset(value);

                setSelection(this, start, Math.max(selection.end, start), selection.direction);
            },
            enumerable: true, configurable: true
        },
        selectionEnd: {
            get() {
                return hasSelection(this) ? selectionOf(this).end : null;
            },
            set(value) {
                needSelection(this);

                const selection = selectionOf(this);

                setSelection(this, selection.start, toOffset(value), selection.direction);
            },
            enumerable: true, configurable: true
        },
        selectionDirection: {
            get() {
                return hasSelection(this) ? selectionOf(this).direction : null;
            },
            set(value) {
                needSelection(this);

                const selection = selectionOf(this);

                setSelection(this, selection.start, selection.end, `${value}`);
            },
            enumerable: true, configurable: true
        },
        setSelectionRange: {
            value: function setSelectionRange(start, end, direction = "none") {
                needSelection(this);
                setSelection(this, toOffset(start), toOffset(end), `${direction}`);
            },
            writable: true, enumerable: true, configurable: true
        },
        select: {
            value: function select() {
                if (hasSelection(this)) {
                    setSelection(this, 0, 0xFFFFFFFF);
                }
            },
            writable: true, enumerable: true, configurable: true
        },
        setRangeText: {
            value: function setRangeText(replacement, start = undefined, end = undefined, mode = "preserve") {
                needSelection(this);

                const selection = selectionOf(this);
                const value = rawValue(this);

                replacement = `${replacement}`;

                if (arguments.length < 2) {
                    start = selection.start;
                    end = selection.end;
                } else {
                    start = toOffset(start);
                    end = toOffset(end);
                }

                if (start > end) {
                    throw new DOMException("The start of the range is after its end", "IndexSizeError");
                }

                start = Math.min(start, value.length);
                end = Math.min(end, value.length);

                const after = start + replacement.length;
                let from = selection.start, to = selection.end;

                switch (`${mode}`) {
                    case "select":
                        from = start;
                        to = after;
                        break;
                    case "start":
                        from = to = start;
                        break;
                    case "end":
                        from = to = after;
                        break;
                    default: {
                        /* What was selected stays so, where it is now */
                        const delta = replacement.length - (end - start);

                        from = from > end ? from + delta : Math.min(from, start);
                        to = to > end ? to + delta : (to > start ? after : to);
                    }
                }

                setText(this, value.slice(0, start) + replacement + value.slice(end), from, to, selection.direction);
            },
            writable: true, enumerable: true, configurable: true
        }
    });
}
/* }}} */

const inputTypes = ["hidden", "text", "search", "tel", "url", "email", "password", "date", "month", "week", "time",
                    "datetime-local", "number", "range", "color", "checkbox", "radio", "file", "submit", "image",
                    "reset", "button"];

class HTMLInputElement extends HTMLElement {
    constructor() {
        super();

        /* null : the value is the one of the attribute */
        this[s_Value] = null;
        this[s_Checked] = false;
        this[s_Dirty] = false;
        this[s_Indeterminate] = false;
        this[s_Before] = null;
    }

    get value() {
        const value = this[s_Value];

        if (value !== null) {
            return value;
        }

        const attribute = getAttr(this, "value");
        const type = this.type;

        if (attribute === null) {
            return type == "checkbox" || type == "radio" ? "on" : "";
        }

        return attribute;
    }

    set value(value) {
        value = value === null ? "" : `${value}`;

        switch (this.type) {
            case "hidden": case "submit": case "image": case "reset": case "button": case "checkbox": case "radio":
                /* These have no value of their own */
                setAttr(this, "value", value);
                break;
            case "file":
                if (value !== "") {
                    throw new DOMException("The value of a file input can only be emptied", "InvalidStateError");
                }
                break;
            default: {
                const old = this.value;

                this[s_Value] = value.replace(/[\r\n]/g, "");

                if (old !== this[s_Value]) {
                    /* The caret goes after the new text */
                    this[s_Selection] = undefined;
                }

                controlChanged(this);
            }
        }
    }

    get defaultValue() {
        const value = getAttr(this, "value");

        return value === null ? "" : value;
    }

    set defaultValue(value) {
        setAttr(this, "value", `${value}`);
    }

    get checked() {
        return this[s_Checked];
    }

    set checked(value) {
        value = Boolean(value);

        this[s_Dirty] = true;

        if (this[s_Checked] !== value) {
            this[s_Checked] = value;

            if (value) {
                uncheckOthers(this);
            }

            controlChanged(this);
        }
    }

    get indeterminate() {
        return this[s_Indeterminate];
    }

    set indeterminate(value) {
        this[s_Indeterminate] = Boolean(value);
        controlChanged(this);
    }

    get valueAsNumber() {
        const type = this.type;

        return type == "number" || type == "range" ? (this.value === "" ? NaN : Number(this.value)) : NaN;
    }

    set valueAsNumber(value) {
        this.value = Number.isNaN(value) ? "" : String(value);
    }

    get list() {
        return null;
    }

    get files() {
        return null;
    }

    [s_AttrChanged](name, oldValue, value) {
        super[s_AttrChanged](name, oldValue, value);

        if (name === "checked" && !this[s_Dirty]) {
            this[s_Checked] = value !== null;

            if (value !== null) {
                uncheckOthers(this);
            }

            controlChanged(this);
        } else if (name === "value" || name === "type") {
            controlChanged(this);
        }
    }

    [s_Cloned](copy) {
        copy[s_Value] = this[s_Value];
        copy[s_Checked] = this[s_Checked];
        copy[s_Dirty] = this[s_Dirty];
    }

    /*
        A click checks a checkbox before its listeners run (they read the
        new state), and it's put back if one of them cancels the click
    */
    [s_PreActivation](event) {
        const type = this.type;

        if (type == "checkbox") {
            this[s_Before] = { checked: this[s_Checked], indeterminate: this[s_Indeterminate], other: null };
            this[s_Checked] = !this[s_Checked];
            this[s_Indeterminate] = false;
        } else if (type == "radio") {
            this[s_Before] = { checked: this[s_Checked], indeterminate: false, other: checkedOfGroup(this) };
            this[s_Checked] = true;
            uncheckOthers(this);
        } else {
            return;
        }

        this[s_Dirty] = true;
        controlChanged(this);
    }

    [s_CanceledActivation](event) {
        const before = this[s_Before];

        if (before === null) {
            return;
        }

        this[s_Before] = null;
        this[s_Checked] = before.checked;
        this[s_Indeterminate] = before.indeterminate;

        if (before.other !== null && before.other !== this) {
            before.other[s_Checked] = true;
            controlChanged(before.other);
        }

        controlChanged(this);
    }

    [s_Activation](event) {
        const type = this.type;

        if (this[s_Before] !== null) {
            this[s_Before] = null;

            if (isConnected(this)) {
                events.fire(this, new events.Event("input", { bubbles: true, composed: true }));
                events.fire(this, new events.Event("change", { bubbles: true }));
            }

            return;
        }

        if (this.disabled) {
            return;
        }

        const form = formOwner(this);

        if (form !== null && (type == "submit" || type == "image")) {
            form.requestSubmit(this);
        } else if (form !== null && type == "reset") {
            form.reset();
        }
    }
}

/* The radio button of the group of |input| that is checked */
function checkedOfGroup(input) {
    const name = getAttr(input, "name");

    if (input[s_Checked] || name === null || name === "") {
        return input[s_Checked] ? input : null;
    }

    const form = formOwner(input);
    const root = tree.internals.rootOf(input);

    for (let node = root; node !== null; node = following(node, root)) {
        if (node[s_NodeType] === ELEMENT_NODE && node[s_Local] === "input" && node[s_Checked] === true
            && node.type == "radio" && getAttr(node, "name") === name && formOwner(node) === form) {
            return node;
        }
    }

    return null;
}

/* A radio button that is checked unchecks the ones of its group */
function uncheckOthers(input) {
    if (input.type != "radio") {
        return;
    }

    const name = getAttr(input, "name");

    if (name === null || name === "") {
        return;
    }

    const form = formOwner(input);
    const root = tree.internals.rootOf(input);

    for (let node = root; node !== null; node = following(node, root)) {
        if (node !== input && node[s_NodeType] === ELEMENT_NODE && node[s_Local] === "input"
            && node[s_Checked] === true && node.type == "radio" && getAttr(node, "name") === name
            && formOwner(node) === form) {
            node[s_Checked] = false;
            controlChanged(node);
        }
    }
}

/* What displays the controls is told by the observer of the document */
function controlChanged(element) {
    const observer = element[s_Doc][tree.symbols.s_Observer];

    if (observer !== null && observer.control !== undefined) {
        observer.control(element);
    }
}

const inputValue = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "value").get;

define("HTMLInputElement", ["input"], HTMLInputElement);
control(HTMLInputElement);
reflectEnumerated(HTMLInputElement, "type", "type", inputTypes, "text");
reflectString(HTMLInputElement, "placeholder");
reflectString(HTMLInputElement, "accept");
reflectString(HTMLInputElement, "alt");
reflectString(HTMLInputElement, "autocomplete");
reflectString(HTMLInputElement, "min");
reflectString(HTMLInputElement, "max");
reflectString(HTMLInputElement, "step");
reflectString(HTMLInputElement, "pattern");
reflectString(HTMLInputElement, "dirName");
reflectString(HTMLInputElement, "inputMode");
reflectBoolean(HTMLInputElement, "defaultChecked", "checked");
reflectBoolean(HTMLInputElement, "readOnly");
reflectBoolean(HTMLInputElement, "required");
reflectBoolean(HTMLInputElement, "multiple");
reflectInteger(HTMLInputElement, "maxLength", -1, "maxlength", 0);
reflectInteger(HTMLInputElement, "minLength", -1, "minlength", 0);
reflectInteger(HTMLInputElement, "size", 20, "size", 1);
reflectURL(HTMLInputElement, "src");

textControl(HTMLInputElement);

class HTMLTextAreaElement extends HTMLElement {
    constructor() {
        super();
        this[s_Value] = null;
    }

    get value() {
        const value = this[s_Value];

        return value !== null ? value : textOf(this);
    }

    set value(value) {
        const old = this.value;

        this[s_Value] = (value === null ? "" : `${value}`).replace(/\r\n?/g, "\n");

        if (old !== this[s_Value]) {
            this[s_Selection] = undefined;
        }

        controlChanged(this);
    }

    get defaultValue() {
        return textOf(this);
    }

    set defaultValue(value) {
        this.textContent = value;
    }

    get textLength() {
        return this.value.length;
    }

    get type() {
        return "textarea";
    }

    [s_ChildrenChanged]() {
        if (this[s_Value] === null) {
            controlChanged(this);
        }
    }

    [s_Cloned](copy) {
        copy[s_Value] = this[s_Value];
    }
}

const textAreaValue = Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype, "value").get;

define("HTMLTextAreaElement", ["textarea"], HTMLTextAreaElement);
control(HTMLTextAreaElement);
reflectString(HTMLTextAreaElement, "placeholder");
reflectString(HTMLTextAreaElement, "autocomplete");
reflectString(HTMLTextAreaElement, "wrap");
reflectString(HTMLTextAreaElement, "dirName");
reflectBoolean(HTMLTextAreaElement, "readOnly");
reflectBoolean(HTMLTextAreaElement, "required");
reflectInteger(HTMLTextAreaElement, "rows", 2, "rows", 1);
reflectInteger(HTMLTextAreaElement, "cols", 20, "cols", 1);
reflectInteger(HTMLTextAreaElement, "maxLength", -1, "maxlength", 0);
reflectInteger(HTMLTextAreaElement, "minLength", -1, "minlength", 0);

textControl(HTMLTextAreaElement);

const HTMLButtonElement = define("HTMLButtonElement", ["button"]);

control(HTMLButtonElement);
reflectString(HTMLButtonElement, "value");
reflectEnumerated(HTMLButtonElement, "type", "type", ["submit", "reset", "button"], "submit");

/* A click on a button of a form submits or resets it */
HTMLButtonElement.prototype[s_Activation] = function(event) {
    const form = this.disabled ? null : formOwner(this);

    if (form === null) {
        return;
    }

    switch (this.type) {
        case "submit":
            form.requestSubmit(this);
            break;
        case "reset":
            form.reset();
            break;
    }
};

class HTMLOptionElement extends HTMLElement {
    constructor() {
        super();

        /* null : selected when it has the attribute */
        this[s_Selected] = null;
    }

    get value() {
        const value = getAttr(this, "value");

        return value !== null ? value : this.text;
    }

    set value(value) {
        setAttr(this, "value", `${value}`);
    }

    get text() {
        return textOf(this).replace(/[\t\n\f\r ]+/g, " ").replace(/^ | $/g, "");
    }

    set text(value) {
        this.textContent = value;
    }

    get label() {
        const value = getAttr(this, "label");

        return value !== null ? value : this.text;
    }

    set label(value) {
        setAttr(this, "label", `${value}`);
    }

    get selected() {
        const select = selectOf(this);

        /* A list with one choice has one option selected, and only one */
        if (select !== null && !select.multiple) {
            return selectedOption(select) === this;
        }

        return this[s_Selected] !== null ? this[s_Selected] : getAttr(this, "selected") !== null;
    }

    set selected(value) {
        value = Boolean(value);

        this[s_Selected] = value;
        choices++;

        const select = selectOf(this);

        if (select !== null) {
            if (value && !select.multiple) {
                for (const option of optionsOf(select)) {
                    if (option !== this) {
                        option[s_Selected] = false;
                        choices++;
                    }
                }
            }

            controlChanged(select);
        }
    }

    get index() {
        const select = selectOf(this);

        return select === null ? 0 : Math.max(0, optionsOf(select).indexOf(this));
    }

    get form() {
        const select = selectOf(this);

        return select === null ? null : formOwner(select);
    }

    [s_AttrChanged](name, oldValue, value) {
        super[s_AttrChanged](name, oldValue, value);
        choices++;
    }

    [s_Cloned](copy) {
        copy[s_Selected] = this[s_Selected];
        choices++;
    }
}

define("HTMLOptionElement", ["option"], HTMLOptionElement);
reflectBoolean(HTMLOptionElement, "disabled");
reflectBoolean(HTMLOptionElement, "defaultSelected", "selected");

function selectOf(option) {
    let parent = option[s_Parent];

    if (parent !== null && parent[s_NodeType] === ELEMENT_NODE && parent[s_Local] === "optgroup") {
        parent = parent[s_Parent];
    }

    return parent !== null && parent[s_NodeType] === ELEMENT_NODE && parent[s_Local] === "select"
        && parent[s_NS] === HTML_NS ? parent : null;
}

function optionsOf(select) {
    const options = [];

    for (let child = select[s_First]; child !== null; child = child[s_Next]) {
        if (child[s_NodeType] !== ELEMENT_NODE || child[s_NS] !== HTML_NS) {
            continue;
        }

        if (child[s_Local] === "option") {
            options.push(child);
        } else if (child[s_Local] === "optgroup") {
            for (let option = child[s_First]; option !== null; option = option[s_Next]) {
                if (option[s_NodeType] === ELEMENT_NODE && option[s_Local] === "option") {
                    options.push(option);
                }
            }
        }
    }

    return options;
}

/* Changes each time an option is selected or not, or one of the attributes that say so */
let choices = 0;
const s_Chosen = Symbol("chosen");

/* The option a list with one choice shows */
function selectedOption(select) {
    /* Each of its options asks : it's looked for again once something of a list changed */
    const known = select[s_Chosen];

    if (known !== null && known.tree === treeVersion() && known.choices === choices) {
        return known.option;
    }

    const options = optionsOf(select);
    let selected = null;

    for (const option of options) {
        if (option[s_Selected] !== null ? option[s_Selected] : getAttr(option, "selected") !== null) {
            selected = option;
        }
    }

    /* The first one, unless the list shows several lines or a script asked for none (selectedIndex = -1) */
    if (selected === null && !select[s_None] && !select.multiple && !(parseInteger(getAttr(select, "size")) > 1)) {
        selected = options.find((option) => !option.disabled) || null;
    }

    select[s_Chosen] = { tree: treeVersion(), choices, option: selected };

    return selected;
}

const s_Options = Symbol("options");
const s_None = Symbol("noneSelected");

class HTMLSelectElement extends HTMLElement {
    constructor() {
        super();
        this[s_Options] = null;
        this[s_None] = false;
        this[s_Chosen] = null;
    }

    [s_AttrChanged](name, oldValue, value) {
        super[s_AttrChanged](name, oldValue, value);
        choices++;
    }

    get type() {
        return this.multiple ? "select-multiple" : "select-one";
    }


    get options() {
        let options = this[s_Options];

        if (options === null) {
            options = this[s_Options] = liveList(HTMLCollection, treeVersion, (items) => {
                items.push(...optionsOf(this));
            });
        }

        return options;
    }

    get length() {
        return optionsOf(this).length;
    }

    item(index) {
        const options = optionsOf(this);

        index >>>= 0;

        return index < options.length ? options[index] : null;
    }

    get selectedOptions() {
        return liveList(HTMLCollection, treeVersion, (items) => {
            for (const option of optionsOf(this)) {
                if (option.selected) {
                    items.push(option);
                }
            }
        });
    }

    get selectedIndex() {
        const options = optionsOf(this);

        return this.multiple ? options.findIndex((option) => option.selected) : options.indexOf(selectedOption(this));
    }

    set selectedIndex(index) {
        const options = optionsOf(this);

        index = index | 0;

        for (let i = 0; i < options.length; i++) {
            options[i][s_Selected] = i == index;
            choices++;
        }

        this[s_None] = index < 0 || index >= options.length;
        choices++;
        controlChanged(this);
    }

    get value() {
        const option = this.multiple ? optionsOf(this).find((one) => one.selected) : selectedOption(this);

        return option ? option.value : "";
    }

    set value(value) {
        const options = optionsOf(this);
        let found = false;

        value = `${value}`;

        for (const option of options) {
            const selected = !found && option.value === value;

            option[s_Selected] = selected;
            choices++;
            found = found || selected;
        }

        this[s_None] = !found;
        choices++;
        controlChanged(this);
    }

    add(element, before = null) {
        need(arguments.length, 1, "HTMLSelectElement.add");

        if (typeof before == "number") {
            before = this.item(before);
        }

        (before !== null ? before[s_Parent] : this).insertBefore(element, before);
    }

    remove(index = undefined) {
        if (arguments.length == 0) {
            Element.prototype.remove.call(this);
            return;
        }

        const option = this.item(index);

        if (option !== null) {
            option.remove();
        }
    }

    /* Options that come or go make the list choose again */
    [s_ChildrenChanged]() {
        this[s_None] = false;
        choices++;
        controlChanged(this);
    }
}

define("HTMLSelectElement", ["select"], HTMLSelectElement);
control(HTMLSelectElement);
reflectBoolean(HTMLSelectElement, "multiple");
reflectBoolean(HTMLSelectElement, "required");
reflectInteger(HTMLSelectElement, "size", 0, "size", 0);

class HTMLLabelElement extends HTMLElement {
    get control() {
        const id = getAttr(this, "for");

        if (id !== null) {
            const target = isConnected(this) ? this[s_Doc].getElementById(id) : null;

            return target !== null && labelable.has(target[s_Local]) ? target : null;
        }

        for (let node = this[s_First]; node !== null; node = following(node, this)) {
            if (node[s_NodeType] === ELEMENT_NODE && node[s_NS] === HTML_NS && labelable.has(node[s_Local])) {
                return node;
            }
        }

        return null;
    }

    get form() {
        const target = this.control;

        return target === null ? null : formOwner(target);
    }

    /* A click on a label is a click on what it labels */
    [s_Activation](event) {
        const target = this.control;

        if (target === null || target.disabled === true) {
            return;
        }

        const clicked = event.target;

        if (clicked !== null && clicked[s_NodeType] !== undefined && tree.internals.isInclusiveAncestor(target, clicked)) {
            return;
        }

        focusing.focus(target);
        target.click();
    }
}

const labelable = new Set(["button", "input", "meter", "output", "progress", "select", "textarea"]);

define("HTMLLabelElement", ["label"], HTMLLabelElement);
reflectString(HTMLLabelElement, "htmlFor", "for");

const listed = new Set(["button", "fieldset", "input", "object", "output", "select", "textarea"]);

class HTMLFormElement extends HTMLElement {
    get elements() {
        return liveList(HTMLCollection, treeVersion, (items) => {
            const root = tree.internals.rootOf(this);

            for (let node = root; node !== null; node = following(node, root)) {
                if (node[s_NodeType] === ELEMENT_NODE && node[s_NS] === HTML_NS && listed.has(node[s_Local])
                    && formOwner(node) === this && !(node[s_Local] === "input" && node.type == "image")) {
                    items.push(node);
                }
            }
        });
    }

    get length() {
        return this.elements.length;
    }

    /* Sent by nothing yet : the event is what the applications use */
    submit() {}

    requestSubmit(submitter = null) {
        const SubmitEvent = globalThis.SubmitEvent || events.Event;

        if (submitter !== null && submitter !== undefined) {
            if (!(submitter instanceof HTMLElement) || !["submit", "image"].includes(submitter.type)) {
                throw new TypeError("HTMLFormElement.requestSubmit: The submitter is not a submit button");
            }

            if (formOwner(submitter) !== this) {
                throw new DOMException("The submitter is not a button of this form", "NotFoundError");
            }
        } else {
            submitter = null;
        }

        /* A form that isn't in a document can't be submitted */
        if (!isConnected(this)) {
            return;
        }

        events.fire(this, new SubmitEvent("submit", { bubbles: true, cancelable: true, submitter }));
    }

    reset() {
        const event = new events.Event("reset", { bubbles: true, cancelable: true });

        if (!events.dispatch(this, event)) {
            return;
        }

        for (const element of this.elements) {
            switch (element[s_Local]) {
                case "input":
                    element[s_Value] = null;
                    element[s_Dirty] = false;
                    element[s_Checked] = getAttr(element, "checked") !== null;
                    controlChanged(element);
                    break;
                case "textarea":
                    element[s_Value] = null;
                    controlChanged(element);
                    break;
                case "select":
                    for (const option of optionsOf(element)) {
                        option[s_Selected] = null;
                        choices++;
                    }
                    element[s_None] = false;
                    controlChanged(element);
                    break;
            }
        }
    }

    checkValidity() {
        return true;
    }

    reportValidity() {
        return true;
    }
}

define("HTMLFormElement", ["form"], HTMLFormElement);
reflectTokens(HTMLFormElement, "relList", "rel");
reflectString(HTMLFormElement, "name");
reflectString(HTMLFormElement, "target");
reflectString(HTMLFormElement, "acceptCharset", "accept-charset");
reflectString(HTMLFormElement, "autocomplete");
reflectBoolean(HTMLFormElement, "noValidate");
reflectURL(HTMLFormElement, "action");
reflectEnumerated(HTMLFormElement, "method", "method", ["get", "post", "dialog"], "get");
reflectEnumerated(HTMLFormElement, "enctype", "enctype",
                  ["application/x-www-form-urlencoded", "multipart/form-data", "text/plain"],
                  "application/x-www-form-urlencoded");
/* }}} */

/*
    The class of an HTML element : the one of its name, HTMLElement for the
    names a custom element can have, HTMLUnknownElement for the others
*/
function classOf(local) {
    const cls = classes.get(local);

    if (cls !== undefined) {
        return cls;
    }

    return local.includes("-") && /^[a-z]/.test(local) ? HTMLElement : interfaces.HTMLUnknownElement;
}

const symbols = { s_Value, s_Checked, s_Picture, s_Formats, s_Surface };
const internals = { rawValue, hasSelection, selectionOf, setSelection, setText, formOwner };

export { interfaces, classOf, globalEvents, symbols, internals };
