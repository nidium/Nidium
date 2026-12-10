/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What displays a document. Each element that has a box gets a canvas of
    nidium : Yoga lays it out from its computed style (canvas.setLayout()),
    and it only paints (a "paint" listener, a context) if it has a
    background, a border or text. The engine of the styles tells what
    changed; everything is applied once per frame, before the layout
    (flush(), called by the "_onbeforelayout" hook of the window).

    This is not the layout of CSS, only what the flexbox of Yoga can do :
    - a flex container is one;
    - a block is a column whose children are stretched, or, when it only
      has text and inline boxes, a row that wraps : a line of text that
      breaks between boxes, not inside them (but text, see below);
    - grids, floats and tables aren't laid out (a table row is a row).

    Text is temporary (a text library will replace it) : each text node is a
    canvas of the size of its text on one line, which breaks its text in
    lines when it's painted narrower than that, and gets its height then
    (one frame later).
*/

const tree = require("./tree.js");
const html = require("./html.js");
const css = require("./css.js");
const values = require("./cssvalues.js");
const cascade = require("./cascade.js");
const selectors = require("./selectors.js");
const events = require("./events.js");
const uievents = require("./uievents.js");

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS, s_Data } = tree.symbols;
const { ELEMENT_NODE, TEXT_NODE, HTML_NS } = tree.constants;
const { getAttr } = tree.internals;
const { s_Value, s_Checked } = html.symbols;
const { valueOf, SUBTREE } = cascade;
const { MouseEvent, PointerEvent, WheelEvent } = uievents.interfaces;

const s_Box = Symbol("box");

/* How a box lays out its children */
const BLOCK = 0, INLINE = 1, FLEX = 2;

const inlineDisplays = new Set(["inline", "inline-block", "inline-flex", "inline-grid", "inline-table"]);
/* The elements that display something else than their children */
const leaves = new Set(["input", "textarea", "select", "img", "br", "hr", "canvas", "video", "audio", "iframe",
                        "object", "embed", "svg", "math", "progress", "meter"]);

/* {{{ Values */
/* A computed length for setLayout() : a number of pixels, "50%", "auto", or undefined for what Yoga can't take */
function length(value) {
    const last = value.charCodeAt(value.length - 1);

    if (last === 120 /* px */) {
        const number = parseFloat(value);

        return number === number ? number : undefined;
    }

    if (last === 37 /* % */) {
        return value;
    }

    return value === "auto" ? value : undefined;
}

function pixels(value) {
    const number = parseFloat(value);

    return number === number ? number : 0;
}

const colors = new Map();

/* A computed color as the canvas takes it, null when nothing would be drawn */
function paintColor(text) {
    let color = colors.get(text);

    if (color === undefined) {
        const parsed = values.parseColor(text);

        color = parsed === null || parsed === values.CURRENT || !(parsed.a > 0) ? null
            : `rgba(${Math.round(parsed.r)}, ${Math.round(parsed.g)}, ${Math.round(parsed.b)}, ${parsed.a})`;

        if (colors.size > 4096) {
            colors.clear();
        }

        colors.set(text, color);
    }

    return color;
}

/* Where text-align puts what isn't stretched */
function alignment(textAlign) {
    return textAlign === "center" ? "center" : (textAlign === "right" || textAlign === "end" ? "flex-end" : "flex-start");
}

function keyword(value, fallback) {
    return value === "normal" || value === "auto" ? fallback : value;
}
/* }}} */

/* {{{ Text */
const genericFonts = {
    "serif": "Times New Roman", "monospace": "Menlo", "ui-monospace": "Menlo", "cursive": "Apple Chancery",
    "sans-serif": "Helvetica Neue", "system-ui": "Helvetica Neue", "ui-sans-serif": "Helvetica Neue",
    "-apple-system": "Helvetica Neue", "blinkmacsystemfont": "Helvetica Neue"
};

