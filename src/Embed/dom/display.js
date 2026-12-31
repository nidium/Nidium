/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What displays a document : nidium does. Each node of the document has a node of a DisplayTree
    (Graphics/DisplayTree, which knows nothing of the DOM), which is told what the document is
    told : a node that comes or goes, a text, an attribute, a state. Nidium computes the styles
    (Stylo), makes the boxes and the texts, lays them out and paints them, without any script.

    What is here is what belongs to HTML and to the DOM :
    - the stylesheets of the document are given to the tree (stylesheets.js has them);
    - the events of the mouse become the ones of the DOM, with :hover and :active;
    - what the elements say of their box : scrollTop, clientWidth, getComputedStyle()...
    - and what nidium doesn't draw yet of a box, which is drawn here on a canvas given to its node
      as its box (DisplayNode.setCanvas()) : a field, a control, a <canvas>, a <video>.

    This is not the layout of CSS, only what the flexbox of Yoga can do : a flex container is
    one, a block is a column, grids, floats and tables aren't laid out.
*/

import * as tree from "./tree.js";
import * as html from "./html.js";
import * as sheets from "./stylesheets.js";
import * as selectors from "./selectors.js";
import * as events from "./events.js";
import * as uievents from "./uievents.js";
import * as focusing from "./focus.js";
import * as geometry from "./geometry.js";
import * as editing from "./editing.js";
import * as images from "./images.js";
import * as markup from "./markup.js";
import * as media from "./media.js";
import * as animations from "./animations.js";
import * as windowing from "./window.js";

/* The order of the host of Stylo (TransitionStep) */
const TRANSITION_EVENTS = ["transitionrun", "transitionstart", "transitionend", "transitioncancel"];
const ANIMATION_EVENTS = ["animationstart", "animationiteration", "animationend", "animationcancel"];

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS, s_Data, s_Attrs } = tree.symbols;
const { ELEMENT_NODE, TEXT_NODE, DOCUMENT_NODE, DOCUMENT_FRAGMENT_NODE, HTML_NS } = tree.constants;
const { getAttr, following } = tree.internals;
const { s_Value, s_Checked } = html.symbols;
const { rawValue, selectionOf } = html.internals;
const { s_Edit } = editing.symbols;
const { MouseEvent, PointerEvent, WheelEvent, Touch, TouchEvent } = uievents.interfaces;

/* How long a finger stays down for a long press (contextmenu), in ms : what Android takes */
const LONG_PRESS = 500;

const { s_Picture, s_Formats, s_Surface } = html.symbols;

const s_Box = Symbol("box");
/* What the URLs of the styles are relative to : the document that is displayed */
let baseURL = "about:blank";
/* On the surface of a <canvas> : it was given its layout */
const s_Fit = Symbol("fit");
/*
    What the canvases of the display get their context with : they are painted as a whole, so what is drawn is
    recorded and no canvas has a texture (a canvas that has its context doesn't read it)
*/
const RECORD = Object.freeze({ record: true });

/* The elements that display something else than their children. The first ones are drawn here (scriptBox()). */
const drawn = new Set(["input", "textarea", "select", "canvas", "video"]);
const leaves = new Set(["input", "textarea", "select", "img", "br", "hr", "canvas", "video", "audio", "iframe",
                        "object", "embed", "svg", "math", "progress", "meter"]);

/* {{{ Style to layout */
/* The text of an <input> that is a button, null for the others */
function buttonLabel(node) {
    const type = (getAttr(node, "type") || "text").toLowerCase();
    const value = getAttr(node, "value");

    switch (type) {
    case "submit":
        return value === null ? "Submit" : value;
    case "reset":
        return value === null ? "Reset" : value;
    case "button":
        return value === null ? "" : value;
    default:
        return null;
    }
}

/* A font that is in its URL. Null when it can't be read. */
function readFont(url) {
    try {
        return /^data:/i.test(url) ? images.dataBytes(url).buffer : null;
    } catch (e) {
        return null;
    }
}

let ruler = null;

/* The width of a text on one line */
function textWidth(text, look) {
    if (ruler === null) {
    ruler = new Paragraph();
    }

    ruler.begin(look.style, { wrap: false });
    ruler.text(text);
    ruler.layout(100000);

    return Math.ceil(ruler.maxWidth);
}

/* The content size of what has no children to give it one */
function intrinsicSize(node, look) {
    switch (node[s_Local]) {
    case "input": {
        const type = (getAttr(node, "type") || "text").toLowerCase();
        const label = buttonLabel(node);

        if (label !== null) {
            return [textWidth(label, look), look.lineHeight];
        }

        return type === "checkbox" || type === "radio" ? null : [150, look.lineHeight];
    }
    case "textarea": {
        /* Its "cols" and "rows" : characters of a monospace font, and lines */
        const cols = parseInt(getAttr(node, "cols"), 10), rows = parseInt(getAttr(node, "rows"), 10);

        return [Math.ceil((cols > 0 ? cols : 20) * look.size * 0.6) + 20, look.lineHeight * (rows > 0 ? rows : 2)];
    }
    case "select":
        return [100, look.lineHeight];
    case "img": {
        /* The size of its image, or the one its attributes give : the third value says it keeps its proportions */
        const picture = node[s_Picture];
        const ready = picture !== undefined && picture !== null && picture.state === images.READY;
        const width = parseInt(getAttr(node, "width"), 10), height = parseInt(getAttr(node, "height"), 10);
        const natural = ready ? [picture.width, picture.height] : [0, 0];

        if (width >= 0 && height >= 0) {
            return [width, height, true];
        }

        if (width >= 0) {
            return [width, natural[0] > 0 ? width * natural[1] / natural[0] : 0, true];
        }

        if (height >= 0) {
            return [natural[1] > 0 ? height * natural[0] / natural[1] : 0, height, true];
        }

        return [natural[0], natural[1], true];
    }
    case "svg": {
        /*
            Its width and its height, the size of its viewBox without them, the size of HTML without
            anything : it keeps its proportions
        */
        const width = parseFloat(getAttr(node, "width")), height = parseFloat(getAttr(node, "height"));
        const percent = /%\s*$/;
        const sized = [width >= 0 && !percent.test(getAttr(node, "width")), height >= 0 && !percent.test(getAttr(node, "height"))];
        const box = (getAttr(node, "viewBox") || "").trim().split(/[\s,]+/).map(parseFloat);
        const natural = box.length === 4 && box[2] > 0 && box[3] > 0 ? [box[2], box[3]] : [300, 150];

        if (sized[0] && sized[1]) {
            return [width, height, true];
        }

        if (sized[0]) {
            return [width, width * natural[1] / natural[0], true];
        }

        if (sized[1]) {
            return [height * natural[0] / natural[1], height, true];
        }

        return [natural[0], natural[1], true];
    }
    case "video": {
        /* The size of the video, of its poster, or the one of HTML when neither is known */
        const natural = media.sizeOf(node) || [300, 150];
        const width = parseInt(getAttr(node, "width"), 10), height = parseInt(getAttr(node, "height"), 10);

        if (width >= 0 && height >= 0) {
            return [width, height, true];
        }

        if (width >= 0) {
            return [width, width * natural[1] / natural[0], true];
        }

        if (height >= 0) {
            return [height * natural[0] / natural[1], height, true];
        }

        return [natural[0], natural[1], true];
    }
    case "canvas": {
        /* The size of its bitmap : it keeps its proportions */
        const width = parseInt(getAttr(node, "width"), 10), height = parseInt(getAttr(node, "height"), 10);

        return [width >= 0 ? width : 300, height >= 0 ? height : 150, true];
    }
    default:
        return null;
    }
}



/* {{{ The formats of a field */
const formatNames = ["bold", "italic", "underline", "strike", "color", "background", "size"];

/* The style of a part of a field : the one of the field (|look|) with what formats change, underlined when it's composed */
function formatStyle(look, key, format, composed) {
    if (look.formats === undefined) {
        look.formats = new Map();
    }

    key = `${key}|${composed}`;

    let style = look.formats.get(key);

    if (style === undefined) {
        const options = { base: look.style };
        let lines = composed ? 1 : 0;

        if (format !== null) {
            if (format.bold !== undefined) {
                options.weight = format.bold ? 700 : 400;
            }

            if (format.italic !== undefined) {
                options.italic = format.italic;
            }

            if (format.size !== undefined) {
                options.size = format.size;
            }

            /* Colors an application wrote : nidium reads them */
            const color = format.color === undefined ? null : `${format.color}`;
            const background = format.background === undefined ? null : `${format.background}`;

            if (color !== null && !look.hidden) {
                options.color = color;
            }

            if (background !== null && !look.hidden) {
                options.background = background;
            }

            lines |= (format.underline ? 1 : 0) | (format.strike ? 4 : 0);
        }

        if (lines !== 0 && !look.hidden) {
            options.decoration = lines;
        }

        if (look.formats.size > 512) {
            look.formats.clear();
        }

        style = new TextStyle(options);
        look.formats.set(key, style);
    }

    return style;
}

/* Adds the text of a field to its paragraph, each part with what the formats that cover it say */
function formatted(paragraph, text, look, formats, from, to) {
    const length = text.length;
    const cuts = new Set([0, length]);

    for (const format of formats) {
        if (format.start < length) {
            cuts.add(format.start);
            cuts.add(Math.min(format.end, length));
        }
    }

    if (from >= 0 && to > from) {
        cuts.add(from);
        cuts.add(to);
    }

    const stops = [...cuts].sort((a, b) => a - b);
    /* The formats before this one end before the part : they are sorted by their start */
    let first = 0;

    for (let i = 0; i + 1 < stops.length; i++) {
        const start = stops[i], end = stops[i + 1];
        const composed = start >= from && end <= to;
        let merged = null, key = "";

        while (first < formats.length && formats[first].end <= start) {
            first++;
        }

        for (let j = first; j < formats.length && formats[j].start <= start; j++) {
            const format = formats[j];

            if (format.end >= end) {
                merged = merged === null ? Object.assign({}, format) : Object.assign(merged, format);
            }
        }

        if (merged === null && !composed) {
            paragraph.text(text.slice(start, end));
            continue;
        }

        if (merged !== null) {
            for (const name of formatNames) {
                key += `${merged[name] === undefined ? "" : merged[name]},`;
            }
        }

        paragraph.push(formatStyle(look, key, merged, composed));
        paragraph.text(text.slice(start, end));
        paragraph.pop();
    }
}
/* }}} */
/* }}} */

