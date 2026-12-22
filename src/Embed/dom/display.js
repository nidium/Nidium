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
      as its box (DisplayNode.setCanvas()) : a field, an image, a <canvas>, a control, the layers of
      a background, a box that scrolls and its bar. To become native, one by one.

    This is not the layout of CSS, only what the flexbox of Yoga can do : a flex container is
    one, a block is a column, grids, floats and tables aren't laid out.
*/

import OS from "OS";
import * as tree from "./tree.js";
import * as html from "./html.js";
import * as sheets from "./stylesheets.js";
import * as selectors from "./selectors.js";
import * as events from "./events.js";
import * as uievents from "./uievents.js";
import * as focusing from "./focus.js";
import * as editing from "./editing.js";
import * as painting from "./paint.js";
import * as images from "./images.js";
import * as markup from "./markup.js";
import * as media from "./media.js";
import * as windowing from "./window.js";

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS, s_Data, s_Attrs } = tree.symbols;
const { ELEMENT_NODE, TEXT_NODE, HTML_NS } = tree.constants;
const { getAttr, following } = tree.internals;
const { s_Value, s_Checked } = html.symbols;
const { rawValue, selectionOf } = html.internals;
const { s_Edit } = editing.symbols;
const { valueOf } = sheets;
/* What reads computed values : lists, functions, colors */
const { values } = painting;
const { MouseEvent, PointerEvent, WheelEvent, Touch, TouchEvent } = uievents.interfaces;

/* How long a finger stays down for a long press (contextmenu), in ms : what Android takes */
const LONG_PRESS = 500;

const { s_Picture, s_Formats, s_Surface } = html.symbols;

const s_Box = Symbol("box");
/* On a canvas that tells when the wheel scrolls it */
const s_Scrolls = Symbol("scrolls");
/* What the URLs of the styles are relative to : the document that is displayed */
let baseURL = "about:blank";
/* On a canvas that is a part of a box (its bar, the surface of a <canvas>) : this box */
const s_PartOf = Symbol("partOf");
/* On the surface of a <canvas> : it was given its layout */
const s_Fit = Symbol("fit");
/* How wide the side of a box where its bar is : the mouse there is on the bar */
const LANE = 15;
/*
    What the canvases of the display get their context with : they are painted as a whole, so what is drawn is
    recorded and no canvas has a texture (a canvas that has its context doesn't read it)
*/
const RECORD = Object.freeze({ record: true });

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
/* caret-color as 0xRRGGBBAA, for the caret the system draws ; undefined for "auto" (its own tint) */
function caretColorOf(style) {
    const value = valueOf(style, "caret-color");
    const parsed = value === "auto" ? null : values.parseColor(value);

    if (parsed === null || parsed === values.CURRENT) {
        return undefined;
    }

    const channel = (v) => Math.max(Math.min(Math.round(v), 255), 0);

    return (channel(parsed.r) * 0x1000000) + channel(parsed.g) * 0x10000 + channel(parsed.b) * 0x100 + channel(parsed.a * 255);
}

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

/* }}} */

/* {{{ Text */
const genericFonts = {
    "serif": "Times New Roman", "monospace": "Menlo", "ui-monospace": "Menlo", "cursive": "Apple Chancery",
    "sans-serif": "Helvetica Neue", "system-ui": "Helvetica Neue", "ui-sans-serif": "Helvetica Neue",
    "-apple-system": "Helvetica Neue", "blinkmacsystemfont": "Helvetica Neue"
};

if (["mac", "osx", "darwin", "ios"].includes(`${OS.platform}`.toLowerCase())) {
    /* The font of the system (San Francisco) has no family that is listed : CoreText knows it by these names */
    for (const name of ["system-ui", "ui-sans-serif", "-apple-system", "blinkmacsystemfont"]) {
    genericFonts[name] = ".AppleSystemUIFont";
    }

    genericFonts["ui-monospace"] = ".AppleSystemUIFontMonospaced";
} else {
    /* fontconfig knows the generic names, not the fonts of macOS (ComputedDisplayStyle.cpp, Families()) */
    for (const name of Object.keys(genericFonts)) {
    genericFonts[name] = name.startsWith("ui-") ? name.slice(3) : name;
    }

    for (const name of ["system-ui", "ui-sans-serif", "-apple-system", "blinkmacsystemfont"]) {
    genericFonts[name] = "sans-serif";
    }
}