function fontFamily(list) {
    const first = values.split(list, ",")[0] || "sans-serif";
    const name = first.trim().replace(/^["']|["']$/g, "");

    return genericFonts[name.toLowerCase()] || name;
}

/* What text needs of the style of its parent : all of it is inherited, so it's kept with the inherited values */
function textStyleOf(style) {
    const inh = style.inh;
    let text = inh.text;

    if (text === undefined) {
        const size = inh.fontSize;
        const weight = valueOf(style, "font-weight");
        const height = valueOf(style, "line-height");
        const space = valueOf(style, "white-space");
        const bold = weight === "bold" || weight === "bolder" || parseInt(weight) >= 600;
        const italic = valueOf(style, "font-style") !== "normal";
        const family = fontFamily(valueOf(style, "font-family"));
        let lineHeight;

        if (height.endsWith("px")) {
            lineHeight = parseFloat(height);
        } else if (height.endsWith("%")) {
            lineHeight = size * parseFloat(height) / 100;
        } else {
            lineHeight = size * (parseFloat(height) || 1.2);
        }

        text = inh.text = {
            size, family, lineHeight: Math.round(lineHeight),
            fontStyle: bold ? (italic ? "bold italic" : "bold") : (italic ? "italic" : "normal"),
            font: `${size}|${family}|${bold}|${italic}`,
            color: paintColor(inh.color),
            align: valueOf(style, "text-align"),
            pre: space === "pre" || space === "pre-wrap" || space === "break-spaces",
            transform: valueOf(style, "text-transform"),
            hidden: valueOf(style, "visibility") !== "visible"
        };
    }

    return text;
}

let measurer = null;
let measurerFont = "";
const widths = new Map();

function setFont(ctx, text) {
    ctx.fontSize = text.size;
    ctx.fontFamily = text.family;
    ctx.fontStyle = text.fontStyle;
}

function measurerFor(text) {
    if (measurer === null) {
        measurer = new Canvas(1, 1).getContext("2d");
    }

    if (measurerFont !== text.font) {
        setFont(measurer, text);
        measurerFont = text.font;
    }

    return measurer;
}

function textWidth(string, text) {
    const key = text.font + "|" + string;
    let width = widths.get(key);

    if (width === undefined) {
        width = measurerFor(text).measureText(string).width;

        if (widths.size > 20000) {
            widths.clear();
        }

        widths.set(key, width);
    }

    return width;
}
/* }}} */

/* {{{ Style to layout */
/* The content size of what has no children to give it one */
function intrinsicSize(node, style) {
    switch (node[s_Local]) {
        case "input": {
            const type = (getAttr(node, "type") || "text").toLowerCase();

            return type === "checkbox" || type === "radio" ? null : [150, textStyleOf(style).lineHeight];
        }
        case "textarea":
            return [180, textStyleOf(style).lineHeight * 2];
        case "select":
            return [100, textStyleOf(style).lineHeight];
        default:
            return null;
    }
}

/*
    What canvas.setLayout() takes, for a box that is a child of a box in the |itemOf| mode.
    |align| : where the text-align of its parent puts it, when it's on a line of its own.
*/
function layoutOf(style, itemOf, mode, node, align) {
    const display = style.display;
    const position = valueOf(style, "position");
    const absolute = position === "absolute" || position === "fixed";
    const out = { position, boxSizing: valueOf(style, "box-sizing") };

    if (display === "contents") {
        out.display = "contents";
        return out;
    }

    /* Its children */
    if (mode === FLEX) {
        out.flexDirection = valueOf(style, "flex-direction");
        out.flexWrap = valueOf(style, "flex-wrap");
        out.justifyContent = valueOf(style, "justify-content");
        out.alignItems = keyword(valueOf(style, "align-items"), "stretch");
        out.alignContent = keyword(valueOf(style, "align-content"), "stretch");
        out.rowGap = length(valueOf(style, "row-gap"));
        out.columnGap = length(valueOf(style, "column-gap"));
    } else if (mode === INLINE) {
        out.flexDirection = "row";
        out.flexWrap = "wrap";
        out.alignItems = "baseline";
        out.justifyContent = alignment(valueOf(style, "text-align"));
    } else if (display === "table-row") {
        out.flexDirection = "row";
    }

    /* Its size */
    if (display !== "inline") {
        out.width = length(valueOf(style, "width"));
        out.height = length(valueOf(style, "height"));
        out.minWidth = length(valueOf(style, "min-width"));
        out.minHeight = length(valueOf(style, "min-height"));
        out.maxWidth = length(valueOf(style, "max-width"));
        out.maxHeight = length(valueOf(style, "max-height"));

        const ratio = valueOf(style, "aspect-ratio");

        if (ratio !== "auto") {
            const parts = ratio.replace("auto", "").split("/");

            out.aspectRatio = parseFloat(parts[0]) / (parts.length > 1 ? parseFloat(parts[1]) : 1);
        }
    }

    out.marginTop = length(valueOf(style, "margin-top"));
    out.marginRight = length(valueOf(style, "margin-right"));
    out.marginBottom = length(valueOf(style, "margin-bottom"));
    out.marginLeft = length(valueOf(style, "margin-left"));
    out.paddingTop = length(valueOf(style, "padding-top"));
    out.paddingRight = length(valueOf(style, "padding-right"));
    out.paddingBottom = length(valueOf(style, "padding-bottom"));
    out.paddingLeft = length(valueOf(style, "padding-left"));

    const borders = bordersOf(style);

    if (borders !== null) {
        out.borderTopWidth = borders.top;
        out.borderRightWidth = borders.right;
        out.borderBottomWidth = borders.bottom;
        out.borderLeftWidth = borders.left;
    }

    if (position !== "static") {
        out.top = length(valueOf(style, "top"));
        out.right = length(valueOf(style, "right"));
        out.bottom = length(valueOf(style, "bottom"));
        out.left = length(valueOf(style, "left"));
    }

    if (valueOf(style, "overflow-x") !== "visible" || valueOf(style, "overflow-y") !== "visible") {
        out.overflow = "hidden";
    }

    if (node !== null) {
        const size = intrinsicSize(node, style);

        if (size !== null) {
            const outer = out.boxSizing === "border-box";

            if (out.width === undefined || out.width === "auto") {
                out.width = size[0] + (outer ? pixels(out.paddingLeft) + pixels(out.paddingRight)
                                               + (borders === null ? 0 : borders.left + borders.right) : 0);
            }

            if (out.height === undefined || out.height === "auto") {
                out.height = size[1] + (outer ? pixels(out.paddingTop) + pixels(out.paddingBottom)
                                                + (borders === null ? 0 : borders.top + borders.bottom) : 0);
            }
        }
    }

    /* In its parent */
    if (absolute) {
        return out;
    }

    if (itemOf === FLEX) {
        out.flexGrow = parseFloat(valueOf(style, "flex-grow")) || 0;
        out.flexShrink = parseFloat(valueOf(style, "flex-shrink"));
        out.flexBasis = length(valueOf(style, "flex-basis"));
        out.alignSelf = valueOf(style, "align-self");
    } else if (itemOf === BLOCK) {
        /* A block is as high as what it contains */
        out.flexShrink = 0;

        if (display === "table-cell") {
            out.flexGrow = 1;
            out.flexShrink = 1;

            if (out.width === undefined || out.width === "auto") {
                out.flexBasis = 0;
            }
        } else if (inlineDisplays.has(display)) {
            out.alignSelf = align;
        }
    } else {
        out.flexShrink = out.width === undefined || out.width === "auto" ? 1 : 0;

        if (out.maxWidth === undefined) {
            out.maxWidth = "100%";
        }
    }

    return out;
}

/* The widths of the borders that are drawn, null without any */
function bordersOf(style) {
    let borders = style.borders;

    if (borders === undefined) {
        const width = (side) => {
            const kind = valueOf(style, `border-${side}-style`);

            return kind === "none" || kind === "hidden" ? 0 : pixels(valueOf(style, `border-${side}-width`));
        };
        const top = width("top"), right = width("right"), bottom = width("bottom"), left = width("left");

        borders = style.borders = top + right + bottom + left > 0 ? { top, right, bottom, left } : null;
    }

    return borders;
}

/* What a box paints of itself, null for nothing */
function paintOf(style) {
    let paint = style.paint;

    if (paint === undefined) {
        const background = paintColor(valueOf(style, "background-color"));
        const borders = bordersOf(style);
        const radius = valueOf(style, "border-top-left-radius");
        const visible = valueOf(style, "visibility") === "visible";
        let colors = null;

        if (borders !== null) {
            colors = ["top", "right", "bottom", "left"].map((side) => paintColor(valueOf(style, `border-${side}-color`)));
        }

        paint = style.paint = !visible || (background === null && borders === null) ? null : {
            background, borders, colors,
            radius: parseFloat(radius) || 0,
            radiusPercent: radius.indexOf("%") != -1,
            uniform: borders !== null && borders.top === borders.right && borders.top === borders.bottom
                     && borders.top === borders.left && colors[0] === colors[1] && colors[0] === colors[2]
                     && colors[0] === colors[3]
        };
    }

    return paint;
}
/* }}} */

class Display {
    constructor(doc, engine) {
        const canvas = new Canvas();

        this.doc = doc;
        this.engine = engine;
        /* The boxes whose children have to be looked at again */
        this.structure = new Set();
        this.width = -1;
        this.height = -1;
        this.background = null;
        this.propagated = null;

        /* Mouse */
        this.hover = null;
        this.hovered = new Set();
        this.active = new Set();
        this.down = null;
        this.buttons = 0;
        this.clicks = 0;
        this.lastClick = 0;

        canvas.ownSurface = false;
        canvas.setLayout({ width: "100%", height: "100%", overflow: "hidden" });
        canvas.addEventListener("paint", () => this.paintViewport());

        /* The box of the document : the window */
        this.root = this.createBox(doc, canvas);
        this.root.holder = this.root;

        doc.addToRootCanvas(canvas);

        engine.listener = this;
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

        this.structure.add(this.root);
    }

    /* {{{ Boxes */
    createBox(node, canvas = new Canvas()) {
        const box = {
            node, canvas,
            /* The computed style of an element, null for text and for the document */
            style: null,
            /* The box whose canvas has this one, null when it isn't displayed */
            holder: null,
            children: [],
            mode: BLOCK,
            /* The box of the parent, and its mode, the layout was made for */
            parent: null, itemOf: -1,
            leaf: false, inlineLevel: false, outOfFlow: false,
            /* The layout has to be given to the canvas, the box left the tree and may come back, or is gone */
            dirty: true, stale: false, dead: false,
            painter: false, opacity: 1,
            /* Text : what is displayed of the data of the node, on how many lines */
            raw: null, edges: 0, text: "", textStyle: null, underline: 0, width: 0, lines: 1
        };

        canvas.ownSurface = false;
        canvas[s_Box] = box;
        node[s_Box] = box;

        return box;
    }

    boxOf(node) {
        return node === this.doc ? this.root : node[s_Box];
    }

    detach(box) {
        if (box.holder !== null) {
            box.canvas.removeFromParent();
            box.holder = null;
        }
    }

    /* The box and the ones inside are forgotten (display: none) */
    drop(box) {
        this.detach(box);
        box.dead = true;
        box.node[s_Box] = undefined;
        this.structure.delete(box);

        for (const child of box.children) {
            if (!child.dead) {
                this.drop(child);
            }
        }

        box.children = [];
    }

    /* The canvas paints from now on */
    paints(box) {
        if (!box.painter) {
            box.painter = true;
            box.canvas.addEventListener("paint", () => this.paint(box));
        }

        box.canvas.requestPaint();
    }

    /*
        Computes the style of an element and gives it a box, or takes its box away.
        |level| : 2 computes everything under it again, 0 only what depends on what changed.
        |fromSync| : called for the children of |parentBox|, which lays them out and orders them after.
    */
    update(node, parentBox, level, fromSync) {
        const style = this.engine.compute(node, parentBox.style);
        let box = node[s_Box];

        if (style.display === "none") {
            if (box !== undefined) {
                this.drop(box);

                if (!fromSync) {
                    this.structure.add(parentBox);
                }
            }

            return null;
        }

        const created = box === undefined;

        if (created) {
            box = this.createBox(node);
            box.leaf = node[s_NS] !== HTML_NS || leaves.has(node[s_Local]);
        }

        const old = box.style;
        const stale = box.stale;

        box.stale = false;

        if (old !== style) {
            const display = style.display;
            const position = valueOf(style, "position");
            const inlineLevel = inlineDisplays.has(display);
            const outOfFlow = position === "absolute" || position === "fixed";
            const flex = display === "flex" || display === "inline-flex";

            if (!fromSync && (created || inlineLevel !== box.inlineLevel || outOfFlow !== box.outOfFlow)) {
                this.structure.add(parentBox);
            }

            box.style = style;
            box.inlineLevel = inlineLevel;
            box.outOfFlow = outOfFlow;
            box.mode = flex ? FLEX : (box.mode === FLEX ? BLOCK : box.mode);
            box.dirty = true;

            const opacity = parseFloat(valueOf(style, "opacity"));

            if (opacity !== box.opacity) {
                box.canvas.opacity = box.opacity = opacity;
            }

            if (box.painter || paintOf(style) !== null || box.leaf) {
                this.paints(box);
            }
        } else if (stale && !fromSync) {
            this.structure.add(parentBox);
        }

        if (!box.leaf) {
            if (level === 2 || stale) {
                this.syncChildren(box, 2);
            } else if (old !== style) {
                this.syncChildren(box, created ? 0 : 1);
            }
        }

        if (box.dirty && !fromSync && !this.structure.has(parentBox)) {
            this.layout(box, parentBox);
        }

        return box;
    }

    /*
        The boxes of the children of the node of |box|, in the order of the document.
        |level| : 0 for the children that have no box yet, 1 computes the style of each child again,
        2 the styles of everything under it.
    */
    syncChildren(box, level) {
        this.structure.delete(box);

        if (box.leaf) {
            return;
        }

        const list = [];
        let inline = true;
        let texts = false;

        for (let node = box.node[s_First]; node !== null; node = node[s_Next]) {
            const type = node[s_NodeType];

            if (type === ELEMENT_NODE) {
                let child = node[s_Box];

                if (child === undefined || level > 0 || child.stale) {
                    child = this.update(node, box, level === 2 ? 2 : 0, true);

                    if (child === null) {
                        continue;
                    }
                }

                if (!child.outOfFlow && !child.inlineLevel) {
                    inline = false;
                }

                list.push(child);
            } else if (type === TEXT_NODE && box !== this.root) {
                texts = true;
                list.push(node);
            }
        }

        let mode = box.mode;

        if (box !== this.root && mode !== FLEX) {
            mode = inline && list.length > 0 && box.style.display !== "table-row" ? INLINE : BLOCK;

            if (mode !== box.mode) {
                box.mode = mode;
                box.dirty = true;
            }
        }

        if (texts) {
            let count = 0;

            for (let i = 0; i < list.length; i++) {
                let item = list[i];

                if (item[s_NodeType] === TEXT_NODE) {
                    item = this.textBox(item, box, mode, (count == 0 ? 1 : 0) | (i == list.length - 1 ? 2 : 0));

                    if (item === null) {
                        continue;
                    }
                }

                list[count++] = item;
            }

            list.length = count;
        }

        for (let i = 0; i < list.length; i++) {
            const child = list[i];

            if (child.dirty || child.itemOf !== mode || child.parent !== box) {
                this.layout(child, box);
            }
        }

        this.order(box, list);
    }

    /* Puts the canvases of |list| in the one of |box|, in this order, moving as few as possible */
    order(box, list) {
        const old = box.children;
        const canvas = box.canvas;
        let moved = null;
        let j = 0;

        for (let i = 0; i < list.length; i++) {
            const child = list[i];

            while (j < old.length && (old[j].holder !== box || (moved !== null && moved.has(old[j])))) {
                j++;
            }

            if (j < old.length && old[j] === child) {
                j++;
                continue;
            }

            if (child.holder === box) {
                /* It was further in the list */
                if (moved === null) {
                    moved = new Set();
                }

                moved.add(child);
            }

            if (j < old.length) {
                canvas.insertBefore(child.canvas, old[j].canvas);
            } else {
                canvas.add(child.canvas);
            }

            child.holder = box;
        }

        box.children = list;
    }

    /* The box of a text node of the node of |box|, null when it displays nothing */
    textBox(node, box, mode, edges) {
        const style = textStyleOf(box.style);
        const decoration = valueOf(box.style, "text-decoration-line");
        /* 1 : a line under the text, 2 : a line through it */
        const underline = (decoration.indexOf("underline") != -1 ? 1 : 0) | (decoration.indexOf("line-through") != -1 ? 2 : 0);
        let child = node[s_Box];

        if (child !== undefined && child.raw === node[s_Data] && child.textStyle === style && child.edges === edges
            && child.itemOf === mode && child.underline === underline) {
            return child;
        }

        let text = node[s_Data];

        if (!style.pre) {
            text = text.replace(/[ \t\n\r\f]+/g, " ");

            if (mode !== INLINE) {
                text = text.trim();
            } else {
                /* At the start and at the end of the line of its parent */
                if ((edges & 1) && text.charCodeAt(0) === 32) {
                    text = text.substring(1);
                }

                if ((edges & 2) && text.charCodeAt(text.length - 1) === 32) {
                    text = text.substring(0, text.length - 1);
                }
            }
        }

        if (text === "") {
            if (child !== undefined) {
                this.detach(child);
                child.dead = true;
                node[s_Box] = undefined;
            }

            return null;
        }

        if (style.transform === "uppercase") {
            text = text.toUpperCase();
        } else if (style.transform === "lowercase") {
            text = text.toLowerCase();
        }

        if (child === undefined) {
            child = this.createBox(node);
            child.leaf = true;
            child.inlineLevel = true;
        }

        child.raw = node[s_Data];
        child.edges = edges;
        child.underline = underline;

        if (child.text !== text || child.textStyle !== style) {
            child.text = text;
            child.textStyle = style;
            child.lines = 1;

            if (style.pre) {
                const lines = text.split("\n");

                child.lines = lines.length;
                child.width = Math.max(...lines.map((line) => textWidth(line, style)));
            } else {
                child.width = textWidth(text, style);
            }

            child.dirty = true;
        }

        this.paints(child);

        return child;
    }

    /* Gives Yoga the style of a box, as a child of |parent| */
    layout(box, parent) {
        const style = box.style;
        const itemOf = parent.mode;
        const align = parent.style === null ? "flex-start" : alignment(textStyleOf(parent.style).align);

        box.dirty = false;
        box.parent = parent;
        box.itemOf = itemOf;

        if (style === null) {
            /* Text */
            const text = box.textStyle;

            box.canvas.setLayout({
                width: Math.ceil(box.width), height: box.lines * text.lineHeight, maxWidth: "100%",
                flexShrink: itemOf === BLOCK ? 0 : 1, alignSelf: itemOf === BLOCK ? alignment(text.align) : undefined
            });

            return;
        }

        if (box.leaf && leaves.has(box.node[s_Local])) {
            /* Its size also depends on the element */
            if (box.node[s_Local] === "br" && style.display === "inline") {
                box.canvas.setLayout({ width: "100%", height: 0 });
            } else {
                box.canvas.setLayout(layoutOf(style, itemOf, box.mode, box.node, align));
            }

            return;
        }

        /* Boxes that have the same style share what Yoga is given : it's read once, on a canvas kept for that */
        const key = itemOf * 2 + (box.mode === INLINE ? 1 : 0)
                    + (itemOf === BLOCK && box.inlineLevel ? (align === "center" ? 6 : (align === "flex-end" ? 12 : 0)) : 0);
        let templates = style.layouts;

        if (templates === undefined) {
            templates = style.layouts = [];
        }

        let template = templates[key];

        if (template === undefined) {
            template = templates[key] = new Canvas();
            template.setLayout(layoutOf(style, itemOf, box.mode, null, align));
        }

        box.canvas.setLayout(template);
    }
    /* }}} */

    /* {{{ What the engine of the styles and the document tell */
    stylesChanged() {
    }

    inserted(node, parent) {
        const box = this.boxOf(parent);

        if (box !== undefined) {
            this.structure.add(box);
        }
    }

    removed(node, parent) {
        const box = node[s_Box];

        if (box !== undefined) {
            /* Kept with what it contains : a node that is moved comes back */
            this.detach(box);
            box.stale = true;
        }

        const parentBox = this.boxOf(parent);

        if (parentBox !== undefined) {
            this.structure.add(parentBox);
        }
    }

    text(node) {
        const parent = node[s_Parent];
        const box = parent === null ? undefined : this.boxOf(parent);

        if (box !== undefined) {
            this.structure.add(box);
        }
    }

    attribute(element, attr, oldValue, value) {
        const box = element[s_Box];

        if (box !== undefined && box.leaf) {
            if (box.parent !== null) {
                this.layout(box, box.parent);
            }

            box.canvas.requestPaint();
        }
    }

    control(element) {
        const box = element[s_Box];

        if (box !== undefined) {
            box.canvas.requestPaint();
        }
    }
    /* }}} */

    /* {{{ Once per frame */
    flush() {
        const engine = this.engine;
        const width = globalThis.innerWidth, height = globalThis.innerHeight;

        if (width !== this.width || height !== this.height) {
            const first = this.width == -1;

            this.width = width;
            this.height = height;

            if (!first) {
                /* What depends on the size of the window : media queries, vw and vh */
                engine.reset();
                css.updateMediaQueryLists();
                events.fire(globalThis, new events.Event("resize"));
            }
        }

        if (!engine.everything && engine.pending.length == 0 && this.structure.size == 0) {
            return;
        }

        const pending = engine.pending;
        const everything = engine.everything;

        engine.pending = [];
        engine.everything = false;

        if (everything) {
            this.syncChildren(this.root, 2);
        } else {
            for (let i = 0; i < pending.length; i += 2) {
                const element = pending[i];
                const parent = element[s_Parent];
                const parentBox = parent === null ? undefined : this.boxOf(parent);

                if (parentBox !== undefined && !parentBox.dead && !parentBox.leaf) {
                    this.update(element, parentBox, pending[i + 1] >= SUBTREE ? 2 : 0, false);
                }
            }
        }

        for (const box of this.structure) {
            /* A box that left the tree is looked at when it comes back */
            if (!box.dead && !box.stale) {
                this.syncChildren(box, 0);

                if (box.dirty && box.parent !== null) {
                    this.layout(box, box.parent);
                }
            }
        }

        this.structure.clear();
        this.updateBackground();
    }

    /* The background of the root element (or of the body) is the one of the window */
    updateBackground() {
        const root = this.doc.documentElement;
        const body = this.doc.body;
        let from = null;
        let color = null;

        for (const element of [root, body]) {
            const box = element === null ? undefined : element[s_Box];

            if (box !== undefined && !box.dead && color === null) {
                const paint = paintOf(box.style);

                if (paint !== null && paint.background !== null) {
                    color = paint.background;
                    from = box;
                }
            }
        }

        if (from !== this.propagated) {
            if (this.propagated !== null && !this.propagated.dead) {
                this.propagated.canvas.requestPaint();
            }

            this.propagated = from;
        }

        if (color !== this.background) {
            this.background = color;
            this.root.canvas.requestPaint();
        }
    }
    /* }}} */

    /* {{{ Painting */
    paintViewport() {
        const canvas = this.root.canvas;
        const ctx = canvas.getContext("2d");
        const { width, height } = canvas.getDimensions();

        canvas.clear();
        ctx.fillStyle = this.background === null ? "#ffffff" : this.background;
        ctx.fillRect(0, 0, width, height);
    }

    paint(box) {
        if (box.dead) {
            return;
        }

        const canvas = box.canvas;
        const ctx = canvas.getContext("2d");
        const { width, height } = canvas.getDimensions();

        canvas.clear();

        if (box.style === null) {
            this.paintText(box, ctx, width);
            return;
        }

        const paint = paintOf(box.style);

        if (paint !== null) {
            let radius = paint.radiusPercent ? Math.min(width, height) * paint.radius / 100 : paint.radius;

            radius = Math.min(radius, width / 2, height / 2);

            if (paint.background !== null && box !== this.propagated) {
                ctx.fillStyle = paint.background;
                ctx.fillRect(0, 0, width, height, radius, radius);
            }

            const borders = paint.borders;

            if (borders !== null) {
                if (paint.uniform) {
                    if (paint.colors[0] !== null) {
                        const line = borders.top;
                        const inner = Math.max(radius - line / 2, 0);

                        ctx.lineWidth = line;
                        ctx.strokeStyle = paint.colors[0];
                        ctx.strokeRect(line / 2, line / 2, width - line, height - line, inner, inner);
                    }
                } else {
                    const sides = [
                        [borders.top, 0, 0, width, borders.top], [borders.right, width - borders.right, 0, borders.right, height],
                        [borders.bottom, 0, height - borders.bottom, width, borders.bottom], [borders.left, 0, 0, borders.left, height]
                    ];

                    for (let i = 0; i < 4; i++) {
                        if (sides[i][0] > 0 && paint.colors[i] !== null) {
                            ctx.fillStyle = paint.colors[i];
                            ctx.fillRect(sides[i][1], sides[i][2], sides[i][3], sides[i][4]);
                        }
                    }
                }
            }
        }

        if (box.leaf) {
            this.paintControl(box, ctx, width, height);
        }
    }

    paintText(box, ctx, width) {
        const style = box.textStyle;
        let lines;

        if (style.pre) {
            lines = box.text.split("\n");
        } else if (width + 0.5 < box.width) {
            /* Narrower than its text : on several lines, and as high from the next frame */
            lines = measurerFor(style).breakText(box.text, width).lines;
        } else {
            lines = [box.text];
        }

        if (lines.length !== box.lines && !style.pre) {
            box.lines = lines.length;
            this.layout(box, box.parent);
            requestAnimationFrame(() => {});
        }

        if (style.hidden || style.color === null) {
            return;
        }

        setFont(ctx, style);
        ctx.fillStyle = style.color;
        ctx.textBaseline = "middle";

        for (let i = 0; i < lines.length; i++) {
            const y = i * style.lineHeight + style.lineHeight / 2;

            ctx.fillText(lines[i], 0, y);

            if (box.underline & 1) {
                ctx.fillRect(0, Math.round(y + style.size * 0.55), Math.min(width, textWidth(lines[i], style)), 1);
            }

            if (box.underline & 2) {
                ctx.fillRect(0, Math.round(y + style.size * 0.1), Math.min(width, textWidth(lines[i], style)), 1);
            }
        }
    }

    /* The value of a form control : just enough to see it, until the controls are done */
    paintControl(box, ctx, width, height) {
        const node = box.node;
        const local = node[s_Local];

        if (local !== "input" && local !== "textarea" && local !== "select") {
            return;
        }

        const style = textStyleOf(box.style);
        const type = local === "input" ? (getAttr(node, "type") || "text").toLowerCase() : local;

        if (type === "checkbox" || type === "radio") {
            if (node[s_Checked] && style.color !== null) {
                ctx.fillStyle = style.color;
                ctx.fillRect(3, 3, width - 6, height - 6, type === "radio" ? width : 1, type === "radio" ? width : 1);
            }

            return;
        }

        let text = local === "select" ? (node.selectedOptions[0] ? node.selectedOptions[0].text : "") : `${node.value}`;
        let color = style.color;

        if (text === "" && local !== "select") {
            text = getAttr(node, "placeholder") || "";
            color = "rgba(117, 117, 117, 1)";
        } else if (type === "password") {
            text = "•".repeat(text.length);
        }

        if (text === "" || color === null) {
            return;
        }

        const borders = bordersOf(box.style);
        const left = pixels(valueOf(box.style, "padding-left")) + (borders === null ? 0 : borders.left);

        setFont(ctx, style);
        ctx.fillStyle = color;
        ctx.textBaseline = "middle";

        if (local === "textarea") {
            const top = pixels(valueOf(box.style, "padding-top")) + (borders === null ? 0 : borders.top);

            text.split("\n").forEach((line, i) => {
                ctx.fillText(line, left, top + i * style.lineHeight + style.lineHeight / 2);
            });
        } else {
            ctx.fillText(text, left, height / 2);
        }
    }
    /* }}} */

    /* {{{ Mouse */
    /* The element under the mouse : the one of the canvas that got the event */
    targetOf(native) {
        const box = native.target ? native.target[s_Box] : undefined;
        let node = box === undefined || box.dead ? this.doc.documentElement : box.node;

        if (node === this.doc) {
            node = this.doc.documentElement;
        } else if (node !== null && node[s_NodeType] !== ELEMENT_NODE) {
            node = node[s_Parent];
        }

        return node !== null && node.isConnected ? node : this.doc.documentElement;
    }

    fire(target, type, native, options = {}) {
        const init = Object.assign({
            bubbles: true, cancelable: true, composed: true, view: globalThis, detail: 0,
            clientX: native.x, clientY: native.y, screenX: native.x, screenY: native.y, button: 0, buttons: this.buttons
        }, options);

        if (type.startsWith("pointer")) {
            init.pointerId = 1;
            init.pointerType = "mouse";
            init.isPrimary = true;

            return events.fire(target, new PointerEvent(type, init));
        }

        return events.fire(target, new (type == "wheel" ? WheelEvent : MouseEvent)(type, init));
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
                this.engine.state(element, name);
            }
        }

        for (const element of after) {
            if (!before.has(element)) {
                this.engine.state(element, name);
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

    mouse(type, native) {
        const target = this.targetOf(native);

        if (target === null) {
            return;
        }

        const button = Math.max((native.which | 0) - 1, 0);

        this.hoverTo(target, native);

        switch (type) {
            case "mousemove":
                this.fire(target, "pointermove", native);
                this.fire(target, "mousemove", native);
                break;
            case "mousedown": {
                const now = performance.now();

                /* How many clicks in a row */
                this.clicks = now - this.lastClick < 500 && this.down === target ? this.clicks + 1 : 1;
                this.lastClick = now;
                this.buttons |= 1 << (button == 1 ? 2 : (button == 2 ? 1 : 0));
                this.down = target;

                const active = this.chain(target);

                this.setState("active", this.active, active);
                this.active = active;

                this.fire(target, "pointerdown", native, { button, detail: this.clicks });
                this.fire(target, "mousedown", native, { button, detail: this.clicks });
                break;
            }
            case "mouseup": {
                const down = this.down;

                this.buttons &= ~(1 << (button == 1 ? 2 : (button == 2 ? 1 : 0)));
                this.setState("active", this.active, new Set());
                this.active = new Set();

                this.fire(target, "pointerup", native, { button, detail: this.clicks });
                this.fire(target, "mouseup", native, { button, detail: this.clicks });

                if (down !== null && down.isConnected) {
                    /* A click is for what has both the element pressed and the one released */
                    let common = target;

                    while (common !== null && !common.contains(down)) {
                        common = common.parentElement;
                    }

                    if (common !== null) {
                        this.fire(common, button == 2 ? "contextmenu" : (button == 0 ? "click" : "auxclick"), native,
                                  { button, detail: this.clicks });
                    }
                }
                break;
            }
            case "dblclick":
                this.fire(target, "dblclick", native, { detail: 2 });
                break;
            case "mousewheel":
                this.fire(target, "wheel", native, { deltaX: -(native.xrel | 0), deltaY: -(native.yrel | 0), deltaMode: 0 });
                break;
        }
    }
    /* }}} */
}

let main = null;

/* Displays |doc| in the window */
function install(doc) {
    main = new Display(doc, cascade.engineOf(doc));

    Object.defineProperty(globalThis, "_onbeforelayout", {
        value: () => {
            try {
                main.flush();
            } catch (e) {
                events.report(e);
            }
        },
        writable: true, configurable: true, enumerable: false
    });

    return main;
}

module.exports = { install, Display, s_Box };