/*
    The cursors of CSS that nidium has (canvas.cursor takes these names). "auto" is the default one :
    the text of a page isn't selected, and the fields say "text" in the default stylesheet.
*/
const cursors = new Set(["default", "pointer", "text", "none", "grab", "grabbing", "crosshair", "col-resize",
                         "row-resize", "ew-resize", "ns-resize", "e-resize", "w-resize", "n-resize", "s-resize"]);
const cursorAliases = { "vertical-text": "text", cell: "crosshair", move: "grab", "all-scroll": "grab" };

function cursorOf(value) {
    /* The keyword that ends a list of images */
    const name = value.substring(value.lastIndexOf(",") + 1).trim().toLowerCase();

    return cursors.has(name) ? name : (cursorAliases[name] || "default");
}

/* {{{ The nodes of nidium */
/* The native node of a node of the DOM, and how the text of an element looks (lookOf()) */
const s_Display = Symbol("display node");
const s_Look = Symbol("look");
/* The image of an <svg> (images.js) */
const s_Vector = Symbol("vector");

/* The states of HTML that come from attributes : nobody can be asked, they are set when they can change */
const states = ["link", "disabled", "enabled", "checked", "required", "optional", "read-write", "placeholder-shown",
                "indeterminate", "default", "valid"];
const stateful = new Set(["a", "area", "button", "input", "select", "textarea", "option", "optgroup", "fieldset"]);
/* The attributes no state depends on, that scripts change all the time */
const stateless = /^(?:style|class|id|data-.*|aria-.*)$/;
/* The ones that don't answer to the mouse when they are disabled */
const disableable = new Set(["button", "input", "select", "textarea"]);
/* The ones that disable what they have */
const containers = new Set(["fieldset", "optgroup"]);

/* {{{ The style of an element */
/* A computed value, the ones Stylo has another way too : "" for one it doesn't have */
function read(native, name, pseudo) {
    switch (name) {
        case "white-space": {
            const collapse = native.computed("white-space-collapse", pseudo);
            const nowrap = native.computed("text-wrap-mode", pseudo) === "nowrap";

            return collapse === "preserve" ? (nowrap ? "pre" : "pre-wrap")
                   : (collapse === "preserve-breaks" ? "pre-line" : (nowrap ? "nowrap" : "normal"));
        }
        case "vertical-align": {
            const shift = native.computed("baseline-shift", pseudo);
            const baseline = native.computed("alignment-baseline", pseudo);

            return baseline !== "baseline" && baseline !== "" ? baseline : (shift === "0px" || shift === "" ? "baseline" : shift);
        }
        default:
            return native.computed(name, pseudo);
    }
}

/* How the text of what isn't displayed looks */
const nothing = { serial: -1, style: new TextStyle(), size: 16, lineHeight: 19, align: "start", rtl: false, wrap: true, hidden: true };
/* }}} */

class Display {
    constructor(doc, styles) {
        const canvas = new Canvas();

        this.doc = doc;
        /* Its stylesheets (stylesheets.js), which tell what the document is told */
        this.sheets = styles;
        /* The ones the tree was given, in their order : { sheet, version, number } */
        this.givenSheets = [];
        this.passes = 0;
        this.width = -1;
        /* The element that has the focus is to be seen at the next frame (showFocus()) */
        this.revealFocus = false;
        /* The elements to bring into view (scrollIntoView()) : { block, inline, frames } of each */
        this.intoView = new Map();
        this.height = -1;
        /* The element whose background is the one of the window, and the style it had */
        this.backdrop = null;
        this.backdropSerial = 0;
        /* The <svg> to draw again at this frame */
        this.vectors = new Set();

        /* Mouse */
        this.hover = null;
        this.hovered = new Set();
        this.active = new Set();
        this.down = null;
        this.buttons = 0;
        /* The fingers that are down (finger()) : id -> {id, pointerId, target, x, y, primary, cancelled} */
        this.fingers = new Map();
        /* setPointerCapture() : pointerId -> the element its pointer events go to */
        this.captures = new Map();
        /* The one that had the first finger when it was lifted, until the mouse it makes is released (mouseCapture()) */
        this.lifted = null;
        /* The one a captured pointer just clicked : a double click is for it too */
        this.clicked = null;
        this.clicks = 0;
        this.lastClick = 0;
        /* Where the last press was */
        this.downX = 0;
        this.downY = 0;
        /* It's on the bar of a box that scrolls */
        this.onBar = false;
        /* Where the box of the last target of a mouse event is : { native, box, left, top } */
        this.offsetAt = null;
        /* The cursor the window was given (its name) */
        this.pointer = "default";

        /* Text fields : the one whose text the mouse selects, and the caret, which blinks */
        this.selecting = null;
        /* What a finger came down on, which it focuses if it lifts from a tap ("mousedown") */
        this.tapped = null;
        this.caretOn = true;
        this.blinker = null;
        this.windowActive = true;

        /* A document that is higher than the window is scrolled */
        canvas.setLayout({ width: "100%", height: "100%", overflow: "scroll" });
        canvas.scrollableY = true;
        canvas.addEventListener("paint", () => this.paintViewport());

        /* The box of the document : the window */
        this.root = this.createBox(doc, canvas);

        doc.addToRootCanvas(canvas);

        styles.listener = this;
        selectors.hooks.nodeOf = (node) => this.asked(node);
        selectors.hooks.isHovered = (element) => this.hovered.has(element);
        selectors.hooks.isActive = (element) => this.active.has(element);

        for (const type of ["mousemove", "mousedown", "mouseup", "dblclick", "mousewheel"]) {
            canvas.addEventListener(type, (native) => {
                try {
                    this.mouse(type, native);
                } catch (e) {
                    events.report(e);
                }
            });
        }

        /* Something changed : the background of the window may be another one */
        this.dirty = true;
        /* The element whose background is the one of the window */
        this.backdrop = null;
        /* The states that may have changed (element, name...) : asked once who changes them is done */
        this.stale = [];
        /* The elements whose "style" changed : a script that moves one sets several properties, each one
           writes the attribute again. It's told once, before nidium styles. */
        this.restyled = new Set();

        /* The fonts that are downloaded : url => promise of the file */
        this.fonts = new Map();

        /* What nidium styles and displays : a node for each node of the document */
        this.tree = new DisplayTree(canvas);
        /* The fonts of what says nothing are the ones the DOM has by default */
        this.tree.addSheet(sheets.defaultSheetText + "\n:root { font-family: system-ui; }", true);
        doc[s_Display] = this.tree.root;
        animations.display((element) => element[s_Display], () => this.tree.now(), () => { this.dirty = true; }, () => this.settleStyles(),
                           (element, name) => element[s_Display] === undefined ? "" : element[s_Display].computed(name));

        /* What the document already has */
        for (let node = doc[s_First]; node !== null; node = node[s_Next]) {
            this.inserted(node, doc);
        }

        /* getComputedStyle() : what nidium computed, once it has styled what changed since the last frame */
        sheets.setDisplay((element, name, pseudo) => {
            const native = element[s_Display];

            if (native === undefined) {
                return "";
            }

            this.settleStyles();

            return read(native, name, pseudo);
        }, (query) => this.tree.matchMedia(query));
    }

    /* Tells nidium what a script changed, if it isn't told yet */
    tellNow() {
        if (this.restyled.size > 0 || this.stale.length > 0 || this.sheets.changed || animations.waits()) {
            this.sync();
        }
    }

    /*
        The same before a script reads a place or a size : what is drawn here has a size of its own, that depends on its
        style (a control that was just added)
    */
    tellSizes() {
        this.tellNow();
        this.tree.flush();

        if (this.takeChanged()) {
            this.dirty = true;
        }
    }

    /* Nidium styles what changed since the last frame */
    settleStyles() {
        if (this.dirty) {
            this.tellNow();
            this.tree.flush();
        }
    }

    /* {{{ Nodes */
    /* The native node of a node, made with the ones of what it has */
    nodeOf(node) {
        let native = node[s_Display];

        if (native !== undefined) {
            return native;
        }

        const type = node[s_NodeType];

        if (type === ELEMENT_NODE) {
            const local = node[s_Local], html = node[s_NS] === HTML_NS;
            const attrs = node[s_Attrs];
            const parent = node[s_Parent];
            /* What an <svg> has is drawn by the <svg>, from its markup : it has nothing of its own */
            const inside = !html && parent !== null && parent !== undefined && parent[s_NodeType] === ELEMENT_NODE
                           && parent[s_NS] !== HTML_NS;
            const leaf = !inside && (!html || leaves.has(local));

            /* With its namespace : what makes an element one of HTML, for the engine that styles */
            native = node[s_Display] = this.tree.createElement(local, node, node[s_NS]);

            if (html && local === "br") {
                native.lineBreak = true;
            } else if (leaf) {
                native.leaf = true;

                if (html && local === "img") {
                    this.showImage(node);
                } else if (html && drawn.has(local)) {
                    this.scriptBox(node);
                } else if (local === "svg") {
                    /* "currentColor" is the color of its style */
                    native.told = true;
                    this.drawnBy(node);
                }
            }

            if (attrs !== null && attrs !== undefined) {
                for (let i = 0; i < attrs.length; i++) {
                    if (attrs[i].ns === null) {
                        this.tell(native, attrs[i].local, attrs[i].value);
                    }
                }
            }

            if (html && stateful.has(local)) {
                this.states(node, native);
            }

            for (let child = node[s_First]; child !== null; child = child[s_Next]) {
                native.appendChild(this.nodeOf(child));
            }
        } else if (type === DOCUMENT_NODE || type === DOCUMENT_FRAGMENT_NODE) {
            /* Not displayed, and asked about : what it has is told from now on (inserted()) */
            native = node[s_Display] = this.tree.createHolder(type === DOCUMENT_NODE, node);

            if (type === DOCUMENT_NODE) {
                sheets.stylesOf(node).listener = this;
            }

            for (let child = node[s_First]; child !== null; child = child[s_Next]) {
                native.appendChild(this.nodeOf(child));
            }
        } else {
            /* A comment is a text that says nothing : every node has a node, the next one is where to put one */
            native = node[s_Display] = this.tree.createText(type === TEXT_NODE ? node[s_Data] : "", node);
        }

        return native;
    }