/* The fonts of a font-family, as the system (or document.loadFont()) names them */
function fontFamilies(list) {
    const families = [];

    for (const item of values.split(list, ",")) {
    const name = item.trim().replace(/^["']|["']$/g, "");

    if (name !== "") {
        families.push(genericFonts[name.toLowerCase()] || name);
    }
    }

    return families;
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
    const number = weight === "bold" || weight === "bolder" ? 700 : (weight === "lighter" ? 300 : (parseInt(weight) || 400));
    const italic = valueOf(style, "font-style") !== "normal";
    const families = fontFamilies(valueOf(style, "font-family"));
    const hidden = valueOf(style, "visibility") !== "visible";
    const color = hidden ? null : paintColor(inh.color);
    const options = { family: families, size, weight: number, italic, color: color === null ? 0 : color };
    /* In pixels, 0 for the one of the font */
    let lineHeight = 0;

    if (height.endsWith("px")) {
        lineHeight = parseFloat(height);
    } else if (height.endsWith("%")) {
        lineHeight = size * parseFloat(height) / 100;
    } else if (height !== "normal") {
        lineHeight = size * (parseFloat(height) || 0);
    }

    if (lineHeight > 0) {
        options.lineHeight = lineHeight;
    }

    const letters = parseFloat(valueOf(style, "letter-spacing"));
    const words = parseFloat(valueOf(style, "word-spacing"));

    if (letters) {
        options.letterSpacing = letters;
    }

    if (words) {
        options.wordSpacing = words;
    }

    const shadow = valueOf(style, "text-shadow");

    if (shadow !== "none" && !hidden) {
        const shadows = textShadows(shadow, inh.color);

        if (shadows.length > 0) {
            options.shadows = shadows;
        }
    }

    text = inh.text = {
        size, family: families[0] || "Helvetica Neue",
        lineHeight: Math.round(lineHeight > 0 ? lineHeight : size * 1.2),
        fontStyle: number >= 600 ? (italic ? "bold italic" : "bold") : (italic ? "italic" : "normal"),
        color, align: valueOf(style, "text-align"), hidden,
        /* White spaces : several are one, a new line is kept, lines aren't broken */
        collapse: space === "normal" || space === "nowrap" || space === "pre-line",
        newlines: space === "pre-line",
        nowrap: space === "nowrap" || space === "pre",
        transform: valueOf(style, "text-transform"),
        /* What TextStyle takes, and the ones made of it */
        options, plain: null, natives: null
    };
    }

    return text;
}

/* A text-shadow as TextStyle takes it : x, y, blur and color of each */
function textShadows(value, current) {
    const out = [];

    for (const item of values.split(value, ",")) {
    const numbers = [];
    let color = null;

    for (const part of values.split(item, " ")) {
        if (part === "") {
            continue;
        }

        if (/^[-+.\d]/.test(part)) {
            numbers.push(parseFloat(part) || 0);
        } else {
            color = paintColor(part);
        }
    }

    if (numbers.length >= 2) {
        out.push(numbers[0], numbers[1], numbers[2] || 0, color === null ? (paintColor(current) || 0) : color);
    }
    }

    return out;
}

/* The TextStyle of the text of a box, with the lines drawn on it, what is behind it and how far under its line it is */
function nativeStyle(text, decoration, background, shift) {
    if (decoration === null && background === null && shift === 0) {
    if (text.plain === null) {
        text.plain = new TextStyle(text.options);
    }

    return text.plain;
    }

    const key = `${decoration === null ? "" : decoration.key}|${background}|${shift}`;

    if (text.natives === null) {
    text.natives = new Map();
    }

    let native = text.natives.get(key);

    if (native === undefined) {
    const options = Object.assign({}, text.options);

    if (decoration !== null && !text.hidden) {
        options.decoration = decoration.lines;
        options.decorationColor = decoration.color;
        options.decorationStyle = decoration.kind;
    }

    if (background !== null && !text.hidden) {
        options.background = background;
    }

    if (shift !== 0) {
        options.baselineShift = shift;
    }

    native = new TextStyle(options);
    text.natives.set(key, native);
    }

    return native;
}

/* What Paragraph.begin() takes for the text of a box, and what tells two of them apart */
function paragraphOf(style) {
    let paragraph = style.paragraph;

    if (paragraph === undefined) {
    const text = textStyleOf(style);
    const align = text.align === "-webkit-center" ? "center" : (text.align === "match-parent" ? "start" : text.align);
    const clamp = parseInt(valueOf(style, "line-clamp"));
    const options = { align, rtl: valueOf(style, "direction") === "rtl", wrap: !text.nowrap };

    if (clamp > 0) {
        options.maxLines = clamp;
        options.ellipsis = "…";
    } else if (text.nowrap && valueOf(style, "overflow-x") !== "visible"
               && valueOf(style, "text-overflow").indexOf("ellipsis") != -1) {
        options.maxLines = 1;
        options.ellipsis = "…";
    }

    paragraph = style.paragraph = { options, key: `${align}|${options.rtl}|${options.wrap}|${options.maxLines}` };
    }

    return paragraph;
}

function setFont(ctx, text) {
    ctx.fontSize = text.size;
    ctx.fontFamily = text.family;
    ctx.fontStyle = text.fontStyle;
}
/* }}} */

/* {{{ Style to layout */
/* The content size of what has no children to give it one */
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

let ruler = null;

/* The width of a text on one line */
function textWidth(text, look) {
    if (ruler === null) {
    ruler = new Paragraph();
    }

    ruler.begin(nativeStyle(look, null, null, 0), { wrap: false });
    ruler.text(text);
    ruler.layout(100000);

    return Math.ceil(ruler.maxWidth);
}

function intrinsicSize(node, style) {
    switch (node[s_Local]) {
    case "input": {
        const type = (getAttr(node, "type") || "text").toLowerCase();
        const label = buttonLabel(node);

        if (label !== null) {
            return [textWidth(label, textStyleOf(style)), textStyleOf(style).lineHeight];
        }

        return type === "checkbox" || type === "radio" ? null : [150, textStyleOf(style).lineHeight];
    }
    case "textarea": {
        /* Its "cols" and "rows" : characters of a monospace font, and lines */
        const text = textStyleOf(style);
        const cols = parseInt(getAttr(node, "cols"), 10), rows = parseInt(getAttr(node, "rows"), 10);

        return [Math.ceil((cols > 0 ? cols : 20) * text.size * 0.6) + 20, text.lineHeight * (rows > 0 ? rows : 2)];
    }
    case "select":
        return [100, textStyleOf(style).lineHeight];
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

const sides = ["top", "right", "bottom", "left"];


/* The directions a box scrolls what it has in (overflow: auto or scroll) : {x, y}, null when it doesn't */
function scrollOf(style) {
    let scrolls = style.scrolls;

    if (scrolls === undefined) {
        const x = valueOf(style, "overflow-x"), y = valueOf(style, "overflow-y");
        const horizontal = x === "auto" || x === "scroll", vertical = y === "auto" || y === "scroll";

        scrolls = style.scrolls = horizontal || vertical ? { x: horizontal, y: vertical } : null;
    }

    return scrolls;
}


/* How far inside a box its content is : its paddings and its borders */
function insetsOf(style) {
    let insets = style.insets;

    if (insets === undefined) {
        const borders = bordersOf(style);
        const padding = (side) => pixels(valueOf(style, `padding-${side}`));

        insets = style.insets = {
            top: padding("top") + (borders === null ? 0 : borders.top),
            right: padding("right") + (borders === null ? 0 : borders.right),
            bottom: padding("bottom") + (borders === null ? 0 : borders.bottom),
            left: padding("left") + (borders === null ? 0 : borders.left)
        };
    }

    return insets;
}

const noPadding = { top: 0, right: 0, bottom: 0, left: 0 };

function paddingOf(style) {
    let padding = style.padding;

    if (padding === undefined) {
        padding = style.padding = {
            top: pixels(valueOf(style, "padding-top")), right: pixels(valueOf(style, "padding-right")),
            bottom: pixels(valueOf(style, "padding-bottom")), left: pixels(valueOf(style, "padding-left"))
        };
    }

    return padding;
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
        const options = Object.assign({}, look.options);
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
/* The line around a box (the one of the focus) : {width, offset, color}, null without any */
function outlineOf(style) {
    let outline = style.outline;

    if (outline === undefined) {
        const kind = valueOf(style, "outline-style");
        const width = kind === "none" || kind === "hidden" ? 0 : pixels(valueOf(style, "outline-width"));
        const value = valueOf(style, "outline-color");
        const color = width > 0 ? paintColor(value === "auto" || value === "invert" ? valueOf(style, "color") : value) : null;

        outline = style.outline = color === null ? null : { width, offset: pixels(valueOf(style, "outline-offset")), color };
    }

    return outline;
}

/*
    backdrop-filter : what is under the box in the window, filtered by nidium (canvas.backgroundEffect), in its
    corners. null for "none", and for what isn't a filter nidium has (drop-shadow(), url()).
*/
function effectOf(filter, radius) {
    if (filter === "none" || filter === "") {
        return null;
    }

    const key = `${filter} / ${radius}`;
    let effect = effects.get(key);

    if (effect === undefined) {
        try {
            effect = new BackgroundEffect({ filter, radius });
        } catch {
            effect = null;
        }

        if (effects.size > 200) {
            /* A filter that is animated : the boxes keep the ones they have */
            effects.clear();
        }

        effects.set(key, effect);
    }

    return effect;
}

const effects = new Map();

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

        const outline = outlineOf(style);
        const layers = painting.layersOf(style, valueOf, baseURL);
        const shadows = painting.shadowsOf(valueOf(style, "box-shadow"), valueOf(style, "color"));

        const effect = effectOf(valueOf(style, "backdrop-filter"), radius.indexOf("%") != -1 ? radius : parseFloat(radius) || 0);

        paint = style.paint = !visible || (background === null && borders === null && outline === null && layers === null
                                           && shadows === null && effect === null) ? null : {
            background, borders, colors, outline, layers, shadows, effect,
            /* How far around the box it draws */
            reach: Math.max(outline === null ? 0 : Math.ceil(outline.width + Math.max(outline.offset, 0)),
                            shadows === null ? 0 : painting.shadowReach(shadows)),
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
/* The native node of a node of the DOM, and the style of an element as display.js reads one */
const s_Display = Symbol("display node");
const s_Style = Symbol("style");

/* The states of HTML that come from attributes : nobody can be asked, they are set when they can change */
const states = ["link", "disabled", "enabled", "checked", "required", "optional", "read-write", "placeholder-shown",
                "indeterminate", "default", "valid"];
const stateful = new Set(["a", "area", "button", "input", "select", "textarea", "option", "optgroup", "fieldset"]);
/* The ones that don't answer to the mouse when they are disabled */
const disableable = new Set(["button", "input", "select", "textarea"]);
/* The ones that disable what they have */
const containers = new Set(["fieldset", "optgroup"]);

/* {{{ The style of an element, for the functions of display.js */
/* A value display.js reads and Stylo has another way : "" for one it doesn't have */
function read(native, name, pseudo = null, displayed = true) {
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
            /* |displayed| : with the colors as who paints reads them */
            return native.computed(name, pseudo, displayed);
    }
}

/*
    What valueOf() takes for a computed style : its values are asked to the node when they are
    read, and kept. What display.js works out of a style (its paint, its text...) is kept on it too.
*/
function makeStyle(native, serial) {
    const known = new Map();
    const values = new Proxy({}, {
        get(target, name) {
            if (typeof name != "string") {
                return undefined;
            }

            let value = known.get(name);

            if (value === undefined) {
                value = read(native, name);
                known.set(name, value);
            }

            /* Without a value : the initial one, which valueOf() knows */
            return value === "" ? undefined : value;
        }
    });

    return {
        serial, values,
        inh: {
            values: {}, fontSize: parseFloat(native.computed("font-size")) || 16,
            color: native.computed("color", null, true) || "rgb(0, 0, 0)"
        },
        display: native.computed("display") || "inline"
    };
}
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
        /* What scrollIntoView() asked : {element, block, inline, frames}, done at the next frame */
        /* The elements to bring into view (scrollIntoView()) : { block, inline, frames } of each */
        this.intoView = new Map();
        this.height = -1;
        this.background = null;
        this.propagated = null;
        /* The layers of this background (gradients, images), drawn in the whole window */
        this.backgroundLayers = null;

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
        this.clicks = 0;
        this.lastClick = 0;
        /* Where the last press was */
        this.downX = 0;
        this.downY = 0;
        /* The box whose bar the mouse is over, and the bar that is dragged : { box, thumb, y, top } */
        this.barOver = null;
        this.barDrag = null;
        /* Where the box of the last target of a mouse event is : { native, box, left, top } */
        this.offsetAt = null;
        /* The canvas under the mouse, and the one that was given a cursor (its name) */
        this.over = null;
        this.pointer = "default";

        /* Text fields : the one whose text the mouse selects, and the caret, which blinks */
        this.selecting = null;
        /* What a finger came down on, which it focuses if it lifts from a tap ("mousedown") */
        this.tapped = null;
        this.caretOn = true;
        this.blinker = null;
        this.windowActive = true;

        /* The boxes that scroll, the ones that were since the last frame, and what hides their bars */
        this.scrollers = new Set();
        this.scrolled = new Set();
        this.barTimer = null;

        /* A document that is higher than the window is scrolled */
        canvas.setLayout({ width: "100%", height: "100%", overflow: "scroll" });
        canvas.scrollableY = true;
        canvas.addEventListener("paint", () => this.paintViewport());

        /* The box of the document : the window */
        this.root = this.createBox(doc, canvas);
        this.root.scrolls = { x: false, y: true };
        this.scrollers.add(this.root);
        this.watchScroll(this.root, canvas);

        doc.addToRootCanvas(canvas);

        styles.listener = this;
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

        /* What nidium styles and displays : a node for each node of the document */
        this.tree = new DisplayTree(canvas);
        /* The fonts of what says nothing are the ones the DOM has by default */
        this.tree.addSheet(sheets.defaultSheetText + "\n:root { font-family: system-ui; }", true);
        doc[s_Display] = this.tree.root;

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

            if (this.dirty) {
                this.sync();
                this.tree.flush();
            }

            return read(native, name, pseudo, false);
        }, (query) => this.tree.matchMedia(query));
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
            const drawn = !html && parent !== null && parent !== undefined && parent[s_NodeType] === ELEMENT_NODE
                          && parent[s_NS] !== HTML_NS;
            const leaf = !drawn && (!html || leaves.has(local));

            /* With its namespace : what makes an element one of HTML, for the engine that styles */
            native = node[s_Display] = this.tree.createElement(local, node, node[s_NS]);

            if (html && local === "br") {
                native.lineBreak = true;
            } else if (leaf) {
                native.leaf = true;

                if (html && local === "img") {
                    this.showImage(node);
                } else {
                    /* What it shows is drawn here */
                    this.scriptBox(node);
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
        } else {
            /* A comment is a text that says nothing : every node has a node, the next one is where to put one */
            native = node[s_Display] = this.tree.createText(type === TEXT_NODE ? node[s_Data] : "", node);
        }

        return native;
    }

    /* An <img> : nidium draws it. Its image, once it's loaded, and the size it has without a style */
    showImage(element) {
        const native = element[s_Display], picture = element[s_Picture];
        const size = intrinsicSize(element, null);

        native.image = picture !== undefined && picture !== null && picture.state === images.READY ? picture.image : null;
        native.setIntrinsicSize(size[0], size[1], true);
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

    /* What was somewhere else, or nowhere for a while, is in the document again : the boxes it has scroll */
    putBack(root) {
        for (let node = root; node !== null; node = following(node, root)) {
            const box = node[s_Box];

            if (box !== undefined && !box.dead && box.scrolls !== null) {
                this.scrollers.add(box);
            }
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

    /* The style Stylo computed for an element, as display.js reads one : another object when it's another style */
    styleOf(element) {
        const native = element[s_Display];
        const serial = native.styleSerial;
        let style = element[s_Style];

        if (style === undefined || style.serial !== serial) {
            style = element[s_Style] = makeStyle(native, serial);
        }

        return style;
    }
    /* }}} */

    /* {{{ The boxes that are drawn here */
    /*
        The box display.js has for an element, whose canvas is the box of its node : made for what
        nidium doesn't draw
    */
    scriptBox(element) {
        let box = element[s_Box];

        if (box !== undefined && !box.dead) {
            return box;
        }

        const canvas = new Canvas();

        box = this.createBox(element, canvas);
        box.leaf = element[s_NS] !== HTML_NS || leaves.has(element[s_Local]);
        box.style = this.styleOf(element);
        box.bar = null;
        box.surface = null;
        box.dirty = false;

        /* Painted by its listener : Display.paint() */
        canvas.addEventListener("paint", () => {
            try {
                this.paint(box);
            } catch (e) {
                events.report(e);
            }
        });
        element[s_Display].setCanvas(canvas);

        return box;
    }

    /* The style of a box that is drawn here, or what it is in its parent, changed */
    refresh(box) {
        const element = box.node, native = element[s_Display];
        const style = box.style = this.styleOf(element);

        if (box.leaf) {
            const size = intrinsicSize(element, style);

            /* What an <svg> draws is read again from what it has */
            box.vector = null;

            if (size === null) {
                native.setIntrinsicSize();
            } else {
                native.setIntrinsicSize(size[0], size[1], size.length === 3);
            }

            if (element[s_Local] === "canvas") {
                this.fitSurface(box);
            }
        }

        const scrolls = box.leaf ? null : scrollOf(style);

        if (scrolls !== box.scrolls) {
            box.scrolls = scrolls;

            if (scrolls !== null) {
                this.scrollers.add(box);
                this.watchScroll(box, box.canvas);
            }
        }

        this.around(box);
        box.canvas.requestPaint();
    }

    /* A box that was drawn here has nothing left that nidium doesn't draw */
    release(box) {
        const element = box.node;

        box.dead = true;
        element[s_Box] = undefined;
        this.scrollers.delete(box);

        if (box.bar !== null) {
            box.bar.removeFromParent();
            box.bar = null;
        }

        element[s_Display].setCanvas(null);
    }

    /* What nidium tells of the elements whose box isn't all its own. True when a box came, went or has another size. */
    takeChanged() {
        const changed = this.tree.takeChanged();

        for (let i = 0; i < changed.length; i++) {
            const native = changed[i], element = native.data;
            let box = element[s_Box];

            if (box === undefined || box.dead) {
                if (!native.needsScript) {
                    continue;
                }

                box = this.scriptBox(element);
            } else if ((!box.leaf || element[s_Local] === "img") && !native.needsScript) {
                this.release(box);
                continue;
            }

            this.refresh(box);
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
        if (parent !== this.doc && parent[s_NodeType] !== ELEMENT_NODE) {
            /* In a fragment : nothing of it is displayed, its nodes are told when they are put somewhere */
            return;
        }

        const moved = node[s_Display] !== undefined;
        const native = this.nodeOf(node);
        const holder = parent === this.doc ? this.tree.root : this.nodeOf(parent);
        const next = node[s_Next];
        const before = next === null ? undefined : next[s_Display];

        /* Before the next one, when it's already there : the ones that come with it are told after */
        holder.insertBefore(native, before !== undefined && before.parent === holder ? before : null);
        this.dirty = true;
        this.focusMoved(node, parent);
        this.drawnBy(parent);

        if (moved && node[s_NodeType] === ELEMENT_NODE) {
            this.statesIn(node);
            this.putBack(node);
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
        itself, see paintVector()) : the <svg> is drawn again
    */
    drawnBy(node) {
        for (let up = node; up !== null && up !== undefined && up[s_NodeType] === ELEMENT_NODE && up[s_NS] !== HTML_NS; up = up[s_Parent]) {
            const box = up[s_Box];

            if (up[s_Local] === "svg" && box !== undefined && !box.dead) {
                this.refresh(box);
                return;
            }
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
        } else if (stateful.has(element[s_Local])) {
            this.states(element, native);
        }

        const box = element[s_Box];

        /*
            What a field, an image or a <canvas> shows can depend on any of its attributes, but the ones that
            only give it a style : nidium tells when what is drawn has another one (takeChanged())
        */
        if (box !== undefined && !box.dead && box.leaf) {
            if (attr.local !== "style" && attr.local !== "class") {
                this.refresh(box);
            }
        } else if (box === undefined) {
            this.drawnBy(element[s_Parent]);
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

    settle() {
        const stale = this.stale;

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
        if (box !== undefined && !box.dead) {
            this.refresh(box);
        }
    }
    /* }}} */

    /* {{{ Once per frame */
    /* Before the layout, and before nidium styles what changed */
    flush() {
        const width = globalThis.innerWidth, height = globalThis.innerHeight;
        let idle = !this.scrollPass();

        this.passes = 0;

        if (this.revealFocus) {
            /* Laid out in the size it has now */
            this.revealFocus = false;
            this.showFocus();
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

        if (width !== this.width || height !== this.height) {
            const first = this.width == -1;

            idle = false;
            this.width = width;
            this.height = height;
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

        if (this.sync()) {
            idle = false;
        }

        return idle;
    }

    /* What nidium has to know before it styles : the states that changed, the sheets of the document. True when it had something. */
    sync() {
        const own = this.sheets;
        let told = false;

        if (this.restyled.size > 0) {
            for (const element of this.restyled) {
                element[s_Display].styleText = getAttr(element, "style") || "";
            }

            this.restyled.clear();
            told = true;
        }

        if (this.stale.length > 0) {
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
        const again = this.takeChanged();

        if (this.dirty || again) {
            this.dirty = false;
            this.updateBackground();
        }

        this.clampScroll();

        let moved = false;

        for (const box of this.scrollers) {
            /* Over what came since : one that is moved has no place until the layout is computed again */
            if (box.bar !== null && box.bar !== undefined && box.bar.bringToFront()) {
                moved = true;
            }
        }

        this.updateCursor();

        return (again || moved) && ++this.passes < 4 ? true : null;
    }

    /* The background of the root element (or of the body) is the one of the window */
    updateBackground() {
        let from = null, color = null, layers = null;

        for (const element of [this.doc.documentElement, this.doc.body]) {
            const native = element === null ? undefined : element[s_Display];

            if (native !== undefined && from === null && native.computed("display") !== "none"
                && native.computed("display") !== "") {
                const paint = paintOf(this.styleOf(element));

                if (paint !== null && (paint.background !== null || paint.layers !== null)) {
                    color = paint.background;
                    layers = paint.layers;
                    from = element;
                }
            }
        }

        if (from !== this.backdrop) {
            if (this.backdrop !== null && this.backdrop[s_Display] !== undefined) {
                this.backdrop[s_Display].noBackground = false;
            }

            if (from !== null) {
                from[s_Display].noBackground = true;
            }

            this.backdrop = from;
        }

        /* What Display.paint() doesn't paint the background of */
        const box = from === null ? undefined : from[s_Box];

        this.propagated = box === undefined ? null : box;

        if (color !== this.background || layers !== this.backgroundLayers) {
            this.background = color;
            this.backgroundLayers = layers;
            this.root.canvas.requestPaint();
        }
    }

    updateCursor() {
        const node = this.hover;
        let name = "default";

        /* A bar has the arrow, whatever is under it */
        if (this.barOver === null && this.barDrag === null && node !== null && node.isConnected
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

    /*
        The box that scrolls whose bar is at a point, from the element that is there : the boxes
        around it that are drawn here (the others don't scroll), then the window
    */
    laneAt(target, native) {
        const lane = (box) => {
            if (box === undefined || box === null || box.dead || box.canvas === null || box.scrolls === null
                || box.scrolls === undefined || !box.scrolls.y) {
                return false;
            }

            const at = box.canvas.getDimensions();

            return native.x >= at.aleft + at.width - LANE && native.x < at.aleft + at.width
                   && native.y >= at.atop && native.y < at.atop + at.height && this.barOf(box) !== null;
        };

        for (let node = target; node !== null && node !== undefined && node !== this.doc; node = node[s_Parent]) {
            if (lane(node[s_Box])) {
                return node[s_Box];
            }
        }

        return lane(this.root) ? this.root : null;
    }

    originOf(target) {
        const native = target[s_Display];
        const bounds = native === undefined ? null : native.getBounds();

        if (bounds === null) {
            return null;
        }

        return [bounds.left + (parseFloat(native.computed("border-left-width")) || 0),
                bounds.top + (parseFloat(native.computed("border-top-width")) || 0)];
    }

    /* clientWidth and clientHeight of an element whose box is nidium's */
    clientSize(element, horizontal) {
        const native = element[s_Display];
        const bounds = native === undefined ? null : native.getBounds();

        if (bounds === null || native.isSpan) {
            return 0;
        }

        const borders = horizontal
            ? (parseFloat(native.computed("border-left-width")) || 0) + (parseFloat(native.computed("border-right-width")) || 0)
            : (parseFloat(native.computed("border-top-width")) || 0) + (parseFloat(native.computed("border-bottom-width")) || 0);

        return Math.max(Math.round((horizontal ? bounds.width : bounds.height) - borders), 0);
    }

    rendered(element) {
        const native = element[s_Display];

        return native !== undefined && native.getBounds() !== null;
    }

    /* How wide and high what a box scrolls is : what nidium found of what its canvas has */
    contentOf(box) {
        const canvas = box.canvas;

        return [Math.max(Math.round(canvas.innerWidth || 0), Math.round(canvas.layoutWidth || 0)),
                Math.max(Math.round(canvas.innerHeight || 0), Math.round(canvas.layoutHeight || 0))];
    }




    /* }}} */


    /* {{{ Boxes */
    createBox(node, canvas = null) {
        const box = {
            node, canvas,
            /* The computed style of an element (see makeStyle()), null for the document */
            style: null,
            /* An element that isn't made of what it has : a field, an image, a control */
            leaf: false, field: null,
            /* Its style or what it shows changed, it's gone */
            dirty: true, dead: false,
            /* What an <svg> shows, held (images.js) */
            picture: null,
            /* What it scrolls (see scrollOf()), and the canvas of its bar */
            scrolls: null, bar: null, barUntil: 0,
            /* The canvas a <canvas> draws on, once it's in the one of its box */
            surface: null,
            /* Where the thumb of its bar was last drawn and how high, wider under the mouse */
            barTop: -1, barSize: 0, barWide: false
        };

        if (canvas !== null) {
            canvas[s_Box] = box;
        }

        node[s_Box] = box;

        return box;
    }



    /*
        The canvas of a box is drawn around it too, as far as its outline and its shadows go, and has something
        behind it (backdrop-filter) : what setBox() gives to the ones nidium paints
    */
    around(box) {
        const paint = box.style === null ? null : paintOf(box.style);
        const coating = paint === null ? 0 : paint.reach;

        if (box.canvas !== null && box.canvas.coating !== coating) {
            box.canvas.coating = coating;
        }

        const effect = paint === null ? null : paint.effect;

        if (box.canvas !== null && box.canvas.backgroundEffect !== effect) {
            box.canvas.backgroundEffect = effect;
        }
    }





    /*
        What a <canvas> draws on is a canvas of nidium the element has once a context was asked
        (html.js) : it's displayed in the canvas of the box, over what is inside its paddings and
        its borders. A bitmap that has its own size is stretched to it by nidium, one that follows
        the box (autoSize) gets its size.
    */
    fitSurface(box) {
        const surface = box.node[s_Surface];

        if (surface === null || surface === undefined || box.canvas === null) {
            return;
        }

        if (box.surface !== surface) {
            box.canvas.add(surface);
            box.surface = surface;
            surface[s_PartOf] = box;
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
        A box with overflow: auto or scroll is scrolled by its canvas, which the wheel moves : what is
        left here is to keep it in its limits when what it has changes, the bar that shows where it is
        and the "scroll" event.
    */
    watchScroll(box, canvas) {
        if (canvas[s_Scrolls] === true) {
            return;
        }

        canvas[s_Scrolls] = true;

        canvas.addEventListener("scroll", (native) => {
            try {
                if (box.dead || box.scrolls === null) {
                    return;
                }

                /* The wheel is for the text of the field under the mouse, when it has more than it shows */
                const under = this.hover === null ? undefined : this.hover[s_Box];

                if (under !== undefined && under !== box && !under.dead && under.field !== null && under.canvas !== null) {
                    const place = this.fieldPlace(under);

                    if (place.multiline && place.paragraph.height > place.height + 1) {
                        if (typeof native.preventDefault == "function") {
                            native.preventDefault();
                        }

                        return;
                    }
                }

                this.scrolled.add(box);
            } catch (e) {
                events.report(e);
            }
        });
    }


    /* After the layout : what was scrolled further than what is left to scroll comes back */
    clampScroll() {
        for (const box of this.scrollers) {
            const canvas = box.canvas;

            if (box.dead || canvas === null || box.scrolls === null) {
                this.scrollers.delete(box);
                box.bar = null;
                continue;
            }

            if (box !== this.root && !box.node.isConnected) {
                /* Not in the document anymore : it isn't kept for it, putBack() is for the one that comes again */
                this.scrollers.delete(box);

                if (box.bar !== null) {
                    box.bar.opacity = 0;
                    box.barUntil = 0;
                }

                continue;
            }

            const top = canvas.scrollTop, left = canvas.scrollLeft;

            if (top <= 0 && left <= 0) {
                continue;
            }

            const [width, height] = this.contentOf(box);
            const mostLeft = Math.max(width - Math.round(canvas.layoutWidth || 0), 0);
            const mostTop = Math.max(height - Math.round(canvas.layoutHeight || 0), 0);

            if (top > mostTop) {
                canvas.scrollTop = mostTop;
                this.scrolled.add(box);
            }

            if (left > mostLeft) {
                canvas.scrollLeft = mostLeft;
                this.scrolled.add(box);
            }
        }
    }

    /* Once per frame : the boxes that were scrolled show their bar and tell it */
    /* False when nothing was scrolled */
    scrollPass() {
        if (this.scrolled.size === 0) {
            return false;
        }

        const list = [...this.scrolled];

        this.scrolled.clear();

        for (const box of list) {
            if (box.dead || box.canvas === null || box.scrolls === null) {
                continue;
            }

            this.showBar(box);

            const target = box === this.root ? this.doc : box.node;

            events.fire(target, new events.Event("scroll", { bubbles: box === this.root }));
        }

        return true;
    }

    /*
        Where the bar of a box is : null when all of what it has is seen. |room| is how far its thumb
        goes, |range| how far the box scrolls.
    */
    barOf(box) {
        const canvas = box.canvas;

        if (box.dead || canvas === null || box.scrolls === null || !box.scrolls.y) {
            return null;
        }

        const height = canvas.layoutHeight || 0, width = canvas.layoutWidth || 0;
        const content = this.contentOf(box)[1];

        if (content <= height + 1 || height < 40) {
            return null;
        }

        const size = Math.max(Math.round(height * height / content), 28);
        const room = height - size - 4;

        return {
            width, height, size, room, range: content - height,
            top: 2 + Math.round(Math.min(canvas.scrollTop / (content - height), 1) * room)
        };
    }

    /*
        The bar of a box that scrolls : a canvas over its right side, shown while it's scrolled and a
        moment after, and as long as the mouse is over it or drags it : it's then wider, on a track.
    */
    showBar(box) {
        const at = this.barOf(box);

        if (at === null) {
            if (box.bar !== null) {
                box.bar.opacity = 0;
            }

            return;
        }

        const held = this.barOver === box || (this.barDrag !== null && this.barDrag.box === box);
        let bar = box.bar;

        if (bar === null) {
            bar = box.bar = new Canvas();
            bar[s_PartOf] = box;

            bar.addEventListener("paint", () => {
                const ctx = bar.getContext("2d", RECORD);
                const size = bar.getDimensions();
                const wide = box.barWide ? 11 : 7;
                /* Where the thumb is now : the box may have been resized since it was shown */
                const now = this.barOf(box);

                bar.clear();

                if (now === null) {
                    return;
                }

                if (box.barWide) {
                    ctx.fillStyle = "rgba(0, 0, 0, 0.05)";
                    ctx.fillRect(0, 0, size.width, size.height);
                    ctx.fillStyle = "rgba(0, 0, 0, 0.1)";
                    ctx.fillRect(0, 0, 1, size.height);
                }

                ctx.fillStyle = this.barDrag !== null && this.barDrag.box === box && this.barDrag.thumb
                                ? "rgba(0, 0, 0, 0.6)" : "rgba(0, 0, 0, 0.45)";
                ctx.fillRect(size.width - wide - 2, now.top, wide, now.size, wide / 2, wide / 2);
                box.barTop = now.top;
                box.barSize = now.size;
            });

            /*
                Not scrolled with the rest, nor a part of it : what is scrolled would never end. Along
                the right edge, which the layout keeps it on when the box is resized
            */
            bar.setLayout({ position: "fixed", right: 0, top: 0, bottom: 0, width: LANE });
            box.canvas.add(bar);
        }

        box.barWide = held;
        bar.requestPaint();
        bar.opacity = 1;

        if (held) {
            /* Until the mouse leaves it */
            box.barUntil = Infinity;
        } else {
            box.barUntil = performance.now() + 900;

            if (this.barTimer === null) {
                this.barTimer = setInterval(() => this.fadeBars(), 40);
            }
        }
    }

    /* The mouse is over the bar of |box| (null : of none) : it's wider, and stays */
    overBar(box) {
        const old = this.barOver;

        if (old === box) {
            return;
        }

        this.barOver = box;

        if (old !== null && !old.dead && old.scrolls !== null) {
            this.showBar(old);
        }

        if (box !== null) {
            this.showBar(box);
        }
    }


    /*
        What the mouse does to a bar : its thumb is dragged, and a press above or under it scrolls
        nearly as much as what is seen. True when the bar took the event : the document doesn't get
        it (no focus, no click).
    */
    barMouse(type, native, target, button) {
        const drag = this.barDrag;

        if (drag !== null && type !== "mousedown") {
            const box = drag.box;

            if (type === "mousemove" && drag.thumb) {
                const at = this.barOf(box);

                if (at !== null && at.room > 0) {
                    this.scrollTo(box, undefined,
                                  Math.min(Math.max(drag.top + (native.y - drag.y) * at.range / at.room, 0), at.range));
                }
            } else if (type === "mouseup") {
                this.barDrag = null;
                this.overBar(this.laneAt(target, native));

                if (!box.dead && box.scrolls !== null) {
                    this.showBar(box);
                }
            }

            return type !== "mousewheel";
        }

        /* A press while one is dragged : its release never came */
        this.barDrag = null;

        if (this.buttons !== 0 && type !== "mousedown") {
            /* Something else is dragged over it */
            this.overBar(null);

            return false;
        }

        const box = this.laneAt(target, native);

        this.overBar(box);

        if (box === null || type === "mousewheel" || (button !== 0 && type !== "mousemove")) {
            return false;
        }

        this.hoverTo(box === this.root ? this.doc.documentElement : box.node, native);

        if (type === "mousedown") {
            const at = this.barOf(box);
            const y = native.y - box.canvas.getDimensions().atop;
            const top = box.canvas.scrollTop;

            if (y >= at.top && y < at.top + at.size) {
                this.barDrag = { box, thumb: true, y: native.y, top };
            } else {
                this.barDrag = { box, thumb: false, y: native.y, top };
                this.scrollTo(box, undefined,
                              Math.min(Math.max(top + (y < at.top ? -1 : 1) * Math.round(at.height * 0.9), 0), at.range));
            }

            this.showBar(box);
        }

        return true;
    }

    /* The mouse left the window : nothing is under it anymore */
    leave() {
        if (this.barDrag === null) {
            this.overBar(null);
        }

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

    fadeBars() {
        const now = performance.now();
        let shown = 0;

        for (const box of this.scrollers) {
            const bar = box.bar;

            /* Not the ones the mouse keeps */
            if (box.dead || bar === null || box.barUntil === 0 || box.barUntil === Infinity) {
                continue;
            }

            const opacity = Math.min(Math.max(1 - (now - box.barUntil) / 200, 0), 1);

            if (opacity <= 0) {
                box.barUntil = 0;
            } else {
                shown++;
            }

            if (bar.opacity !== opacity) {
                bar.opacity = opacity;
            }
        }

        if (shown === 0) {
            clearInterval(this.barTimer);
            this.barTimer = null;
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
        /* Where it is in the window, whether it has a canvas or is drawn in its parent's */
        const at = native === undefined ? null : native.getBounds();

        if (at === null) {
            return false;
        }

        const rect = [at.left - margin, at.top - margin, at.left + at.width + margin, at.top + at.height + margin];

        /* How far to scroll for [start, end] to be where |how| says in [from, to] */
        const align = (start, end, from, to, how) => {
            switch (how) {
                case "start":
                    return start - from;
                case "end":
                    return end - to;
                case "center":
                    return (start + end) / 2 - (from + to) / 2;
                default:
                    /* Larger than what is seen : its start */
                    return start < from || end - start > to - from ? start - from : (end > to ? end - to : 0);
            }
        };

        const show = (scroller, view) => {
            for (const vertical of [true, false]) {
                if (!(vertical ? scroller.scrolls.y : scroller.scrolls.x)) {
                    continue;
                }

                const [a, b] = vertical ? [1, 3] : [0, 2];
                const by = align(rect[a], rect[b], view[a], view[b], vertical ? block : inline);

                if (by === 0) {
                    continue;
                }

                const canvas = scroller.canvas;
                const before = vertical ? canvas.scrollTop : canvas.scrollLeft;
                const most = Math.max(this.contentOf(scroller)[vertical ? 1 : 0] - (view[b] - view[a]), 0);
                const after = Math.min(Math.max(Math.round(before + by), 0), Math.max(most, before));

                this.scrollTo(scroller, vertical ? undefined : after, vertical ? after : undefined);
                rect[a] -= after - before;
                rect[b] -= after - before;
            }
        };

        for (let parent = element.parentElement; parent !== null && parent !== this.doc.documentElement;
             parent = parent.parentElement) {
            const outer = parent[s_Box];

            if (outer !== undefined && !outer.dead && outer.canvas !== null && outer.scrolls !== null) {
                const place = outer.canvas.getDimensions();

                show(outer, [place.aleft, place.atop, place.aleft + place.width, place.atop + place.height]);
            }
        }

        show(this.root, [0, 0, this.width, this.height]);

        return true;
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

    /* What scrollTop, scrollLeft and scrollTo() of an element do : kept in its limits after the next layout */
    scrollTo(box, left, top) {
        const canvas = box.canvas;

        if (box.scrolls === null || canvas === null) {
            return;
        }

        if (left !== undefined && Number.isFinite(left)) {
            canvas.scrollLeft = Math.max(Math.round(left), 0);
        }

        if (top !== undefined && Number.isFinite(top)) {
            canvas.scrollTop = Math.max(Math.round(top), 0);
        }

        this.scrolled.add(box);
        requestAnimationFrame(() => {});
    }
    /* }}} */

    /* {{{ What the engine of the styles and the document tell */





    /* A <video> has another picture */
    frame(element) {
        const box = element[s_Box];

        if (box !== undefined && box.canvas !== null) {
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
        ctx.fillStyle = this.background === null ? "#ffffff" : this.background;
        ctx.fillRect(0, 0, width, height);

        if (this.backgroundLayers !== null) {
            painting.drawLayers(ctx, this.backgroundLayers, width, height, 0, null, noPadding,
                                () => this.root.canvas.requestPaint());
        }
    }


    paint(box) {
        if (box.dead || box.canvas === null) {
            return;
        }

        const canvas = box.canvas;
        const ctx = canvas.getContext("2d", RECORD);
        const { width, height } = canvas.getDimensions();

        canvas.clear();

        const paint = paintOf(box.style);

        if (paint !== null) {
            let radius = paint.radiusPercent ? Math.min(width, height) * paint.radius / 100 : paint.radius;

            radius = Math.min(radius, width / 2, height / 2);

            if (paint.shadows !== null) {
                painting.drawShadows(ctx, paint.shadows, false, 0, 0, width, height, radius);
            }

            if (paint.background !== null && box !== this.propagated) {
                ctx.fillStyle = paint.background;
                ctx.fillRect(0, 0, width, height, radius, radius);
            }

            const borders = paint.borders;

            if (paint.layers !== null && box !== this.propagated) {
                painting.drawLayers(ctx, paint.layers, width, height, radius, borders, paddingOf(box.style),
                                    () => this.repaint(box));
            }

            if (paint.shadows !== null) {
                /* Inside the borders */
                const inside = borders === null ? { top: 0, right: 0, bottom: 0, left: 0 } : borders;

                painting.drawShadows(ctx, paint.shadows, true, inside.left, inside.top, width - inside.left - inside.right,
                                     height - inside.top - inside.bottom, Math.max(radius - inside.left, 0));
            }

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
                    /* Sides that differ : they follow the corners, and meet on their diagonals */
                    ctx.boxBorders(0, 0, width, height, radius, [borders.top, borders.right, borders.bottom, borders.left],
                                   paint.colors);
                }
            }
        }

        if (paint !== null && paint.outline !== null) {
            /* Around the box : the canvas is bigger for it, see around() */
            const { width: line, offset, color } = paint.outline;
            const out = offset + line / 2;
            let radius = paint.radiusPercent ? Math.min(width, height) * paint.radius / 100 : paint.radius;

            radius = Math.max(Math.min(radius, width / 2, height / 2) + out, 0);

            ctx.lineWidth = line;
            ctx.strokeStyle = color;
            ctx.strokeRect(-out, -out, width + out * 2, height + out * 2, radius, radius);
        }

        if (box.leaf && focusing.isTextField(box.node)) {
            this.paintField(box, ctx);
        } else if (box.leaf && (box.node[s_Local] === "img" || box.node[s_Local] === "video")) {
            this.paintImage(box, ctx, width, height);
        } else if (box.leaf && box.node[s_Local] === "svg") {
            this.paintVector(box, ctx, width, height);
        } else if (box.leaf) {
            this.paintControl(box, ctx, width, height);
        }
    }

    /* An image that wasn't loaded is : the box that shows it is drawn again */
    repaint(box) {
        if (!box.dead && box.canvas !== null) {
            box.canvas.requestPaint();
        }
    }

    /*
        An <svg> : its markup is given to nidium as an image (Skia draws SVG), which is drawn again at the
        size of the box, whatever it is. The same markup is one image, however many elements have it (an
        icon). "currentColor" is the color of the element ; the rules of the sheets don't reach what the
        <svg> has, only its attributes do (fill, stroke, style...).
    */
    paintVector(box, ctx, width, height) {
        if (valueOf(box.style, "visibility") !== "visible") {
            return;
        }

        const color = valueOf(box.style, "color");

        if (box.vector === null || box.vector === undefined || box.vector.color !== color) {
            /*
                Its attributes but the ones that are about its box (CSS has them : "width: 20px" in a
                style isn't the width of what is drawn), then what it has
            */
            let source = "<svg xmlns=\"http://www.w3.org/2000/svg\"";

            for (const name of box.node.getAttributeNames()) {
                if (name !== "style" && name !== "class" && name !== "xmlns") {
                    source += ` ${name}="${box.node.getAttribute(name).replace(/&/g, "&amp;").replace(/"/g, "&quot;").replace(/</g, "&lt;")}"`;
                }
            }

            /* What "currentColor" is : said once, for all it has */
            if (getAttr(box.node, "color") === null && /^rgb\(/.test(color)) {
                source += ` color="${color}"`;
            }

            source += ">" + markup.serializeChildren(box.node) + "</svg>";

            box.vector = { color, picture: images.get("data:image/svg+xml," + encodeURIComponent(source), () => this.repaint(box)) };
            images.hold(box.vector.picture);
            /* What it was isn't kept for it : one that is animated is another picture at each frame */
            images.release(box.picture);
            box.picture = box.vector.picture;
        }

        const picture = box.vector.picture;

        if (picture.state !== images.READY) {
            return;
        }

        const insets = insetsOf(box.style);
        const inner = [Math.max(width - insets.left - insets.right, 0), Math.max(height - insets.top - insets.bottom, 0)];
        /* In the middle of its box, whole : what preserveAspectRatio is by default */
        const place = painting.fit("contain", "50% 50%", picture.width, picture.height, inner[0], inner[1]);

        if (place !== null) {
            ctx.drawImage(picture.image, place[0], place[1], place[2], place[3],
                          insets.left + place[4], insets.top + place[5], place[6], place[7]);
        }
    }

    /* The image of an <img>, or what a <video> shows, where object-fit and object-position put it in its box */
    paintImage(box, ctx, width, height) {
        let picture;

        if (valueOf(box.style, "visibility") !== "visible") {
            return;
        }

        if (box.node[s_Local] === "video") {
            picture = media.pictureOf(box.node);

            if (picture === null) {
                return;
            }
        } else {
            picture = box.node[s_Picture];

            if (picture === undefined || picture === null || picture.state !== images.READY) {
                return;
            }
        }

        const insets = insetsOf(box.style);
        const inner = [Math.max(width - insets.left - insets.right, 0), Math.max(height - insets.top - insets.bottom, 0)];
        const place = painting.fit(valueOf(box.style, "object-fit"), valueOf(box.style, "object-position"),
                                   picture.width, picture.height, inner[0], inner[1]);

        if (place === null) {
            return;
        }

        /* Its corners are round whether the box paints something else or not */
        const corner = valueOf(box.style, "border-top-left-radius");
        let radius = parseFloat(corner) || 0;

        if (corner.indexOf("%") != -1) {
            radius = Math.min(width, height) * radius / 100;
        }

        radius = Math.max(Math.min(radius, width / 2, height / 2) - insets.left, 0);

        if (radius > 0) {
            ctx.save();
            ctx.beginPath();
            ctx.roundRect(insets.left, insets.top, inner[0], inner[1], radius);
            ctx.clip();
        }

        ctx.drawImage(picture.image, place[0], place[1], place[2], place[3],
                      insets.left + place[4], insets.top + place[5], place[6], place[7]);

        if (radius > 0) {
            ctx.restore();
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
        const look = textStyleOf(box.style);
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
            let base = nativeStyle(look, null, null, 0);

            if (placeholder) {
                if (look.placeholder === undefined) {
                    look.placeholder = new TextStyle(Object.assign({}, look.options, { color: "rgba(117, 117, 117, 1)" }));
                }

                base = look.placeholder;
            }

            const options = paragraphOf(box.style).options;

            paragraph.begin(base, { align: options.align, rtl: options.rtl, wrap: multiline && options.wrap });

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
        const insets = insetsOf(box.style);
        const multiline = box.node[s_Local] === "textarea";
        const width = Math.max((canvas.layoutWidth || 0) - insets.left - insets.right, 0);
        const height = Math.max((canvas.layoutHeight || 0) - insets.top - insets.bottom, 0);
        const field = this.fieldOf(box);
        const paragraph = field.paragraph;

        paragraph.layout(width);

        return {
            field, paragraph, multiline, left: insets.left, width, height,
            /* One line is in the middle */
            top: insets.top + (multiline ? 0 : (height - paragraph.height) / 2)
        };
    }

    /* The offset in the value of a field of the place between two characters that is the closest to the mouse */
    offsetIn(box, native) {
        const place = this.fieldPlace(box);
        const at = box.canvas.getDimensions();

        if (place.field.placeholder) {
            return 0;
        }

        const x = native.x - at.aleft - place.left + place.field.x;
        const y = native.y - at.atop - place.top + place.field.y;

        return place.paragraph.offsetAt(x, Math.max(Math.min(y, place.paragraph.height - 1), 0));
    }

    paintField(box, ctx) {
        const node = box.node;
        const place = this.fieldPlace(box);
        const { field, paragraph, multiline } = place;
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

            if (focused && typeof globalThis.setTextInputArea == "function") {
                /* Where the system shows what it has for the text that is typed */
                const at = box.canvas.getDimensions();

                globalThis.setTextInputArea(at.aleft + place.left - field.x + caret[0], at.atop + place.top - field.y + caret[1],
                                            1, caret[2]);
            }
        }

        field.x = multiline ? 0 : Math.max(Math.min(field.x, Math.ceil(paragraph.maxWidth) + 1 - place.width), 0);
        field.y = multiline ? Math.max(Math.min(field.y, paragraph.height - place.height), 0) : 0;

        const x = place.left - field.x, y = place.top - field.y;
        const insets = insetsOf(box.style);
        /*
            Where the system shows the caret and the selection itself, with its handles, its magnifier and
            its menu (iOS), it's told where the text is, and the field doesn't draw them. A password too :
            its paragraph has a dot for each UTF-16 unit of the text, so its offsets are the ones of the text.
            The caret has the color of caret-color ("auto" : the tint of the system)
        */
        const system = focused && typeof globalThis.setTextInputLayout == "function"
                       && globalThis.setTextInputLayout(box.canvas, paragraph, x, y, caretColorOf(box.style)) === true;

        field.system = system;

        ctx.save();
        ctx.beginPath();
        ctx.rect(place.left, multiline ? insets.top : 0, place.width, multiline ? place.height : box.canvas.layoutHeight || 0);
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
            const color = valueOf(box.style, "caret-color");

            ctx.fillStyle = (color === "auto" ? null : paintColor(color)) || textStyleOf(box.style).color || "rgba(0, 0, 0, 1)";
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

        if (box !== undefined && !box.dead && box.canvas !== null) {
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

        if (box !== undefined && !box.dead && box.field && box.field.system) {
            /* The system blinks its own caret */
            this.caretOn = true;

            return;
        }

        this.caretOn = !this.caretOn;

        if (box !== undefined && !box.dead && box.canvas !== null) {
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
    paintControl(box, ctx, width, height) {
        const node = box.node;
        const local = node[s_Local];

        if (local !== "input" && local !== "select") {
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

        const label = local === "input" ? buttonLabel(node) : null;
        const text = local === "select" ? (node.selectedOptions[0] ? node.selectedOptions[0].text : "")
                     : (label === null ? `${node.value}` : label);
        const color = style.color;

        if (text === "" || color === null) {
            return;
        }

        const borders = bordersOf(box.style);
        const left = pixels(valueOf(box.style, "padding-left")) + (borders === null ? 0 : borders.left);

        setFont(ctx, style);
        ctx.fillStyle = color;
        ctx.textBaseline = "middle";

        ctx.fillText(text, left, height / 2);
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
                const origin = this.originOf(target);

                at = this.offsetAt = { native, target, left: origin === null ? NaN : origin[0],
                                       top: origin === null ? NaN : origin[1] };
            }

            if (Number.isFinite(at.left) && Number.isFinite(at.top)) {
                uievents.setOffset(event, native.x - at.left, native.y - at.top);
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
        const system = focusing.activeOf(this.doc) === element && box !== undefined && !box.dead
                       && box.field !== null && box.field !== undefined && box.field.system === true;

        focusing.focus(element, "mouse");

        if (!system && focusing.activeOf(this.doc) === element && focusing.isTextField(element) && box !== undefined
            && !box.dead && box.canvas !== null) {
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
        const target = this.targetOf(native);

        if (target === null) {
            return;
        }

        const button = Math.max((native.which | 0) - 1, 0);
        const send = this.muted(target) ? () => true : (...args) => this.fire(...args);

        this.over = native.target || null;

        if (this.barMouse(type, native, target, button)) {
            return;
        }

        this.hoverTo(target, native);

        switch (type) {
            case "mousemove":
                this.fire(this.capturedBy(1) || target, "pointermove", native);
                this.fire(target, "mousemove", native);

                if (this.selecting !== null) {
                    const { box, anchor, clicks } = this.selecting;

                    if (box.dead || box.canvas === null || !(this.buttons & 1)) {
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

                this.fire(this.capturedBy(1) || target, cancelled ? "pointercancel" : "pointerup", native,
                          { button, detail: this.clicks });

                if (this.buttons === 0) {
                    this.releaseCapture(null, 1);
                }

                send(target, "mouseup", native, { button, detail: this.clicks });

                /* A finger that leaves isn't a mouse that stays where it is : there is no pointer anymore */
                const gone = cancelled || Boolean(native.touch);

                /* A long press showed a menu (longPress()) : its release clicks nothing */
                const pressedLong = this.pressedLong === true && Boolean(native.touch);

                this.pressedLong = false;

                if (!cancelled && !pressedLong && down !== null && down.isConnected) {
                    /* A click is for what has both the element pressed and the one released */
                    let common = target;

                    while (common !== null && !common.contains(down)) {
                        common = common.parentElement;
                    }

                    if (common !== null) {
                        const click = this.muted(common) ? () => true : (...args) => this.fire(...args);

                        click(common, button == 2 ? "contextmenu" : (button == 0 ? "click" : "auxclick"), native,
                                  { button, detail: this.clicks });
                    }
                }

                if (gone) {
                    this.leave();
                }
                break;
            }
            case "dblclick":
                send(target, "dblclick", native, { detail: 2 });
                break;
            case "mousewheel": {
                const box = target[s_Box];

                /* In points, as the system says them (its acceleration, its momentum) : not whole numbers */
                const dx = Number(native.xrel) || 0, dy = Number(native.yrel) || 0;

                if (this.fire(target, "wheel", native, { deltaX: -dx, deltaY: -dy, deltaMode: 0 })
                    && box !== undefined && box.field !== null && box.canvas !== null) {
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
/* The box that scrolls for an element : the window for the root element */
function scrollerOf(element) {
    if (main === null) {
        return null;
    }

    const box = element === main.doc.documentElement ? main.root : element[s_Box];

    return box === undefined || box.dead || box.canvas === null ? null : box;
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
    The sizes are the ones of the last layout : what changed since (an element that was added) is
    only known at the next frame. A position that is set is kept in its limits after that layout,
    so "scrollTop = scrollHeight" goes to the end of what was just added.
*/
function defineScrolling() {
    /* Without its borders, as clientWidth and clientHeight */
    const size = (index, before, after) => function () {
        const box = scrollerOf(this);

        if (box === null) {
            return 0;
        }

        const borders = box.style === null ? null : bordersOf(box.style);

        return Math.max(main.contentOf(box)[index] - (borders === null ? 0 : borders[before] + borders[after]), 0);
    };

    const client = (name, before, after) => function () {
        const box = scrollerOf(this);

        if (box === null) {
            /* A display whose boxes aren't all here tells */
            return main !== null && main.clientSize !== undefined ? main.clientSize(this, name === "layoutWidth") : 0;
        }

        const borders = box.style === null ? null : bordersOf(box.style);

        return Math.max(Math.round(box.canvas[name] || 0) - (borders === null ? 0 : borders[before] + borders[after]), 0);
    };

    const position = (name, index) => ({
        get() {
            const box = scrollerOf(this);

            return box === null ? 0 : box.canvas[name];
        },
        set(value) {
            const box = scrollerOf(this);

            if (box !== null) {
                main.scrollTo(box, index === 0 ? Number(value) : undefined, index === 1 ? Number(value) : undefined);
            }
        },
        enumerable: true, configurable: true
    });

    const scrollTo = function scrollTo(...args) {
        const box = scrollerOf(this);

        if (box !== null) {
            main.scrollTo(box, ...scrollArguments(args));
        }
    };

    Object.defineProperties(tree.Element.prototype, {
        scrollTop: position("scrollTop", 1),
        scrollLeft: position("scrollLeft", 0),
        scrollWidth: { get: size(0, "left", "right"), enumerable: true, configurable: true },
        scrollHeight: { get: size(1, "top", "bottom"), enumerable: true, configurable: true },
        clientWidth: { get: client("layoutWidth", "left", "right"), enumerable: true, configurable: true },
        clientHeight: { get: client("layoutHeight", "top", "bottom"), enumerable: true, configurable: true },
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
                const box = scrollerOf(this);

                if (box !== null) {
                    const [left, top] = scrollArguments(args);

                    main.scrollTo(box, left === undefined ? undefined : box.canvas.scrollLeft + left,
                                  top === undefined ? undefined : box.canvas.scrollTop + top);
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

    /* The fingers of a touch screen */
    windowing.hooks.finger = (native) => main.finger(native);
    windowing.hooks.media = () => sheets.updateMediaQueryLists();

    /* What the focus and the text fields ask */
    focusing.hooks.rendered = (element) => main.rendered(element);
    editing.hooks.reveal = (element) => main.reveal(element);
    editing.hooks.paragraph = (element) => {
        const box = element[s_Box];

        return box === undefined || box.dead || box.canvas === null ? null : main.fieldPlace(box).paragraph;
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

export { install, Display, s_Box };