    /*
        The native node of a node, for the selectors. A tree that isn't in the document has its nodes too, from what it's
        in : a node that has none is in a tree that was cloned or parsed, and nothing was put in since.
    */
    asked(node) {
        let root = node;

        for (let up = node[s_Parent]; up !== null && up !== undefined; up = up[s_Parent]) {
            root = up;
        }

        if (root[s_Display] === undefined) {
            this.nodeOf(root);
        }

        if (this.restyled.size > 0 || this.stale.length > 0) {
            this.settle();
        }

        return this.nodeOf(node);
    }

    /* An <img> : nidium draws it. Its image, once it's loaded, and the size it has without a style */
    showImage(element) {
        const native = element[s_Display], picture = element[s_Picture];

        native.image = picture !== undefined && picture !== null && picture.state === images.READY ? picture.image : null;
        this.giveSize(element, null);
    }

    /*
        An <svg> : its markup is given to nidium as an image (Skia draws SVG), which is drawn again at the
        size of the box, whatever it is. The same markup is one image, however many elements have it (an
        icon). "currentColor" is the color of the element ; the rules of the sheets don't reach what the
        <svg> has, only its attributes do (fill, stroke, style...).
    */
    showVector(element) {
        const native = element[s_Display];
        const color = native.computed("color", null, true);
        /*
            Its attributes but the ones that are about its box (CSS has them : "width: 20px" in a
            style isn't the width of what is drawn), then what it has
        */
        let source = "<svg xmlns=\"http://www.w3.org/2000/svg\"";

        for (const name of element.getAttributeNames()) {
            if (name !== "style" && name !== "class" && name !== "xmlns") {
                source += ` ${name}="${element.getAttribute(name).replace(/&/g, "&amp;").replace(/"/g, "&quot;").replace(/</g, "&lt;")}"`;
            }
        }

        /* What "currentColor" is : said once, for all it has */
        if (getAttr(element, "color") === null && /^rgba?\(/.test(color)) {
            source += ` color="${color}"`;
        }

        source += ">" + markup.serializeChildren(element) + "</svg>";

        const url = "data:image/svg+xml," + encodeURIComponent(source);

        if (element[s_Vector] !== undefined && element[s_Vector].url === url) {
            return;
        }

        /* The one before stays until this one is there */
        const show = (picture) => {
            if (element[s_Vector] === picture) {
                native.image = picture.state === images.READY ? picture.image : null;
            }
        };
        const picture = element[s_Vector] = images.get(url, show);

        if (picture.state !== images.LOADING) {
            show(picture);
        }
    }

    /* The url() of a background, which nidium paints once it's loaded */
    loadPicture(url) {
        const at = URL.parse(url, baseURL);
        const show = (picture) => {
            if (picture.state === images.READY) {
                this.tree.setPicture(url, picture.image);

                if (this.backdrop !== null) {
                    this.root.canvas.requestPaint();
                }
            }
        };

        if (at !== null) {
            const picture = images.get(at.href, show);

            if (picture.state !== images.LOADING) {
                show(picture);
            }
        }
    }

    /*
        The fonts of @font-face that texts need and nidium doesn't read itself (the files of the application). One in a data:
        URL is there at once : the texts of this frame are laid out again with it. The others are downloaded, and
        replace the font that is shown meanwhile. True when a font came.
    */
    loadFonts() {
        let came = false;

        /* One that can't be read has another source, which is asked for */
        for (let wanted = this.tree.takeFonts(); wanted.length > 0; wanted = this.tree.takeFonts()) {
            for (let i = 0; i < wanted.length; i += 2) {
                const number = wanted[i], url = wanted[i + 1];

                if (/^https?:/i.test(url)) {
                    this.fetchFont(url).then((data) => {
                        if (this.tree.fontLoaded(number, data)) {
                            this.fontsCame();
                        }
                    });
                } else {
                    came = this.tree.fontLoaded(number, readFont(url)) || came;
                }
            }
        }

        if (came) {
            this.fontsCame();
        }

        return came;
    }

    /* The file at |url|, null when it isn't there. Several faces can have the same one (a variable font) */
    fetchFont(url) {
        let asked = this.fonts.get(url);

        if (asked === undefined) {
            asked = fetch(url).then((response) => (response.ok ? response.arrayBuffer() : null)).catch(() => null);
            this.fonts.set(url, asked);
            asked.then(() => this.fonts.delete(url));
        }

        return asked;
    }

    /* Nidium makes its texts again : what is left is the text that is drawn here */
    fontsCame() {
        for (const tag of ["input", "textarea", "select"]) {
            for (const element of this.doc.getElementsByTagName(tag)) {
                const box = element[s_Box];

                if (box !== undefined) {
                    if (box.field) {
                        box.field.look = null;
                    }

                    this.refresh(box);
                }
            }
        }
    }

    tell(native, name, value) {
        if (name === "class" && value) {
            native.className = value;
        } else if (name === "id" && value) {
            native.id = value;
        } else if (name === "style") {
            native.styleText = value;
        } else {
            native.setAttribute(name, value);
        }
    }

    states(element, native) {
        for (let i = 0; i < states.length; i++) {
            native.setState(states[i], selectors.state(element, states[i]));
        }
    }

    /* The states of the controls that are in |root|, which what they are in can disable (<fieldset>, <optgroup>) */
    statesIn(root) {
        for (let node = root; node !== null; node = following(node, root)) {
            if (node[s_NodeType] === ELEMENT_NODE && stateful.has(node[s_Local]) && node[s_Display] !== undefined) {
                this.states(node, node[s_Display]);
            }
        }
    }

    /* How the text of an element that is drawn here looks (node.getText()) : another object when it has another style */
    lookOf(element) {
        const native = element[s_Display];
        const serial = native.styleSerial;
        let look = element[s_Look];

        if (look === undefined || look.serial !== serial) {
            look = native.getText();

            if (look === null) {
                return nothing;
            }

            look.serial = serial;
            look.color = look.hidden ? "transparent" : native.computed("color", null, true);
            look.caret = native.computed("caret-color", null, true);
            element[s_Look] = look;
        }

        return look;
    }
    /* }}} */

    /* {{{ The boxes that are drawn here */
    /*
        The box display.js has for an element, whose canvas is the box of its node : made for what
        nidium doesn't draw
    */
    scriptBox(element) {
        const canvas = new Canvas();
        const box = this.createBox(element, canvas);

        /* Painted by its listener : Display.paint() */
        canvas.addEventListener("paint", () => {
            try {
                this.paint(box);
            } catch (e) {
                events.report(e);
            }
        });
        element[s_Display].setCanvas(canvas);
    }

    /* The style of a box that is drawn here, or what it is in its parent, changed */
    /* (a third value : it keeps its proportions) */
    giveSize(element, look) {
        const size = intrinsicSize(element, look), native = element[s_Display];

        if (size === null) {
            native.setIntrinsicSize();
        } else {
            native.setIntrinsicSize(size[0], size[1], size.length === 3);
        }
    }

    refresh(box) {
        const element = box.node;

        this.giveSize(element, this.lookOf(element));

        if (element[s_Local] === "canvas") {
            this.fitSurface(box);
        }

        box.canvas.requestPaint();
    }

    /* What nidium tells of the elements whose box isn't all its own. True when there are some. */
    takeChanged() {
        const changed = this.tree.takeChanged();

        for (let i = 0; i < changed.length; i++) {
            const element = changed[i].data;
            const box = element[s_Box];

            if (box !== undefined) {
                this.refresh(box);
            } else {
                this.vectors.add(element);
            }
        }

        return changed.length > 0;
    }
    /* }}} */

    /* {{{ What the document tells */
    /* A sheet was changed, disabled, adopted : what asks for a style before the next frame gets the new one */
    stylesChanged() {
        this.dirty = true;
    }

    inserted(node, parent) {
        if (parent[s_NodeType] !== ELEMENT_NODE && parent[s_Display] === undefined) {
            /* In a fragment nobody asked about : its nodes are told when they are put somewhere */
            return;
        }

        const moved = node[s_Display] !== undefined;
        const native = this.nodeOf(node);
        const holder = this.nodeOf(parent);
        const next = node[s_Next];
        const before = next === null ? undefined : next[s_Display];

        /* Before the next one, when it's already there : the ones that come with it are told after */
        holder.insertBefore(native, before !== undefined && before.parent === holder ? before : null);
        this.dirty = true;
        animations.inserted();
        this.focusMoved(node, parent);
        this.drawnBy(parent);

        if (moved && node[s_NodeType] === ELEMENT_NODE) {
            this.statesIn(node);
        }
    }

    /* What has the focus came in |parent|, or left it, with |node| : what it's in may not be ":focus-within" anymore */
    focusMoved(node, parent) {
        const active = this.doc[focusing.symbols.s_Active];
        let within = active === undefined ? null : active;

        while (within !== null && within !== node) {
            within = within[s_Parent];
        }

        if (within === null) {
            return;
        }

        for (let up = parent; up !== null && up[s_NodeType] === ELEMENT_NODE; up = up[s_Parent]) {
            this.stale.push(up, "focus-within");
        }
    }

    removed(node, parent) {
        const native = node[s_Display];

        if (native !== undefined) {
            native.remove();
            this.dirty = true;
            this.unhover(node, parent);
            this.focusMoved(node, parent);
            this.drawnBy(parent);
        }
    }

    /* What the mouse is on, or what it presses, was removed : it's on what had it, until it moves */
    unhover(node, parent) {
        if (this.hovered.has(node)) {
            const before = this.hovered;

            this.hover = parent[s_NodeType] === ELEMENT_NODE ? parent : null;
            this.hovered = this.chain(parent);
            this.setState("hover", before, this.hovered);
        }

        if (this.active.has(node)) {
            const before = this.active;

            this.active = this.chain(parent);
            this.setState("active", before, this.active);
        }
    }

    text(node) {
        const native = node[s_Display];

        if (native !== undefined) {
            native.text = node[s_Data];
            this.drawnBy(node[s_Parent]);
        }
    }

    /*
        Something changed in |node|, which an <svg> can be drawing (what an <svg> has isn't displayed by
        itself, see showVector()) : the <svg> is drawn again, at the next frame
    */
    drawnBy(node) {
        let svg = null;

        for (let up = node; up !== null && up !== undefined && up[s_NodeType] === ELEMENT_NODE && up[s_NS] !== HTML_NS; up = up[s_Parent]) {
            svg = up;
        }

        if (svg !== null && svg[s_Local] === "svg" && svg[s_Display] !== undefined) {
            this.giveSize(svg, null);

            if (this.vectors.size === 0) {
                requestAnimationFrame(() => {});
            }

            this.vectors.add(svg);
        }
    }

    attribute(element, attr, oldValue, value) {
        const native = element[s_Display];

        if (native === undefined || attr.ns !== null) {
            return;
        }

        this.dirty = true;

        if (attr.local === "style") {
            this.restyled.add(element);
        } else {
            this.tell(native, attr.local, value);
        }

        if (attr.local === "disabled" && containers.has(element[s_Local])) {
            this.statesIn(element);
        } else if (stateful.has(element[s_Local]) && !stateless.test(attr.local)) {
            this.states(element, native);
        }

        const box = element[s_Box];

        /*
            What a field, an image or a <canvas> shows can depend on any of its attributes, but the ones that
            only give it a style : nidium tells when what is drawn has another one (takeChanged())
        */
        if (box === undefined) {
            this.drawnBy(element);
        } else if (attr.local !== "style" && attr.local !== "class") {
            this.refresh(box);
        }
    }

    /*
        A state may be another one : who says so (the mouse, the focus) often says it before it changed
        what tells, so it's asked at the next frame
    */
    state(element, pseudo) {
        this.stale.push(element, pseudo);
        this.dirty = true;
    }

    /* Tells the nodes what waits for the next frame : their "style", and their states */
    settle() {
        const stale = this.stale;

        for (const element of this.restyled) {
            element[s_Display].styleText = getAttr(element, "style") || "";
        }

        this.restyled.clear();
        this.stale = [];

        for (let i = 0; i < stale.length; i += 2) {
            const native = stale[i][s_Display];

            if (native !== undefined) {
                native.setState(stale[i + 1], selectors.state(stale[i], stale[i + 1]));
            }
        }
    }

    control(element) {
        const native = element[s_Display];
        const box = element[s_Box];

        if (native !== undefined && stateful.has(element[s_Local])) {
            this.states(element, native);
        }

        if (native !== undefined && element[s_NS] === HTML_NS && element[s_Local] === "img") {
            this.showImage(element);
        }

        /* Its image is there, its bitmap has another size, its value is another one */
        if (box !== undefined) {
            this.refresh(box);
        }
    }
    /* }}} */

    /* {{{ Once per frame */
    /* Before the layout, and before nidium styles what changed */
    flush() {
        const width = globalThis.innerWidth, height = globalThis.innerHeight, ratio = globalThis.devicePixelRatio;
        let idle = !this.scrollPass();

        this.passes = 0;

        if (this.tellTransitions()) {
            idle = false;
        }

        /* The ones of the scripts : the last ones asked for start with this frame */
        if (!animations.frame()) {
            idle = false;
        }

        if (this.revealFocus) {
            /* Laid out in the size it has now */
            this.revealFocus = false;
            this.showFocus();
        }

        if (this.intoView.size > 0 && this.sync()) {
            /* (with the styles that were just changed : a transform isn't laid out, nothing corrects it after) */
            idle = false;
        }

        for (const [element, asked] of this.intoView) {
            if (element.isConnected && !this.bringIntoView(element, asked.block, asked.inline) && ++asked.frames < 3) {
                /* Not laid out yet */
                requestAnimationFrame(() => {});
            } else {
                this.intoView.delete(element);
            }
        }

        /* The field typed in was removed : it's told once a frame, one that is moved is in the document again by then */
        focusing.activeOf(this.doc);

        /* The ratio is another one when the window goes to a display with another scale : as on the web, it's told too */
        if (width !== this.width || height !== this.height || ratio !== this.ratio) {
            const first = this.width == -1;

            idle = false;
            this.width = width;
            this.height = height;
            this.ratio = ratio;
            this.dirty = true;

            /*
                Also at the first layout : a list made before it (by a script of the page) has the answer of the
                size of the NML, and the window can have another one (a phone, a window resized at the start)
            */
            sheets.updateMediaQueryLists();

            if (!first) {
                events.fire(globalThis, new events.Event("resize"));

                /* The keyboard of a phone came and the window is shorter : the field typed in stays seen */
                const active = focusing.activeOf(this.doc);

                if (active !== null && focusing.isTextField(active)) {
                    /* At the next frame, once laid out in this size */
                    this.revealFocus = true;
                    requestAnimationFrame(() => {});
                }
            }
        }

        if (this.sync() || this.vectors.size > 0) {
            idle = false;
        }

        return idle;
    }

    /* The events of the CSS transitions and animations of the last frame. True when there were some. */
    tellTransitions() {
        const steps = this.tree.takeTransitions();

        for (let i = 0; i < steps.length; i += 4) {
            const element = steps[i].data;
            const step = steps[i + 1];

            if (!element) {
                continue;
            }

            if (step < TRANSITION_EVENTS.length) {
                events.fire(element, new uievents.interfaces.TransitionEvent(TRANSITION_EVENTS[step], {
                    bubbles: true, cancelable: false, propertyName: steps[i + 2], elapsedTime: steps[i + 3]
                }));
            } else {
                events.fire(element, new uievents.interfaces.AnimationEvent(ANIMATION_EVENTS[step - TRANSITION_EVENTS.length], {
                    bubbles: true, cancelable: false, animationName: steps[i + 2], elapsedTime: steps[i + 3]
                }));
            }
        }

        return steps.length > 0;
    }

    /* What nidium has to know before it styles : the states that changed, the sheets of the document. True when it had something. */
    sync() {
        const own = this.sheets;
        let told = animations.apply();

        if (this.restyled.size > 0 || this.stale.length > 0) {
            this.settle();
            told = true;
        }

        if (own.changed) {
            /*
                The sheets of the document are others. The ones nidium has and that are still there, in
                the same order, stay : the others are removed, and the new ones put where they are in the
                document. Only what the rules of these can be about is then styled again.
            */
            own.changed = false;
            this.dirty = true;

            const wanted = own.applied(), kept = new Map();
            let after = 0;

            for (const entry of this.givenSheets) {
                const index = wanted.indexOf(entry.sheet);

                /* Gone, changed, or now before one it was after */
                if (index < after || entry.version !== sheets.versionOf(entry.sheet)) {
                    this.tree.removeSheet(entry.number);
                    continue;
                }

                after = index + 1;
                kept.set(entry.sheet, entry);
            }

            const given = new Array(wanted.length);
            let before = 0;

            for (let i = wanted.length - 1; i >= 0; i--) {
                const sheet = wanted[i];
                let entry = kept.get(sheet);

                if (entry === undefined) {
                    const { text, options } = sheets.given(sheet);

                    options.before = before;
                    entry = { sheet, version: sheets.versionOf(sheet), number: this.tree.addSheet(text, options) };
                }

                before = entry.number;
                given[i] = entry;
            }

            this.givenSheets = given;
            told = true;
        }

        return told;
    }

    /*
        After the layout : the styles are the ones of this frame. True when a box that is drawn here
        came or changed : nidium looks at its tree and lays out again.
    */
    place() {
        const again = [this.takeChanged(), this.loadFonts()].includes(true);

        for (const url of this.tree.takePictures()) {
            this.loadPicture(url);
        }

        for (const element of this.vectors) {
            this.showVector(element);
        }

        this.vectors.clear();

        if (this.dirty || again) {
            this.dirty = false;
            this.updateBackground();
        }

        this.updateCursor();

        return again && ++this.passes < 4 ? true : null;
    }

    /* The background of the root element (or of the body) is the one of the window */
    updateBackground() {
        let from = null;

        for (const element of [this.doc.documentElement, this.doc.body]) {
            const native = element === null ? undefined : element[s_Display];

            if (from === null && native !== undefined && native.hasBackground) {
                from = element;
            }
        }

        const serial = from === null ? 0 : from[s_Display].styleSerial;

        if (from === this.backdrop && serial === this.backdropSerial) {
            return;
        }

        if (from !== this.backdrop) {
            if (this.backdrop !== null && this.backdrop[s_Display] !== undefined) {
                this.backdrop[s_Display].noBackground = false;
            }

            if (from !== null) {
                from[s_Display].noBackground = true;
            }
        }

        this.backdrop = from;
        this.backdropSerial = serial;
        this.root.canvas.requestPaint();
    }

    updateCursor() {
        const node = this.hover;
        let name = "default";

        /* A bar has the arrow, whatever is under it */
        if (!this.onBar && node !== null && node.isConnected
            && node[s_Display] !== undefined) {
            name = cursorOf(node[s_Display].computed("cursor") || "auto");
        }

        if (name !== this.pointer) {
            /* The canvas under the mouse has the cursor of the window, unless it has one */
            this.root.canvas.cursor = name;
            this.pointer = name;
        }
    }
    /* }}} */

    /* {{{ What display.js asks of the boxes */
    /* The element that displays what is at the place of an event of the mouse */
    targetOf(native) {
        const found = this.tree.nodeAt(native.x, native.y);
        let node = found === null ? null : found.data;

        while (node !== null && node !== undefined && node[s_NodeType] !== ELEMENT_NODE) {
            node = node[s_Parent];
        }

        if (node === null || node === undefined || node === this.doc) {
            node = this.doc.documentElement;
        }

        return node !== null && node.isConnected ? node : this.doc.documentElement;
    }

    /* Where the mouse is in the box of an element, from the inside of its borders : before its transforms */
    pointIn(target, native) {
        const display = target[s_Display];
        const point = display === undefined ? null : display.fromWindow(native.x, native.y);

        if (point === null) {
            return null;
        }

        return [point.x - (parseFloat(display.computed("border-left-width")) || 0),
                point.y - (parseFloat(display.computed("border-top-width")) || 0)];
    }

    rendered(element) {
        const native = element[s_Display];

        return native !== undefined && native.getBounds() !== null;
    }

    /* }}} */


    /* {{{ Boxes */
    createBox(node, canvas) {
        const box = {
            node, canvas,
            /* What a text field displays, see fieldOf() */
            field: null,
            /* The canvas a <canvas> draws on, once it's in the one of its box */
            surface: null
        };

        node[s_Box] = box;

        return box;
    }

    /*
        What a <canvas> draws on is a canvas of nidium the element has once a context was asked
        (html.js) : it's displayed in the canvas of the box, over what is inside its paddings and
        its borders. A bitmap that has its own size is stretched to it by nidium, one that follows
        the box (autoSize) gets its size.
    */
    fitSurface(box) {
        const surface = box.node[s_Surface];

        if (surface === null || surface === undefined) {
            return;
        }

        if (box.surface !== surface) {
            box.canvas.add(surface);
            box.node[s_Display].addSurface(surface);
            box.surface = surface;
        }

        if (surface[s_Fit] !== true) {
            /*
                The only child of the canvas of the box, which is a column : it takes what is inside
                its paddings and its borders. (Out of the flow it would be placed in the closest
                parent that is positioned, which isn't its box.)
            */
            surface[s_Fit] = true;
            surface.setLayout({ position: "static", flexGrow: 1, flexShrink: 1, flexBasis: 0, alignSelf: "stretch", minWidth: 0, minHeight: 0 });
        }
    }

    /* }}} */

    /* {{{ Scrolling */
    /*
        nidium scrolls the boxes, keeps them in their limits and draws their bars : what is left here is the
        "scroll" event, once per frame for each one that was scrolled. False when none was.
    */
    scrollPass() {
        const scrolled = this.tree.takeScrolled();

        for (let i = 0; i < scrolled.length; i++) {
            const root = scrolled[i] === this.tree.root;

            events.fire(root ? this.doc : scrolled[i].data, new events.Event("scroll", { bubbles: root }));
        }

        return scrolled.length > 0;
    }

    /* The mouse left the window : nothing is under it anymore */
    leave() {
        this.tree.scrollBarEvent("mouseleave");
        this.onBar = false;

        const old = this.hover;

        if (old === null) {
            return;
        }

        const native = { x: -1, y: -1 };
        const before = this.hovered;
        const boundary = { bubbles: false, cancelable: false, relatedTarget: null };

        this.hover = null;
        this.hovered = new Set();
        this.setState("hover", before, this.hovered);
        this.fire(old, "pointerout", native, { relatedTarget: null });
        this.fire(old, "mouseout", native, { relatedTarget: null });

        for (const element of before) {
            this.fire(element, "pointerleave", native, boundary);
            this.fire(element, "mouseleave", native, boundary);
        }
    }

    /*
        |element| is seen : the boxes that scroll around it, then the window, are scrolled so that it's
        where |block| (vertically) and |inline| (horizontally) say : "start", "center", "end", or
        "nearest" (just enough, and not at all when it's seen). From the last layout : false when the
        element has no place yet (just added).
    */
    bringIntoView(element, block = "nearest", inline = "nearest", margin = 0) {
        const native = element[s_Display];

        return native !== undefined && native.scrollIntoView(block, inline, margin);
    }

    /* The field that has the focus is seen, as a browser does for a field the keyboard of a phone would cover */
    showFocus() {
        const element = focusing.activeOf(this.doc);

        if (element !== null) {
            this.bringIntoView(element, "nearest", "nearest", 8);
        }
    }

    /* Element.scrollIntoView() : at the next frame, once what was just changed is laid out */
    scrollIntoView(element, block, inline) {
        this.intoView.delete(element);
        this.intoView.set(element, { block, inline, frames: 0 });
        requestAnimationFrame(() => {});
    }
    /* }}} */

    /* {{{ What the engine of the styles and the document tell */

    /* A <video> has another picture */
    frame(element) {
        const box = element[s_Box];

        if (box !== undefined) {
            box.canvas.requestPaint();
        }
    }

    /* }}} */

    /* {{{ Once per frame */

    /* }}} */

    /* {{{ Painting */
    paintViewport() {
        const canvas = this.root.canvas;
        const ctx = canvas.getContext("2d", RECORD);
        const { width, height } = canvas.getDimensions();

        canvas.clear();
        ctx.fillStyle = "#ffffff";
        ctx.fillRect(0, 0, width, height);

        if (this.backdrop !== null) {
            this.backdrop[s_Display].paintBackground(ctx, width, height);
        }
    }

    paint(box) {
        const canvas = box.canvas, native = box.node[s_Display];
        const ctx = canvas.getContext("2d", RECORD);

        canvas.clear();
        native.paintBox(ctx);

        if (focusing.isTextField(box.node)) {
            this.paintField(box, ctx);
        } else if (box.node[s_Local] === "video") {
            const picture = media.pictureOf(box.node);

            if (picture !== null) {
                native.paintContent(ctx, picture.image);
            }
        } else {
            const { width, height } = canvas.getDimensions();

            this.paintControl(box.node, ctx, width, height);
        }
    }

    /* {{{ Text fields */
    /*
        What a text field displays : the paragraph of its value (of its
        placeholder when it has none), with the offsets of the value, and how
        far it's scrolled.
    */
    fieldOf(box) {
        const node = box.node;
        const look = this.lookOf(node);
        const multiline = node[s_Local] === "textarea";
        let field = box.field;

        if (field === null) {
            field = box.field = {
                paragraph: new Paragraph(), text: null, look: null, placeholder: false, from: -1, to: -1, formats: null,
                x: 0, y: 0, reveal: false
            };
        }

        let text = rawValue(node);
        const placeholder = text === "";

        if (placeholder) {
            text = getAttr(node, "placeholder") || "";

            if (!multiline) {
                text = text.replace(/[\r\n]+/g, "");
            }
        } else if (node.type === "password") {
            /* One for each code unit : the offsets stay the ones of the value */
            text = "•".repeat(text.length);
        }

        /* The text being composed is underlined */
        const state = node[s_Edit];
        const composition = state === undefined || placeholder ? null : state.composition;
        const from = composition === null ? -1 : composition.start;
        const to = composition === null ? -1 : Math.min(composition.end, text.length);
        /* How parts of it look, see textFormats */
        const formats = placeholder || node.type === "password" ? null : (node[s_Formats] || null);

        if (field.text !== text || field.look !== look || field.placeholder !== placeholder || field.from !== from
            || field.to !== to || field.formats !== formats) {
            const paragraph = field.paragraph;
            let base = look.style;

            if (placeholder) {
                if (look.placeholder === undefined) {
                    look.placeholder = new TextStyle({ base: look.style, color: look.hidden ? 0 : "rgba(117, 117, 117, 1)" });
                }

                base = look.placeholder;
            }

            paragraph.begin(base, { align: look.align, rtl: look.rtl, wrap: multiline && look.wrap });

            if (formats !== null) {
                formatted(paragraph, text, look, formats, from, to);
            } else if (from >= 0 && to > from) {
                paragraph.text(text.slice(0, from));
                paragraph.push(formatStyle(look, "", null, true));
                paragraph.text(text.slice(from, to));
                paragraph.pop();
                paragraph.text(text.slice(to));
            } else {
                paragraph.text(text);
            }

            field.formats = formats;
            field.text = text;
            field.look = look;
            field.placeholder = placeholder;
            field.from = from;
            field.to = to;
        }

        return field;
    }

    /* Where the text of a field is in its canvas, its paragraph laid out for it */
    fieldPlace(box) {
        const canvas = box.canvas;
        const [top, right, bottom, left] = box.node[s_Display].insets;
        const multiline = box.node[s_Local] === "textarea";
        const width = Math.max((canvas.layoutWidth || 0) - left - right, 0);
        const height = Math.max((canvas.layoutHeight || 0) - top - bottom, 0);
        const field = this.fieldOf(box);
        const paragraph = field.paragraph;

        paragraph.layout(width);

        return {
            field, paragraph, multiline, left, width, height,
            /* One line is in the middle */
            top: top + (multiline ? 0 : (height - paragraph.height) / 2)
        };
    }

    /* The offset in the value of a field of the place between two characters that is the closest to the mouse */
    offsetIn(box, native) {
        const place = this.fieldPlace(box);
        const at = place.field.placeholder ? null : box.node[s_Display].fromWindow(native.x, native.y);

        if (at === null) {
            return 0;
        }

        const x = at.x - place.left + place.field.x;
        const y = at.y - place.top + place.field.y;

        return place.paragraph.offsetAt(x, Math.max(Math.min(y, place.paragraph.height - 1), 0));
    }

    paintField(box, ctx) {
        const node = box.node;
        const place = this.fieldPlace(box);
        const { field, paragraph, multiline } = place;
        const look = this.lookOf(node);

        /* The wheel is for its text when it has more than it shows, not for what is around it */
        node[s_Display].keepsWheel = multiline && paragraph.height > place.height + 1;

        const selection = selectionOf(node);
        const focused = this.windowActive && focusing.activeOf(this.doc) === node;
        const caret = focused || field.reveal
                      ? paragraph.caret(field.placeholder ? 0 : editing.focusOf(selection)) : null;

        if (focused) {
            /* What the system has of the field (iOS) */
            editing.syncTextInput(node);
        }

        if (field.reveal) {
            /* The caret moved : the text is scrolled to where it is */
            field.reveal = false;

            if (!focused && !multiline) {
                field.x = 0;
            } else if (multiline) {
                if (caret[1] < field.y) {
                    field.y = caret[1];
                } else if (caret[1] + caret[2] > field.y + place.height) {
                    field.y = caret[1] + caret[2] - place.height;
                }
            } else if (caret[0] < field.x) {
                field.x = caret[0];
            } else if (caret[0] + 1 > field.x + place.width) {
                field.x = caret[0] + 1 - place.width;
            }

            if (focused) {
                /* Where the system shows what it has for the text that is typed */
                const at = node[s_Display].toWindow(place.left - field.x + caret[0], place.top - field.y + caret[1]);

                if (at !== null) {
                    globalThis.setTextInputArea(at.x, at.y, 1, caret[2]);
                }
            }
        }

        field.x = multiline ? 0 : Math.max(Math.min(field.x, Math.ceil(paragraph.maxWidth) + 1 - place.width), 0);
        field.y = multiline ? Math.max(Math.min(field.y, paragraph.height - place.height), 0) : 0;

        const x = place.left - field.x, y = place.top - field.y;
        /*
            Where the system shows the caret and the selection itself, with its handles, its magnifier and
            its menu (iOS), it's told where the text is, and the field doesn't draw them. A password too :
            its paragraph has a dot for each UTF-16 unit of the text, so its offsets are the ones of the text.
            The caret has the color of caret-color ("auto" : the tint of the system)
        */
        const system = focused
                       && globalThis.setTextInputLayout(box.canvas, paragraph, x, y,
                                                        look.caret === "auto" ? undefined : look.caret) === true;

        field.system = system;

        ctx.save();
        ctx.beginPath();
        ctx.rect(place.left, multiline ? place.top : 0, place.width, multiline ? place.height : box.canvas.layoutHeight || 0);
        ctx.clip();

        if (focused && !system && !field.placeholder && selection.start < selection.end) {
            const rects = paragraph.rects(selection.start, selection.end);

            ctx.fillStyle = "rgba(10, 132, 255, 0.35)";

            for (let i = 0; i < rects.length; i += 4) {
                ctx.fillRect(x + rects[i], y + rects[i + 1], rects[i + 2], rects[i + 3]);
            }
        }

        ctx.drawParagraph(paragraph, x, y);

        if (focused && !system && this.caretOn && selection.start === selection.end && editing.isEditable(node)) {
            ctx.fillStyle = look.caret === "auto" ? look.color : look.caret;
            ctx.fillRect(Math.min(Math.round(x + caret[0]), place.left + place.width - 1), y + caret[1], 1, caret[2]);
        }

        ctx.restore();
    }

    /* The caret of a field moved, or its focus changed : it's shown, and blinks from now */
    reveal(element) {
        const box = element[s_Box];

        this.caretOn = true;

        if (this.blinker !== null) {
            clearInterval(this.blinker);
        }

        this.blinker = setInterval(() => this.blink(), 530);

        if (box !== undefined) {
            this.fieldOf(box).reveal = true;
            box.canvas.requestPaint();

            /* The focus came to it, or its caret moved : the field is seen */
            this.revealFocus = true;
        }
    }

    blink() {
        const active = focusing.activeOf(this.doc);

        if (active === null || !focusing.isTextField(active) || !this.windowActive) {
            /* Nothing to blink */
            clearInterval(this.blinker);
            this.blinker = null;
            this.caretOn = true;

            return;
        }

        const box = active[s_Box];

        if (box !== undefined && box.field && box.field.system) {
            /* The system blinks its own caret */
            this.caretOn = true;

            return;
        }

        this.caretOn = !this.caretOn;

        if (box !== undefined) {
            box.canvas.requestPaint();
        }
    }

    /* The window got the focus, or lost it : the caret is only there in the window that has it */
    activate(active) {
        const element = focusing.activeOf(this.doc);

        this.windowActive = active;

        if (element !== null && focusing.isTextField(element)) {
            this.reveal(element);
        }
    }
    /* }}} */

    /* The value of the other form controls : just enough to see it, until they are done */
    paintControl(node, ctx, width, height) {
        const local = node[s_Local];

        if (local !== "input" && local !== "select") {
            return;
        }

        const look = this.lookOf(node);
        const type = local === "input" ? (getAttr(node, "type") || "text").toLowerCase() : local;

        if (type === "checkbox" || type === "radio") {
            if (node[s_Checked]) {
                ctx.fillStyle = look.color;
                ctx.fillRect(3, 3, width - 6, height - 6, type === "radio" ? width : 1, type === "radio" ? width : 1);
            }

            return;
        }

        const label = local === "input" ? buttonLabel(node) : null;
        const text = local === "select" ? (node.selectedOptions[0] ? node.selectedOptions[0].text : "")
                     : (label === null ? `${node.value}` : label);

        if (text === "") {
            return;
        }

        const [top, right, bottom, left] = node[s_Display].insets;
        const paragraph = new Paragraph();

        paragraph.begin(look.style, { align: look.align, rtl: look.rtl, wrap: false });
        paragraph.text(text);

        const high = paragraph.layout(Math.max(width - left - right, 0));

        ctx.drawParagraph(paragraph, left, top + (height - top - bottom - high) / 2);
    }
    /* }}} */

    /* {{{ Fingers */
    /*
        A finger of a touch screen (the "finger" event of the window : {phase, id, x, y}) : its pointer
        events (pointerType "touch", a pointerId each, captured by what it came down on, as browsers do)
        and its touch events. The first one is also the mouse (mousedown, click...), which nidium makes.
        True when the finger is kept : its touchstart or touchmove was prevented, or what it came down
        on says it scrolls nothing (touch-action: none) ; it then scrolls nothing, and a kept start
        makes no mouse.
    */
    finger(native) {
        const id = native.id | 0, phase = `${native.phase}`;
        let finger = this.fingers.get(id);

        if (phase === "start") {
            const target = this.targetOf(native);

            finger = { id, pointerId: id + 1, target, x: native.x, y: native.y, startX: native.x, startY: native.y,
                       primary: this.fingers.size === 0, cancelled: false, press: null };
            this.fingers.set(id, finger);

            /* A long press : the menu of what it's on (not in a text field, where it's the system's magnifier) */
            if (finger.primary && !focusing.isTextField(target)) {
                finger.press = setTimeout(() => this.longPress(finger), LONG_PRESS);
            }

            if (finger.primary) {
                this.lifted = null;
            }
        }

        if (finger === undefined) {
            return false;
        }

        finger.x = native.x;
        finger.y = native.y;

        if (finger.press !== null && (phase !== "start" && phase !== "move"
                                      || Math.hypot(native.x - finger.startX, native.y - finger.startY) > 10)) {
            clearTimeout(finger.press);
            finger.press = null;
        }

        const down = phase === "start" || phase === "move";
        const ends = phase === "end" || phase === "cancel";

        if (!finger.cancelled) {
            this.firePointer(finger, { start: "pointerdown", move: "pointermove", end: "pointerup", cancel: "pointercancel" }[phase],
                             down);
        }

        if (ends) {
            if (!finger.cancelled && finger.target.isConnected) {
                /* A pointer leaves with its finger */
                this.firePointer(finger, "pointerout", false);
                this.firePointer(finger, "pointerleave", false, false);
            }

            if (finger.primary) {
                /* The mouse it makes is released after it : what had it is who is clicked */
                this.lifted = phase === "end" ? this.capturedBy(finger.pointerId) : null;
            }

            this.releaseCapture(null, finger.pointerId);
            this.fingers.delete(id);
        }

        const allowed = this.fireTouch(finger, { start: "touchstart", move: "touchmove", end: "touchend", cancel: "touchcancel" }[phase]);
        /* What it may scroll (touch-action) : nothing, or along one axis only (native.pan) */
        const action = phase === "start" ? this.touchActionOf(finger.target) : "";

        if (action === "x" || action === "y") {
            native.pan = action;
        }

        return !allowed || action === "none";
    }

    /* A finger stayed down without moving : "contextmenu" ; what its release would click isn't */
    longPress(finger) {
        finger.press = null;

        if (this.fingers.get(finger.id) !== finger || finger.cancelled || !finger.target.isConnected) {
            return;
        }

        this.pressedLong = true;
        this.fire(finger.target, "contextmenu", { x: finger.x, y: finger.y }, {
            pointerId: finger.pointerId, pointerType: "touch", isPrimary: true, button: 2, buttons: 1
        });
    }

    /* The pointer of the first finger : cancelled, what it pressed scrolls (TouchScroll) */
    cancelPointer() {
        for (const finger of this.fingers.values()) {
            if (finger.press !== null) {
                clearTimeout(finger.press);
                finger.press = null;
            }

            if (finger.primary && !finger.cancelled) {
                this.firePointer(finger, "pointercancel", false);
                finger.cancelled = true;
            }
        }
    }

    firePointer(finger, type, down, bubbles = true) {
        const native = { x: finger.x, y: finger.y };
        const target = this.capturedBy(finger.pointerId) || (finger.target.isConnected ? finger.target : this.doc.documentElement);

        return this.fire(target, type, native, {
            bubbles, cancelable: type !== "pointercancel" && type !== "pointerleave",
            pointerId: finger.pointerId, pointerType: "touch", isPrimary: finger.primary,
            button: type === "pointermove" ? -1 : 0, buttons: down ? 1 : 0,
            width: 1, height: 1, pressure: down ? 0.5 : 0
        });
    }

    fireTouch(finger, type) {
        const touch = (one) => new Touch({
            identifier: one.id, target: one.target, clientX: one.x, clientY: one.y, screenX: one.x, screenY: one.y,
            radiusX: 1, radiusY: 1, force: 0.5
        });
        const all = [...this.fingers.values()].map(touch);
        const target = finger.target.isConnected ? finger.target : this.doc.documentElement;

        return events.fire(target, new TouchEvent(type, {
            bubbles: true, cancelable: type !== "touchcancel", composed: true, view: globalThis,
            touches: all, targetTouches: all.filter((one) => one.target === finger.target), changedTouches: [touch(finger)]
        }));
    }

    /*
        What a finger that came down on |element| may scroll (touch-action, on it and around it, as browsers
        intersect them) : "none", "x" (pan-x, pan-left, pan-right), "y" (pan-y, pan-up, pan-down), or ""
        for both. manipulation and pinch-zoom are both : nidium doesn't zoom.
    */
    touchActionOf(element) {
        let x = true, y = true;

        for (let node = element; node !== null && node[s_NodeType] === ELEMENT_NODE; node = node[s_Parent]) {
            const native = node[s_Display];
            const action = native === undefined ? "" : native.computed("touch-action");

            if (action === "none") {
                return "none";
            }

            if (action === "" || action === "auto" || action === "manipulation") {
                continue;
            }

            const words = action.split(/\s+/);

            if (!words.some((word) => word.startsWith("pan-x") || word === "pan-left" || word === "pan-right")) {
                x = false;
            }

            if (!words.some((word) => word.startsWith("pan-y") || word === "pan-up" || word === "pan-down")) {
                y = false;
            }
        }

        return x && y ? "" : x ? "x" : y ? "y" : "none";
    }

    /* {{{ Pointer capture */
    /* The element pointer |pointerId| is captured by, if it's still in the document */
    capturedBy(pointerId) {
        const element = this.captures.get(pointerId);

        return element !== undefined && element.isConnected ? element : null;
    }

    /* The element the mouse is captured by, or the finger that makes it (the first one, or the one that was just lifted) */
    mouseCapture(native) {
        if (!native.touch) {
            return this.capturedBy(1);
        }

        for (const finger of this.fingers.values()) {
            if (finger.primary) {
                return this.capturedBy(finger.pointerId);
            }
        }

        return this.lifted !== null && this.lifted.isConnected ? this.lifted : null;
    }

    /* Whether |pointerId| is a pointer now : a finger that is down, or the mouse */
    pointerActive(pointerId) {
        for (const finger of this.fingers.values()) {
            if (finger.pointerId === pointerId) {
                return true;
            }
        }

        return pointerId === 1 && this.fingers.size === 0;
    }

    firePointerCapture(type, element, pointerId) {
        const touch = this.fingers.size > 0;

        events.fire(element, new PointerEvent(type, {
            bubbles: true, composed: true, pointerId, pointerType: touch ? "touch" : "mouse",
            isPrimary: !touch || [...this.fingers.values()].some((one) => one.pointerId === pointerId && one.primary)
        }));
    }

    /* element.setPointerCapture() : its pointer events go to |element| until it's released or lifted */
    setCapture(element, pointerId) {
        pointerId = Number(pointerId);

        if (!this.pointerActive(pointerId)) {
            throw new globalThis.DOMException(`setPointerCapture : ${pointerId} isn't an active pointer`, "NotFoundError");
        }

        if (!element.isConnected) {
            throw new globalThis.DOMException("setPointerCapture : the element isn't in the document", "InvalidStateError");
        }

        /* The mouse is only captured while a button is down */
        if (this.fingers.size === 0 && this.buttons === 0) {
            return;
        }

        const before = this.captures.get(pointerId);

        if (before === element) {
            return;
        }

        this.captures.set(pointerId, element);

        if (before !== undefined && before.isConnected) {
            this.firePointerCapture("lostpointercapture", before, pointerId);
        }

        this.firePointerCapture("gotpointercapture", element, pointerId);
    }

    /* element.releasePointerCapture(), or the pointer that is lifted (|element| null : whoever has it) */
    releaseCapture(element, pointerId) {
        pointerId = Number(pointerId);

        if (element !== null && !this.pointerActive(pointerId)) {
            throw new globalThis.DOMException(`releasePointerCapture : ${pointerId} isn't an active pointer`, "NotFoundError");
        }

        const captured = this.captures.get(pointerId);

        if (captured === undefined || (element !== null && captured !== element)) {
            return;
        }

        this.captures.delete(pointerId);

        if (captured.isConnected) {
            this.firePointerCapture("lostpointercapture", captured, pointerId);
        }
    }
    /* }}} */
    /* }}} */

    /* {{{ Mouse */


    fire(target, type, native, options = {}) {
        const init = Object.assign({
            bubbles: true, cancelable: true, composed: true, view: globalThis, detail: 0,
            clientX: native.x, clientY: native.y, screenX: native.x, screenY: native.y, button: 0, buttons: this.buttons,
            shiftKey: Boolean(native.shiftKey), ctrlKey: Boolean(native.ctrlKey), altKey: Boolean(native.altKey),
            metaKey: Boolean(native.metaKey)
        }, options);
        const pointer = type.startsWith("pointer");

        if (pointer && init.pointerType === undefined) {
            /* The mouse a finger makes : its pointer events are the ones of the finger (finger()) */
            if (native.touch || this.fingers.size > 0) {
                return true;
            }

            init.pointerId = 1;
            init.pointerType = "mouse";
            init.isPrimary = true;
        }

        /* (a contextmenu of a finger is a pointer event too, as in browsers) */
        const event = new (pointer || init.pointerType !== undefined ? PointerEvent : type == "wheel" ? WheelEvent : MouseEvent)(type, init);

        if (native.x >= 0) {
            /* Where the mouse is in the box of the target, from the inside of its borders */
            let at = this.offsetAt;

            if (at === null || at.native !== native || at.target !== target) {
                at = this.offsetAt = { native, target, point: this.pointIn(target, native) };
            }

            if (at.point !== null) {
                uievents.setOffset(event, at.point[0], at.point[1]);
            }
        }

        return events.fire(target, event);
    }


    /* The elements from |element| up to the root */
    chain(element) {
        const set = new Set();

        for (let node = element; node !== null && node[s_NodeType] === ELEMENT_NODE; node = node[s_Parent]) {
            set.add(node);
        }

        return set;
    }

    setState(name, before, after) {
        for (const element of before) {
            if (!after.has(element)) {
                this.state(element, name);
            }
        }

        for (const element of after) {
            if (!before.has(element)) {
                this.state(element, name);
            }
        }
    }

    hoverTo(target, native) {
        const old = this.hover;

        if (old === target) {
            return;
        }

        const before = this.hovered;
        const after = this.chain(target);
        const boundary = { bubbles: false, cancelable: false };

        this.hover = target;
        this.hovered = after;
        this.setState("hover", before, after);

        if (old !== null) {
            this.fire(old, "pointerout", native, { relatedTarget: target });
            this.fire(old, "mouseout", native, { relatedTarget: target });

            for (const element of before) {
                if (!after.has(element)) {
                    this.fire(element, "pointerleave", native, Object.assign({ relatedTarget: target }, boundary));
                    this.fire(element, "mouseleave", native, Object.assign({ relatedTarget: target }, boundary));
                }
            }
        }

        this.fire(target, "pointerover", native, { relatedTarget: old });
        this.fire(target, "mouseover", native, { relatedTarget: old });

        for (const element of [...after].reverse()) {
            if (!before.has(element)) {
                this.fire(element, "pointerenter", native, Object.assign({ relatedTarget: old }, boundary));
                this.fire(element, "mouseenter", native, Object.assign({ relatedTarget: old }, boundary));
            }
        }
    }

    /* The button of the mouse was pressed on |target| : the focus goes there, and the caret when it's a text field */
    press(target, native) {
        const element = focusing.focusableFrom(target);

        if (element === null) {
            const active = focusing.activeOf(this.doc);

            if (active !== null) {
                focusing.blur(active);
            }

            return;
        }

        const box = element[s_Box];
        /*
            A field typed in whose caret and selection the system shows (iOS) : its own gestures place the
            caret, select, and move the handles ; a press here would put the caret under the finger
        */
        const system = focusing.activeOf(this.doc) === element && box !== undefined
                       && box.field !== null && box.field !== undefined && box.field.system === true;

        focusing.focus(element, "mouse");

        if (!system && focusing.activeOf(this.doc) === element && focusing.isTextField(element) && box !== undefined
            ) {
            this.selecting = {
                box, clicks: this.clicks,
                anchor: editing.press(element, this.offsetIn(box, native), this.clicks, Boolean(native.shiftKey))
            };
        }
    }

    /* In a control that is disabled : its presses and its clicks aren't told, its other events are */
    muted(target) {
        for (let node = target; node !== null && node[s_NodeType] === ELEMENT_NODE; node = node[s_Parent]) {
            if (disableable.has(node[s_Local]) && selectors.isDisabled(node)) {
                return true;
            }
        }

        return false;
    }

    mouse(type, native) {
        /* As on the web, what captured the mouse has all of it : its moves, its release, the hover, the click */
        const holder = this.mouseCapture(native);
        /* (the wheel isn't of the pointer : it's for what is under it, whoever has the rest) */
        const captured = type === "mousewheel" ? null : holder;
        const target = captured || this.targetOf(native);

        if (target === null) {
            return;
        }

        const button = Math.max((native.which | 0) - 1, 0);
        const send = this.muted(target) ? () => true : (...args) => this.fire(...args);

        const bar = holder !== null ? null : this.tree.scrollBarEvent(type, native.x, native.y, button);

        this.onBar = bar !== null;

        if (bar !== null) {
            /* The document gets none of what is done to a bar (no focus, no click), only the hover */
            this.hoverTo(bar === this.tree.root ? this.doc.documentElement : bar.data, native);

            return;
        }

        if (holder === null || captured !== null) {
            this.hoverTo(target, native);
        }

        switch (type) {
            case "mousemove":
                this.fire(target, "pointermove", native);
                this.fire(target, "mousemove", native);

                if (this.selecting !== null) {
                    const { box, anchor, clicks } = this.selecting;

                    if (!(this.buttons & 1)) {
                        this.selecting = null;
                    } else {
                        editing.drag(box.node, anchor, this.offsetIn(box, native), clicks);
                    }
                }
                break;
            case "mousedown": {
                const now = performance.now();

                /*
                    How many clicks in a row : presses that follow each other at the same place. One a
                    bit further starts something else (a selection made right after a click).
                */
                const near = Math.abs(native.x - this.downX) <= 4 && Math.abs(native.y - this.downY) <= 4;

                this.clicks = now - this.lastClick < 500 && this.down === target && near ? this.clicks + 1 : 1;
                this.lastClick = now;
                this.downX = native.x;
                this.downY = native.y;
                this.buttons |= 1 << (button == 1 ? 2 : (button == 2 ? 1 : 0));
                this.down = target;

                const active = this.chain(target);

                this.setState("active", this.active, active);
                this.active = active;

                this.fire(target, "pointerdown", native, { button, detail: this.clicks });

                focusing.usingKeyboard(false);

                if (send(target, "mousedown", native, { button, detail: this.clicks }) && button == 0) {
                    if (native.touch) {
                        /*
                            A finger gives the focus when it's lifted from a tap, as on the phones : one that
                            scrolls neither focuses the field it came down on nor takes the focus (and the
                            keyboard) from the one typed in
                        */
                        this.tapped = target;
                    } else {
                        this.press(target, native);
                    }
                }
                break;
            }
            case "mouseup": {
                const down = this.down;

                this.buttons &= ~(1 << (button == 1 ? 2 : (button == 2 ? 1 : 0)));
                this.selecting = null;
                this.setState("active", this.active, new Set());
                this.active = new Set();

                /*
                    A finger that pressed something and then scrolled what it's in : the press is
                    let go and nothing is clicked. "pointercancel" is what the web says then.
                */
                const cancelled = Boolean(native.cancelled);
                const tapped = this.tapped;

                this.tapped = null;

                if (cancelled && native.touch) {
                    /* What the finger pressed scrolls instead : its pointer is cancelled, its touch goes on */
                    this.cancelPointer();
                }

                /* The tap of a finger (see "mousedown") : the focus, before the click, as the phones give it */
                if (!cancelled && this.pressedLong !== true && tapped !== null && tapped.isConnected) {
                    this.press(tapped, native);
                    this.selecting = null;
                }

                this.fire(target, cancelled ? "pointercancel" : "pointerup", native, { button, detail: this.clicks });

                if (this.buttons === 0) {
                    this.releaseCapture(null, 1);
                }

                send(target, "mouseup", native, { button, detail: this.clicks });

                /* A finger that leaves isn't a mouse that stays where it is : there is no pointer anymore */
                const gone = cancelled || Boolean(native.touch);

                /* A long press showed a menu (longPress()) : its release clicks nothing */
                const pressedLong = this.pressedLong === true && Boolean(native.touch);

                this.pressedLong = false;

                this.lifted = null;
                this.clicked = null;

                if (!cancelled && !pressedLong && (captured !== null ? captured.isConnected : down !== null && down.isConnected)) {
                    /*
                        A click is for what has both the element pressed and the one released, and for what
                        captured the pointer if something did (Pointer Events 3) : a button that is dragged isn't clicked
                    */
                    let common = target;

                    while (captured === null && common !== null && !common.contains(down)) {
                        common = common.parentElement;
                    }

                    this.clicked = captured;

                    if (common !== null) {
                        const click = this.muted(common) ? () => true : (...args) => this.fire(...args);

                        click(common, button == 2 ? "contextmenu" : (button == 0 ? "click" : "auxclick"), native,
                                  { button, detail: this.clicks });
                    }
                }

                if (gone) {
                    this.leave();
                } else if (captured !== null && this.buttons === 0) {
                    /* The mouse is on what is under it again */
                    this.hoverTo(this.targetOf(native), native);
                }
                break;
            }
            case "dblclick":
                if (this.clicked === null) {
                    send(target, "dblclick", native, { detail: 2 });
                } else if (this.clicked.isConnected && !this.muted(this.clicked)) {
                    this.fire(this.clicked, "dblclick", native, { detail: 2 });
                }
                break;
            case "mousewheel": {
                const box = target[s_Box];

                /* In points, as the system says them (its acceleration, its momentum) : not whole numbers */
                const dx = Number(native.xrel) || 0, dy = Number(native.yrel) || 0;

                if (this.fire(target, "wheel", native, { deltaX: -dx, deltaY: -dy, deltaMode: 0 })
                    && !native.ctrlKey && box !== undefined && box.field !== null) {
                    /* The text of a field is scrolled : paintField() keeps it in its limits */
                    box.field.x -= dx;
                    box.field.y -= dy;
                    box.canvas.requestPaint();
                }
                break;
            }
        }
    }
    /* }}} */
}

let main = null;

/* {{{ What elements tell of how they are scrolled */
/* The node that says how an element is scrolled : the one of the window for the root element */
function scrollerOf(element) {
    if (main === null) {
        return null;
    }

    const native = element === main.doc.documentElement ? main.tree.root : element[s_Display];

    return native === undefined ? null : native;
}

/* The arguments of scrollTo() and scrollBy() : [left, top] */
function scrollArguments(args) {
    if (args.length === 1 && args[0] !== null && typeof args[0] == "object") {
        return [args[0].left === undefined ? undefined : Number(args[0].left),
                args[0].top === undefined ? undefined : Number(args[0].top)];
    }

    return [args.length > 0 ? Number(args[0]) : undefined, args.length > 1 ? Number(args[1]) : undefined];
}

/*
    What a script changed since the last frame counts : nidium is told of it here, and lays out when it's asked. A
    position that is set is kept in its limits after that layout, and "scrollTop = scrollHeight" is the end, with
    what was just added (DisplayNode::scrollTo()).
*/
function defineScrolling() {
    const settled = (element) => {
        const native = scrollerOf(element);

        if (native !== null) {
            main.tellSizes();
        }

        return native;
    };

    const size = (name) => ({
        get() {
            const native = settled(this);

            return native === null ? 0 : native[name];
        },
        enumerable: true, configurable: true
    });

    const position = (name) => ({
        get() {
            const native = settled(this);

            return native === null ? 0 : native[name];
        },
        set(value) {
            const native = settled(this);

            if (native !== null) {
                native[name] = Number(value);
            }
        },
        enumerable: true, configurable: true
    });

    const scrollTo = function scrollTo(...args) {
        const native = settled(this);

        if (native !== null) {
            native.scrollTo(...scrollArguments(args));
        }
    };

    Object.defineProperties(tree.Element.prototype, {
        scrollTop: position("scrollTop"),
        scrollLeft: position("scrollLeft"),
        scrollWidth: size("scrollWidth"),
        scrollHeight: size("scrollHeight"),
        clientWidth: size("clientWidth"),
        clientHeight: size("clientHeight"),
        scrollTo: { value: scrollTo, writable: true, enumerable: true, configurable: true },
        scrollIntoView: {
            value: function scrollIntoView(arg = true) {
                const positions = ["start", "center", "end", "nearest"];
                let block = "start", inline = "nearest";

                if (arg === false) {
                    block = "end";
                } else if (arg !== null && typeof arg == "object") {
                    block = positions.includes(arg.block) ? arg.block : "start";
                    inline = positions.includes(arg.inline) ? arg.inline : "nearest";
                }

                if (main !== null && this.isConnected) {
                    main.scrollIntoView(this, block, inline);
                }
            },
            writable: true, enumerable: true, configurable: true
        },
        scroll: { value: scrollTo, writable: true, enumerable: true, configurable: true },
        setPointerCapture: {
            value: function setPointerCapture(pointerId) {
                if (main !== null) {
                    main.setCapture(this, pointerId);
                }
            },
            writable: true, enumerable: true, configurable: true
        },
        releasePointerCapture: {
            value: function releasePointerCapture(pointerId) {
                if (main !== null) {
                    main.releaseCapture(this, pointerId);
                }
            },
            writable: true, enumerable: true, configurable: true
        },
        hasPointerCapture: {
            value: function hasPointerCapture(pointerId) {
                return main !== null && main.capturedBy(Number(pointerId)) === this;
            },
            writable: true, enumerable: true, configurable: true
        },
        scrollBy: {
            value: function scrollBy(...args) {
                const native = scrollerOf(this);

                if (native !== null) {
                    const [left, top] = scrollArguments(args);

                    native.scrollTo(left === undefined ? undefined : native.scrollLeft + left,
                                    top === undefined ? undefined : native.scrollTop + top);
                }
            },
            writable: true, enumerable: true, configurable: true
        }
    });
}
/* }}} */

/* Displays |doc| in the window */
function install(doc) {
    baseURL = doc.baseURI || doc.URL;

    main = new Display(doc, sheets.stylesOf(doc));
    defineScrolling();
    geometry.install(doc, {
        node: (element) => element[s_Display], root: main.tree.root,
        /* Everything is styled, or nidium only knows what to style : it does before it lays out */
        settle: () => main.settleStyles(), tell: () => main.tellSizes()
    });

    /* The fingers of a touch screen */
    windowing.hooks.finger = (native) => main.finger(native);
    windowing.hooks.media = () => sheets.updateMediaQueryLists();

    /* What the focus and the text fields ask */
    focusing.hooks.rendered = (element) => main.rendered(element);
    editing.hooks.reveal = (element) => main.reveal(element);
    editing.hooks.paragraph = (element) => {
        const box = element[s_Box];

        return box === undefined ? null : main.fieldPlace(box).paragraph;
    };

    globalThis.addEventListener("focus", () => main.activate(true));
    globalThis.addEventListener("blur", () => main.activate(false));

    /* Called by nidium when the mouse leaves the window */
    globalThis._onmouseleave = () => {
        try {
            main.leave();
        } catch (e) {
            events.report(e);
        }
    };

    installHooks();

    return main;
}

/* What each frame calls : before the layout, and after it */
function installHooks() {
    Object.defineProperty(globalThis, "_onbeforelayout", {
        /* Returns true when it had nothing to do: the frame doesn't run again because of it */
        value: () => {
            try {
                return main.flush() === true;
            } catch (e) {
                events.report(e);
                return false;
            }
        },
        writable: true, configurable: true, enumerable: false
    });

    Object.defineProperty(globalThis, "_onafterlayout", {
        value: () => {
            try {
                return main.place();
            } catch (e) {
                events.report(e);
                return false;
            }
        },
        writable: true, configurable: true, enumerable: false
    });
}

export { install, Display };
