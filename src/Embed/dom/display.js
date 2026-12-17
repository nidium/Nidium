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
    - a block is a column whose children are stretched;
    - grids, floats and tables aren't laid out (a table row is a row).

    Text is laid out by the paragraphs of nidium (Paragraph, TextStyle) :
    - what a box has of text and inline boxes, between two blocks, is a
      "run" : one paragraph, drawn by one canvas that Yoga measures with it
      (canvas.setMeasure()), so the height of the text is known by the
      layout. A box that only has text is that canvas itself;
    - an inline box that only has text (a "span" : no padding, border nor
      margin) has no canvas : it's a style of the paragraph, and the mouse
      finds it from the place of its text;
    - the other inline boxes (inline-block, controls, a span with a padding)
      are "atoms" : a place kept in the text (a placeholder), where their
      canvas is put once the layout gave their size and the lines of the
      text ("_onafterlayout" hook : place()). They don't break in lines;
    - an inline box that has a block inside is displayed as a block.
*/

import OS from "OS";
import * as tree from "./tree.js";
import * as html from "./html.js";
import * as css from "./css.js";
import * as values from "./cssvalues.js";
import * as cascade from "./cascade.js";
import * as selectors from "./selectors.js";
import * as events from "./events.js";
import * as uievents from "./uievents.js";
import * as focusing from "./focus.js";
import * as editing from "./editing.js";
import * as painting from "./paint.js";
import * as images from "./images.js";
import * as media from "./media.js";
import { NativeDisplay } from "./display-native.js";
import { makeStyloDisplay } from "./display-stylo.js";

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS, s_Data } = tree.symbols;
const { ELEMENT_NODE, TEXT_NODE, HTML_NS } = tree.constants;
const { getAttr } = tree.internals;
const { s_Value, s_Checked } = html.symbols;
const { rawValue, selectionOf } = html.internals;
const { s_Edit } = editing.symbols;
const { valueOf, SUBTREE } = cascade;
const { MouseEvent, PointerEvent, WheelEvent } = uievents.interfaces;

const { s_Picture, s_Formats, s_Surface } = html.symbols;

const s_Box = Symbol("box");
/* On a canvas that tells when the wheel scrolls it */
const s_Scrolls = Symbol("scrolls");
/* What the URLs of the styles are relative to : the document that is displayed */
let baseURL = "about:blank";
/* The run of text a canvas draws */
const s_Run = Symbol("run");
/* On a canvas that is a part of a box (its bar, the surface of a <canvas>) : this box */
const s_PartOf = Symbol("partOf");
/* On the surface of a <canvas> : it was given its layout */
const s_Fit = Symbol("fit");
/* How wide the side of a box where its bar is : the mouse there is on the bar */
const LANE = 15;

/* How a box lays out its children (BLOCK, FLEX), and what a box is in its parent : also an atom of its text */
const BLOCK = 0, ATOM = 1, FLEX = 2;
/* In a run : the style that was pushed ends */
const POP = { pop: true };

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

if (["mac", "osx", "darwin"].includes(`${OS.platform}`.toLowerCase())) {
    /* The font of the system (San Francisco) has no family that is listed : CoreText knows it by these names */
    for (const name of ["system-ui", "ui-sans-serif", "-apple-system", "blinkmacsystemfont"]) {
    genericFonts[name] = ".AppleSystemUIFont";
    }

    genericFonts["ui-monospace"] = ".AppleSystemUIFontMonospaced";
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

/* The lines an element draws on its text, null without any */
function decorationOf(style) {
    let decoration = style.decoration;

    if (decoration === undefined) {
    const line = valueOf(style, "text-decoration-line");
    const lines = (line.indexOf("underline") != -1 ? 1 : 0) | (line.indexOf("overline") != -1 ? 2 : 0)
                  | (line.indexOf("line-through") != -1 ? 4 : 0);

    if (lines === 0) {
        decoration = null;
    } else {
        const kind = valueOf(style, "text-decoration-style");
        const color = paintColor(valueOf(style, "text-decoration-color")) || paintColor(style.inh.color) || 0;

        decoration = { lines, color, kind, key: `${lines}/${color}/${kind}` };
    }

    style.decoration = decoration;
    }

    return decoration;
}

/* The lines of an element and the ones of what it's in : the text of its children has both */
function mergeDecoration(outer, own) {
    if (own === null || outer === null) {
    return own === null ? outer : own;
    }

    const lines = outer.lines | own.lines;

    return lines === own.lines ? own : { lines, color: own.color, kind: own.kind, key: `${lines}/${own.color}/${own.kind}` };
}

/* How far under its line the text of a box is : vertical-align */
function shiftOf(style, text) {
    const align = valueOf(style, "vertical-align");

    if (align === "baseline") {
    return 0;
    }

    return align === "super" ? -text.size * 0.4 : (align === "sub" ? text.size * 0.2 : (align.endsWith("px") ? -parseFloat(align) : 0));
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

function transformText(text, kind) {
    switch (kind) {
    case "uppercase":
        return text.toUpperCase();
    case "lowercase":
        return text.toLowerCase();
    case "capitalize":
        return text.replace(/(^|\s)\S/g, (match) => match.toUpperCase());
    default:
        return text;
    }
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

/*
    What canvas.setLayout() takes, for a box that is a child of a block (|itemOf| is BLOCK), an item of a
    flex container (FLEX) or an atom of a text (ATOM).
*/
function layoutOf(style, itemOf, node) {
    const display = style.display;
    const position = valueOf(style, "position");
    /* An atom is put where its text has its place */
    const absolute = position === "absolute" || position === "fixed" || itemOf === ATOM;
    /* "fixed" is for a canvas what isn't scrolled with the rest of its parent : such a box is only out of the flow */
    const out = {
    position: itemOf === ATOM || position === "fixed" ? "absolute" : position, boxSizing: valueOf(style, "box-sizing")
};

    if (display === "contents") {
        out.display = "contents";
        return out;
    }

    /* Its children */
    if (display === "flex" || display === "inline-flex") {
        out.flexDirection = valueOf(style, "flex-direction");
        out.flexWrap = valueOf(style, "flex-wrap");
        out.justifyContent = valueOf(style, "justify-content");
        out.alignItems = keyword(valueOf(style, "align-items"), "stretch");
        out.alignContent = keyword(valueOf(style, "align-content"), "stretch");
        out.rowGap = length(valueOf(style, "row-gap"));
        out.columnGap = length(valueOf(style, "column-gap"));
    } else if (display === "table-row") {
        out.flexDirection = "row";
    } else {
        const align = blockAlign(style);

        if (align !== null) {
            out.justifyContent = align;
        }
    }

    /* Its size, which an inline box only has when it's a picture or a control (a replaced element of CSS) */
    if (display !== "inline" || (node !== null && intrinsicSize(node, style) !== null)) {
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

    if (position !== "static" && itemOf !== ATOM) {
        out.top = length(valueOf(style, "top"));
        out.right = length(valueOf(style, "right"));
        out.bottom = length(valueOf(style, "bottom"));
        out.left = length(valueOf(style, "left"));
    }

    if (valueOf(style, "overflow-x") !== "visible" || valueOf(style, "overflow-y") !== "visible") {
        /* What scrolls isn't made smaller to fit */
        out.overflow = node === null && scrollOf(style) !== null ? "scroll" : "hidden";

        if (out.overflow === "scroll" && out.position === "static") {
            /*
                The boxes it has that are out of the flow are placed in it : they are scrolled and
                clipped by its canvas anyway, and its bar is one of them
            */
            out.position = "relative";
        }
    }

    if (node !== null) {
        const size = intrinsicSize(node, style);

        const autoWidth = out.width === undefined || out.width === "auto";
        const autoHeight = out.height === undefined || out.height === "auto";

        if (size !== null && size.length === 3 && autoWidth !== autoHeight && size[0] > 0 && size[1] > 0) {
            /* An image that is given one of its sizes : the other follows */
            const given = autoWidth ? out.height : out.width;

            if (typeof given == "number" && out.aspectRatio === undefined) {
                /* In pixels : the proportions are the ones of what is inside its paddings and its borders */
                const outer = out.boxSizing === "border-box";
                const across = pixels(out.paddingLeft) + pixels(out.paddingRight) + (borders === null ? 0 : borders.left + borders.right);
                const along = pixels(out.paddingTop) + pixels(out.paddingBottom) + (borders === null ? 0 : borders.top + borders.bottom);

                if (autoHeight) {
                    out.height = Math.max(given - (outer ? across : 0), 0) * size[1] / size[0] + (outer ? along : 0);
                } else {
                    out.width = Math.max(given - (outer ? along : 0), 0) * size[0] / size[1] + (outer ? across : 0);
                }
            } else if (out.aspectRatio === undefined) {
                out.aspectRatio = size[0] / size[1];
            }
        } else if (size !== null) {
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
        }
    }

    return out;
}

const sides = ["top", "right", "bottom", "left"];

/* True for a box that has no padding, border nor margin, and paints nothing but a color : what a span can be */
function isPlain(style) {
    let plain = style.plain;

    if (plain === undefined) {
        plain = bordersOf(style) === null && valueOf(style, "background-image") === "none"
                && valueOf(style, "box-shadow") === "none" && valueOf(style, "backdrop-filter") === "none"
                && outlineOf(style) === null;

        for (let i = 0; plain && i < 4; i++) {
            plain = !parseFloat(valueOf(style, `padding-${sides[i]}`)) && !parseFloat(valueOf(style, `margin-${sides[i]}`));
        }

        style.plain = plain;
    }

    return plain;
}

/*
    Where align-content puts what a block has, when it's higher than it : "center" or "flex-end" (what
    Yoga calls them), null at its top. It's what centers the label of a button.
*/
function blockAlign(style) {
    const display = style.display;

    if (display === "flex" || display === "inline-flex" || display === "contents" || display === "table-row") {
        return null;
    }

    const value = valueOf(style, "align-content").replace(/^(un)?safe\s+/, "");

    return value === "center" ? "center" : (value === "end" || value === "flex-end" ? "flex-end" : null);
}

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

/* True when the canvas of a box can be the one of its text : what is around its text is known without Yoga */
function ownsText(style) {
    let owns = style.ownsText;

    if (owns === undefined) {
        /* A text that is moved in its box has its own canvas, that Yoga places */
        owns = style.display !== "contents" && style.display !== "table-row" && blockAlign(style) === null
               && scrollOf(style) === null;

        for (let i = 0; owns && i < 4; i++) {
            owns = !valueOf(style, `padding-${sides[i]}`).endsWith("%");
        }

        style.ownsText = owns;
    }

    return owns;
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

            const color = format.color === undefined ? null : paintColor(format.color);
            const background = format.background === undefined ? null : paintColor(format.background);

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

/* What the place of an atom in its text needs : its margins, and how it's aligned (see Paragraph.placeholder()) */
function atomOf(style) {
    let atom = style.atom;

    if (atom === undefined) {
        const margin = (side) => {
            const value = valueOf(style, `margin-${side}`);

            return value.endsWith("px") ? parseFloat(value) || 0 : 0;
        };
        const align = valueOf(style, "vertical-align");
        const top = margin("top");

        atom = style.atom = {
            top, width: margin("left") + margin("right"), height: top + margin("bottom"),
            align: align === "middle" ? 1 : (align === "top" || align === "text-top" ? 2
                   : (align === "bottom" || align === "text-bottom" ? 3 : 0))
        };
    }

    return atom;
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
    NIDIUM_BOX_PAINT chooses who paints the boxes : "native" (canvas.setBox() : a BoxStyle and the
    paragraph of the box, without a 2D context nor any JS when it's painted) or "js" (Display.paint(),
    a "paint" listener on the 2D context of the canvas). What native doesn't have is painted in JS
    either way : the layers of a background, the fields, the images and the controls.
*/
const nativePaint = !(typeof process == "object" && process.env && process.env.NIDIUM_BOX_PAINT === "js");

/* Who paints the canvas of a box (box.painter) */
const NOBODY = 0, SCRIPT = 1, NATIVE = 2;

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

/*
    The BoxStyle of what paintOf() gives, the same one for each box that has this style. |bare| : without
    its background, for the box that gave it to the window (Display.propagated)
*/
function boxStyleOf(paint, bare) {
    const key = bare ? "bareStyle" : "boxStyle";
    let style = paint[key];

    if (style === undefined) {
        const { borders, colors, outline, shadows, background, effect } = paint;

        style = paint[key] = new BoxStyle({
            background: bare ? null : background,
            radius: paint.radiusPercent ? `${paint.radius}%` : paint.radius,
            borderWidth: borders === null ? 0 : [borders.top, borders.right, borders.bottom, borders.left],
            borderColor: colors, shadows, outline, effect
        });
    }

    return style;
}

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
    What Display.adjust() knows how to change alone : a length of Yoga (its number for
    canvas.setLayoutLength()), the opacity, what is painted
*/
const LENGTHS = 16, OPACITY = 32, PAINTED = 64;
const adjustable = new Map([
    ["top", 0], ["right", 1], ["bottom", 2], ["left", 3], ["width", 4], ["height", 5], ["min-width", 6],
    ["min-height", 7], ["max-width", 8], ["max-height", 9], ["opacity", OPACITY]
]);

for (const name of ["background-color", "background-image", "background-size", "background-position",
                    "background-repeat", "background-origin", "background-clip", "box-shadow",
                    "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius",
                    "border-bottom-left-radius", "backdrop-filter"]) {
    adjustable.set(name, PAINTED);
}

/* The properties of a style where what is worked out of it is kept (paintOf(), insetsOf()...) */
const keptPainted = ["borders", "decoration", "insets", "ownsText", "padding", "paragraph", "scrolls"];
const kept = keptPainted.concat(["paint", "outline", "plain"]);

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

class Display {
    constructor(doc, engine) {
        const canvas = new Canvas();

        this.doc = doc;
        this.engine = engine;
        /* The boxes whose children have to be looked at again */
        this.structure = new Set();
        /* The runs that have atoms, which are placed after the layout; something may have moved them */
        this.atomic = new Set();
        this.moved = false;
        this.passes = 0;
        this.unsettled = 0;
        this.stamp = 0;
        this.width = -1;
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
        this.pointed = null;
        this.pointer = "default";

        /* Text fields : the one whose text the mouse selects, and the caret, which blinks */
        this.selecting = null;
        this.caretOn = true;
        this.blinker = null;
        this.windowActive = true;

        /* The boxes that scroll, the ones that were since the last frame, and what hides their bars */
        this.scrollers = new Set();
        this.scrolled = new Set();
        this.barTimer = null;

        canvas.ownSurface = false;
        /* A document that is higher than the window is scrolled */
        canvas.setLayout({ width: "100%", height: "100%", overflow: "scroll" });
        canvas.scrollableY = true;
        canvas.addEventListener("paint", () => this.paintViewport());

        /* The box of the document : the window */
        this.root = this.createBox(doc, canvas);
        this.root.holder = this.root;
        this.root.scrolls = { x: false, y: true };
        this.scrollers.add(this.root);
        this.watchScroll(this.root, canvas);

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
    createBox(node, canvas = null) {
        const box = {
            node, canvas, run: false,
            /* The computed style of an element, null for the document */
            style: null,
            /* What has its canvas : a box, or the run it's an atom of. Null when it isn't displayed */
            holder: null,
            /* What its canvas has, in order : boxes and runs */
            children: [],
            /* Its runs of text, and the one its own canvas draws when it has nothing else */
            runs: [], own: null,
            mode: BLOCK,
            /* The box of the parent of its node */
            up: null,
            /* The box, and what it is in it (BLOCK, FLEX, ATOM), the layout was made for */
            parent: null, itemOf: -1,
            leaf: false, br: false, inlineLevel: false, outOfFlow: false, field: null,
            /*
                An inline box that only has text : a span, a part of the text of |up| without a canvas,
                unless a block is in it. |level| : how its children have to be looked at with that text.
            */
            inline: false, span: false, level: -1,
            /* An atom : the size and the baseline its text keeps a place for, and where that place is */
            width: 0, height: 0, baseline: 0, left: 0, top: 0,
            /* The layout has to be given to the canvas, the box left the tree and may come back, or is gone */
            dirty: true, stale: false, dead: false,
            /* What it scrolls (see scrollOf()), and the canvas of its bar */
            scrolls: null, bar: null, barUntil: 0,
            /* The canvas a <canvas> draws on, once it's in the one of its box */
            surface: null,
            /* Where the thumb of its bar was last drawn and how high, wider under the mouse */
            barTop: -1, barSize: 0, barWide: false,
            painter: NOBODY, opacity: 1, stamp: 0
        };

        if (canvas !== null) {
            canvas.ownSurface = false;
            canvas[s_Box] = box;
        }

        node[s_Box] = box;

        return box;
    }

    boxOf(node) {
        return node === this.doc ? this.root : node[s_Box];
    }

    /* The canvas of a box, created when something needs it : a span has none */
    canvasOf(box) {
        let canvas = box.canvas;

        if (canvas === null) {
            canvas = box.canvas = new Canvas();
            canvas.ownSurface = false;
            canvas[s_Box] = box;
            box.bar = null;
            box.surface = null;
            box.painter = NOBODY;
            box.dirty = true;

            if (box.opacity !== 1) {
                canvas.opacity = box.opacity;
            }

            if (paintOf(box.style) !== null || box.leaf) {
                this.paints(box);
            }

            this.around(box);
            this.region(box);
        }

        return canvas;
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

        const effect = paint === null || box.painter === NATIVE ? null : paint.effect;

        if (box.canvas !== null && box.canvas.backgroundEffect !== effect) {
            box.canvas.backgroundEffect = effect;
        }
    }

    /*
        "app-region: drag" : a press on the box, and on what it has, moves the window (one without
        title bar, <titlebar>hidden</titlebar>); "no-drag" : not on this one (a button in a bar
        that drags). The canvases tell nidium, which answers the system at each press.
    */
    region(box) {
        if (box.canvas === null) {
            return;
        }

        const region = box.style === null ? "none" : valueOf(box.style, "app-region");
        const drag = region === "drag" ? true : region === "no-drag" ? false : null;

        if ((box.drag ?? null) !== drag) {
            box.drag = drag;
            box.canvas.windowDrag = drag;
        }
    }

    /* Takes the canvas of a box, or of a run, out of the one it's in */
    detach(item) {
        if (item.holder !== null) {
            item.canvas.removeFromParent();
            item.holder = null;
        }
    }

    /* The box and the ones inside are forgotten (display: none) */
    drop(box) {
        if (box.canvas !== null) {
            this.detach(box);
        }

        this.forget(box);
    }

    forget(box) {
        box.dead = true;
        box.node[s_Box] = undefined;

        if (box.surface !== null) {
            /* What the <canvas> draws on is kept by the element : it may be displayed again */
            box.surface.removeFromParent();
            box.surface[s_PartOf] = undefined;
            box.surface = null;
        }
        this.structure.delete(box);

        for (const run of box.runs) {
            run.dead = true;
            this.atomic.delete(run);
        }

        for (let node = box.node[s_First]; node !== null; node = node[s_Next]) {
            if (node[s_NodeType] === ELEMENT_NODE && node[s_Box] !== undefined) {
                this.forget(node[s_Box]);
            }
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

    /* The canvas paints from now on, or what it paints changed : its style, its text */
    paints(box) {
        if (box.painter !== SCRIPT) {
            const paint = box.style === null ? null : paintOf(box.style);
            const bare = box === this.propagated;

            if (nativePaint && !box.leaf && box !== this.root && (paint === null || paint.layers === null || bare)) {
                box.painter = NATIVE;
                box.canvas.setBox(paint === null ? null : boxStyleOf(paint, bare), box.own === null ? null : box.own.paragraph);

                return;
            }

            if (box.painter === NATIVE) {
                /* It has something that is painted here now : it stays so, its canvas has a 2D context */
                box.canvas.setBox(null);
            }

            box.painter = SCRIPT;
            box.canvas.addEventListener("paint", () => this.paint(box));
        }

        box.canvas.requestPaint();
    }

    /* The children of |box| have to be looked at again, by the box that has its text when it's a part of one */
    restructure(box) {
        while (box.span && box.up !== null) {
            box = box.up;
        }

        if (box.inline && box.up !== null) {
            /* An inline box that had a block inside may be a part of the text of its parent again */
            let up = box.up;

            while (up.span && up.up !== null) {
                up = up.up;
            }

            this.structure.add(up);
        }

        this.structure.add(box);
    }

    /*
        The style of a box is the one it had (|old|) but for the values of a few properties (|names|),
        what an animation does at each frame : when these are only lengths Yoga takes, the opacity or
        what is painted, they are given as they are. false when the box has to be looked at as a whole.
    */
    adjust(box, style, old, names) {
        const canvas = box.canvas;

        if (canvas === null || box.leaf || box.inline || box.inlineLevel || box.span || box.dirty
            || style.display === "contents" || style.display === "table-cell") {
            return false;
        }

        let kinds = 0;

        for (let i = 0; i < names.length; i++) {
            const kind = adjustable.get(names[i]);

            if (kind === undefined) {
                return false;
            }

            kinds |= kind < LENGTHS ? LENGTHS : kind;
        }

        /* What was worked out of the style it had and doesn't read these properties */
        for (const key of kinds & PAINTED ? keptPainted : kept) {
            if (old[key] !== undefined) {
                style[key] = old[key];
            }
        }

        box.style = style;

        if (kinds & LENGTHS) {
            const positioned = valueOf(style, "position") !== "static";

            for (let i = 0; i < names.length; i++) {
                const which = adjustable.get(names[i]);

                /* "top", "left"... are nothing for a box that is static */
                if (which < LENGTHS && (which >= 4 || positioned)) {
                    canvas.setLayoutLength(which, length(valueOf(style, names[i])));
                }
            }
        }

        if (kinds & OPACITY) {
            const opacity = parseFloat(valueOf(style, "opacity"));

            if (opacity !== box.opacity) {
                box.opacity = opacity;
                canvas.opacity = opacity;
            }
        }

        if ((kinds & PAINTED) && (box.painter || paintOf(style) !== null)) {
            this.paints(box);
            this.around(box);
        }

        return true;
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
                    this.restructure(parentBox);
                }
            }

            return null;
        }

        const created = box === undefined;

        if (created) {
            box = this.createBox(node);
            box.leaf = node[s_NS] !== HTML_NS || leaves.has(node[s_Local]);
            box.br = node[s_NS] === HTML_NS && node[s_Local] === "br";
        }

        const old = box.style;
        const stale = box.stale;

        box.stale = false;
        box.up = parentBox;

        if (old !== style && !created && !stale && style.delta !== undefined && style.delta.from === old
            && this.adjust(box, style, old, style.delta.names)) {
            /* Only where it is, how big, or what it paints : the rest of its style is the one it had */
        } else if (old !== style) {
            const display = style.display;
            const position = valueOf(style, "position");
            const inlineLevel = inlineDisplays.has(display);
            const outOfFlow = position === "absolute" || position === "fixed";

            /* What is in the text of its parent, or was, changes that text */
            if (!fromSync && (created || inlineLevel || box.inlineLevel || outOfFlow !== box.outOfFlow)) {
                this.restructure(parentBox);
            }

            box.style = style;
            box.inlineLevel = inlineLevel;
            box.outOfFlow = outOfFlow;
            box.inline = display === "inline" && !box.leaf && !outOfFlow && isPlain(style);
            box.mode = display === "flex" || display === "inline-flex" ? FLEX : BLOCK;
            box.dirty = true;

            if (!box.inline) {
                box.span = false;
            }

            const opacity = parseFloat(valueOf(style, "opacity"));

            if (opacity !== box.opacity) {
                box.opacity = opacity;

                if (box.canvas !== null) {
                    box.canvas.opacity = opacity;
                }
            }

            if (box.canvas !== null && (box.painter || paintOf(style) !== null || box.leaf)) {
                this.paints(box);
                this.around(box);
            }

            this.region(box);
        } else if (stale && !fromSync) {
            this.restructure(parentBox);
        }

        if (!box.leaf) {
            const sync = level === 2 || stale ? 2 : (old !== style ? (created ? 0 : 1) : -1);

            if (sync >= 0) {
                if (box.inline) {
                    /* Its children are looked at with the text it's a part of : collect() */
                    if (sync > box.level) {
                        box.level = sync;
                    }

                    if (!fromSync) {
                        this.restructure(parentBox);
                    }
                } else {
                    this.syncChildren(box, sync);
                }
            }
        }

        if (box.dirty && !fromSync && !box.inlineLevel && box.parent !== null && !this.structure.has(parentBox)) {
            this.layout(box, box.parent, box.itemOf);
        }

        return box;
    }

    /*
        What the canvas of |box| has, in the order of the document : the boxes of the children of its node
        and the runs of its text.
        |level| : 0 for the children that have no box yet, 1 computes the style of each child again,
        2 the styles of everything under it.
    */
    syncChildren(box, level) {
        this.structure.delete(box);

        if (box.leaf) {
            return;
        }

        const canvas = this.canvasOf(box);
        const flex = box.mode === FLEX;
        const pen = {
            box, flex, list: [], runs: 0,
            wrap: box.style === null || paragraphOf(box.style).options.wrap,
            /* The run that is collected : see endRun() */
            ops: [], spans: [], atoms: [], out: [], length: 0, last: 0, content: false, trim: -1, newline: -1
        };

        this.collect(box, level, pen, true, box.style === null ? null : decorationOf(box.style));
        this.endRun(pen);

        const runs = box.runs;

        for (let i = pen.runs; i < runs.length; i++) {
            this.dropRun(runs[i]);
        }

        if (runs.length > pen.runs) {
            runs.length = pen.runs;
        }

        const list = pen.list;
        const first = list.length === 1 ? list[0] : null;
        /* A box that only has text is the canvas of that text */
        const own = first !== null && first.run === true && first.atoms.length === 0 && !flex && ownsText(box.style)
                    ? first : null;

        if (box.own !== null && box.own !== own) {
            this.disown(box);
        }

        if (own !== null) {
            if (box.own !== own) {
                if (own.children.length > 0) {
                    this.order(own, []);
                }

                this.detach(own);
                this.order(box, []);

                own.self = true;
                own.canvas = own.leaf = canvas;
                own.changed = true;
                box.own = own;
                canvas[s_Run] = own;
            }

            if (own.changed) {
                own.changed = false;
                canvas.setMeasure(own.paragraph);
                this.paints(box);
            }

            return;
        }

        /* Text gets narrower in a row, never lower than its lines */
        const shrink = flex && !valueOf(box.style, "flex-direction").startsWith("column") ? 1 : 0;

        for (let i = 0; i < list.length; i++) {
            const item = list[i];

            if (item.run === true) {
                this.settle(item, shrink);
            } else if (item.dirty || item.itemOf !== box.mode || item.parent !== box) {
                this.layout(item, box, box.mode);
            }
        }

        this.order(box, list);
    }

    /*
        Goes through the children of the node of |parent| : the box that is synchronized (|top|) or a span of
        its text. Text, spans and atoms are added to the run of |pen|, a block ends it.
        |decoration| : the lines drawn on the text of |parent|.
        Returns false when a span has a block inside : it isn't one.
    */
    collect(parent, level, pen, top, decoration) {
        const text = parent.style === null ? null : textStyleOf(parent.style);
        /* The children of a flex container are its items, whatever they are */
        const items = top && pen.flex;

        for (let node = parent.node[s_First]; node !== null; node = node[s_Next]) {
            const type = node[s_NodeType];

            if (type === TEXT_NODE) {
                if (text !== null) {
                    this.addText(pen, node[s_Data], text);
                }

                continue;
            }

            if (type !== ELEMENT_NODE) {
                continue;
            }

            let child = node[s_Box];

            if (child === undefined || level > 0 || child.stale) {
                child = this.update(node, parent, level === 2 ? 2 : 0, true);

                if (child === null) {
                    continue;
                }
            }

            if (child.br) {
                /* A line ends here */
                pen.newline = pen.ops.length;
                pen.ops.push("\n");
                pen.length++;
                pen.last = 0;
                pen.content = true;
                continue;
            }

            if (child.outOfFlow) {
                pen.out.push(child);
                continue;
            }

            if (child.inline) {
                const sync = child.level;

                child.level = -1;

                if (!items) {
                    const ops = pen.ops, spans = pen.spans, atoms = pen.atoms, out = pen.out;
                    const mark = [ops.length, spans.length, atoms.length, out.length, pen.length, pen.last, pen.content,
                                  pen.trim, pen.newline];
                    const lines = mergeDecoration(decoration, decorationOf(child.style));
                    const inner = textStyleOf(child.style);
                    const start = pen.length;

                    ops.push(nativeStyle(inner, lines, paintColor(valueOf(child.style, "background-color")),
                                         shiftOf(child.style, inner)));

                    if (this.collect(child, sync < 0 ? 0 : sync, pen, false, lines)) {
                        ops.push(POP);
                        spans.push(child, start, pen.length);

                        if (!child.span) {
                            this.toSpan(child);
                            child.span = true;
                        }

                        continue;
                    }

                    /* It has a block : everything it added is taken back, it's a block too */
                    ops.length = mark[0];
                    spans.length = mark[1];
                    atoms.length = mark[2];
                    out.length = mark[3];
                    pen.length = mark[4];
                    pen.last = mark[5];
                    pen.content = mark[6];
                    pen.trim = mark[7];
                    pen.newline = mark[8];

                    if (!top) {
                        child.level = sync;
                        return false;
                    }
                }

                if (child.span || child.canvas === null || sync >= 0) {
                    child.span = false;
                    this.syncChildren(child, sync < 0 ? 0 : sync);
                }
            } else if (child.inlineLevel && !items) {
                /* An atom : a place is kept for it in the text */
                pen.ops.push(child);
                pen.atoms.push(child);
                pen.length++;
                pen.last = 1;
                pen.content = true;
                pen.newline = -1;
                continue;
            }

            if (!top) {
                return false;
            }

            this.endRun(pen);
            pen.list.push(child);
        }

        return true;
    }

    /* Adds the data of a text node to the run of |pen|, as the white-space of its parent says */
    addText(pen, data, text) {
        let string = data;

        if (text.collapse) {
            string = text.newlines ? string.replace(/[ \t\r\f]*\n[ \t\r\f]*/g, "\n").replace(/[ \t\r\f]+/g, " ")
                                   : string.replace(/[ \t\n\r\f]+/g, " ");

            /* A space at the start of a line, or after another one, isn't displayed */
            if (pen.last !== 1 && string.charCodeAt(0) === 32) {
                string = string.substring(1);
            }
        }

        if (string === "") {
            return;
        }

        const end = string.charCodeAt(string.length - 1);

        if (text.transform !== "none") {
            string = transformText(string, text.transform);
        }

        if (text.nowrap && pen.wrap) {
            /* Text that doesn't break in a text that does */
            string = string.replace(/ /g, " ");
        }

        pen.last = text.collapse ? (end === 32 ? 2 : (end === 10 ? 0 : 1)) : 1;
        pen.trim = pen.ops.length;
        pen.newline = end === 10 ? pen.ops.length : -1;
        pen.ops.push(string);
        pen.length += string.length;
        pen.content = true;
    }

    /*
        The run of |pen| is complete : it's the next one of its box, which only makes its paragraph again if
        something changed. A run is what Paragraph is given, in order (|ops|) : a TextStyle to push, POP,
        a string, or the box of an atom.
    */
    endRun(pen) {
        const list = pen.list;

        if (pen.content) {
            const ops = pen.ops;
            const owner = pen.box;

            if (pen.last === 2) {
                /* The space that ends the last line isn't displayed */
                ops[pen.trim] = ops[pen.trim].substring(0, ops[pen.trim].length - 1);
                pen.length--;
            }

            if (pen.newline >= 0) {
                /* A line that ends the text has no line after it, but is one even when it's empty */
                const string = ops[pen.newline].substring(0, ops[pen.newline].length - 1);

                ops[pen.newline] = string === "" && pen.length === 1 ? "​" : string;
            }

            const index = pen.runs++;
            let run = owner.runs[index];

            if (run === undefined) {
                run = owner.runs[index] = {
                    run: true, owner, paragraph: new Paragraph(),
                    /* What is in the canvas of the owner, and the canvas that draws the text : the same one without atoms */
                    canvas: null, leaf: null, holder: null,
                    /* The canvas of the owner is both */
                    self: false,
                    ops: null, key: "", base: null,
                    /* The spans, with the offsets of their text : box, start, end... (the ones inside first) */
                    spans: [],
                    atoms: [], children: [],
                    /* The paragraph was made again; what the atoms were placed for */
                    changed: false, revision: -1,
                    shrink: -1, dead: false, stamp: 0
                };
            }

            const key = paragraphOf(owner.style).key;
            const base = nativeStyle(textStyleOf(owner.style), decorationOf(owner.style), null, 0);
            const before = run.ops;
            let same = before !== null && run.key === key && run.base === base && before.length === ops.length;

            for (let i = 0; same && i < ops.length; i++) {
                same = ops[i] === before[i];
            }

            run.spans = pen.spans;

            if (!same) {
                run.ops = ops;
                run.key = key;
                run.base = base;
                run.atoms = pen.atoms;
                run.changed = true;
                this.build(run);
            }

            list.push(run);
        }

        for (const box of pen.out) {
            list.push(box);
        }

        pen.ops = [];
        pen.spans = [];
        pen.atoms = [];
        pen.out = [];
        pen.length = 0;
        pen.last = 0;
        pen.content = false;
        pen.trim = -1;
        pen.newline = -1;
    }

    /* Makes the paragraph of a run */
    build(run) {
        const paragraph = run.paragraph;
        const ops = run.ops;

        paragraph.begin(run.base, paragraphOf(run.owner.style).options);

        for (let i = 0; i < ops.length; i++) {
            const op = ops[i];

            if (typeof op === "string") {
                if (op !== "") {
                    paragraph.text(op);
                }
            } else if (op === POP) {
                paragraph.pop();
            } else if (op.node !== undefined) {
                paragraph.placeholder(op.width, op.height, op.baseline, atomOf(op.style).align);
            } else {
                paragraph.push(op);
            }
        }

        run.revision = -1;
    }

    /* Gives a run its canvases, and its atoms theirs. |shrink| : how it gets narrower in its box */
    settle(run, shrink) {
        const atoms = run.atoms;
        let leaf = run.leaf;

        if (leaf === null) {
            leaf = run.leaf = run.canvas = new Canvas();
            leaf.ownSurface = false;
            leaf[s_Run] = run;

            if (nativePaint) {
                leaf.setBox(null, run.paragraph);
            } else {
                leaf.addEventListener("paint", () => this.paintRun(run));
            }

            run.shrink = -1;
            run.changed = true;
        }

        if (atoms.length > 0 && run.canvas === leaf) {
            /* The canvas that measures the text can't have children : both are in another one */
            const container = new Canvas();

            container.ownSurface = false;
            container[s_Run] = run;
            this.detach(run);
            container.add(leaf);
            leaf.setLayout({ flexShrink: 0 });
            run.canvas = container;
            run.shrink = -1;
        }

        if (run.shrink !== shrink) {
            run.shrink = shrink;
            run.canvas.setLayout(run.canvas === leaf ? { flexShrink: shrink } : { position: "relative", flexShrink: shrink });
        }

        if (run.changed) {
            run.changed = false;
            leaf.setMeasure(run.paragraph);
            leaf.requestPaint();
        }

        if (atoms.length > 0 || run.children.length > 0) {
            for (let i = 0; i < atoms.length; i++) {
                const atom = atoms[i];

                if (atom.dirty || atom.itemOf !== ATOM || atom.parent !== run.owner) {
                    this.layout(atom, run.owner, ATOM);
                }
            }

            this.order(run, atoms);

            if (atoms.length > 0) {
                this.atomic.add(run);
            } else {
                this.atomic.delete(run);
            }
        }
    }

    /* The canvas of a box isn't the one of its text anymore */
    disown(box) {
        const run = box.own;

        box.canvas.setMeasure(null);
        box.canvas[s_Run] = undefined;
        box.own = null;
        this.paints(box);

        run.self = false;
        run.canvas = run.leaf = null;
        run.shrink = -1;
        run.changed = true;
    }

    dropRun(run) {
        run.dead = true;
        this.atomic.delete(run);

        if (run.self) {
            this.disown(run.owner);
        } else if (run.canvas !== null) {
            if (run.children.length > 0) {
                this.order(run, []);
            }

            this.detach(run);
        }
    }

    /* A box becomes a part of the text of its parent : it has no canvas anymore, nor what was in it */
    toSpan(box) {
        for (const run of box.runs) {
            this.dropRun(run);
        }

        for (const child of box.children) {
            if (child.run !== true && child.holder === box) {
                this.detach(child);
            }
        }

        box.runs = [];
        box.children = [];
        this.structure.delete(box);

        if (box.canvas !== null) {
            this.detach(box);
            box.canvas = null;
            box.painter = NOBODY;
            box.parent = null;
            box.itemOf = -1;
            box.dirty = true;
        }
    }

    /*
        Puts the canvases of |list| in the one of |holder| (a box, or a run for its atoms), in this order,
        moving as few as possible, and takes out the ones that aren't in the list anymore
    */
    order(holder, list) {
        const old = holder.children;
        const canvas = holder.canvas;
        const stamp = ++this.stamp;
        let moved = null;
        let j = 0;

        for (let i = 0; i < list.length; i++) {
            const child = list[i];

            child.stamp = stamp;

            while (j < old.length && (old[j].holder !== holder || (moved !== null && moved.has(old[j])))) {
                j++;
            }

            if (j < old.length && old[j] === child) {
                j++;
                continue;
            }

            /*
                It may be further in the old list, to be skipped there : one that only changed its
                place, and one that was taken out of the document and put back (a node that is
                moved : its holder was forgotten, but the old list still has it)
            */
            if (moved === null) {
                moved = new Set();
            }

            moved.add(child);

            if (j < old.length) {
                canvas.insertBefore(child.canvas, old[j].canvas);
            } else {
                canvas.add(child.canvas);
            }

            child.holder = holder;
        }

        for (let i = 0; i < old.length; i++) {
            if (old[i].stamp !== stamp && old[i].holder === holder) {
                this.detach(old[i]);
            }
        }

        holder.children = list;

        if (holder.bar) {
            /* Over what it scrolls */
            holder.bar.bringToFront();
        }
    }

    /* Gives Yoga the style of a box, as a child of |parent| : one of its blocks or items, or an atom of its text */
    layout(box, parent, itemOf) {
        const style = box.style;
        const canvas = this.canvasOf(box);

        box.dirty = false;
        box.parent = parent;
        box.itemOf = itemOf;

        if (box.leaf && leaves.has(box.node[s_Local])) {
            /* Its size also depends on the element */
            canvas.setLayout(layoutOf(style, itemOf, box.node));
        } else {
            /* Boxes that have the same style share what Yoga is given : it's read once, on a canvas kept for that */
            let templates = style.layouts;

            if (templates === undefined) {
                templates = style.layouts = [];
            }

            let template = templates[itemOf];

            if (template === undefined) {
                template = templates[itemOf] = new Canvas();
                template.setLayout(layoutOf(style, itemOf, null));
            }

            canvas.setLayout(template);
        }

        if (itemOf === ATOM) {
            /* Where its text put it */
            canvas.setLayoutPosition(box.left, box.top);
        }

        if (box.leaf && box.node[s_Local] === "canvas") {
            this.fitSurface(box);
        }

        const scrolls = box.leaf ? null : scrollOf(style);

        if (scrolls !== box.scrolls) {
            box.scrolls = scrolls;
            canvas.scrollableX = scrolls !== null && scrolls.x;
            canvas.scrollableY = scrolls !== null && scrolls.y;

            if (scrolls !== null) {
                this.scrollers.add(box);
                this.watchScroll(box, canvas);
            } else {
                canvas.scrollTop = 0;
                canvas.scrollLeft = 0;
            }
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

    /* How high and wide what a box scrolls is, from where Yoga put what it has */
    contentOf(box) {
        const canvas = box.canvas;
        const insets = box.style === null ? null : insetsOf(box.style);
        let width = 0, height = 0;

        for (const item of box.children) {
            const child = item.canvas;

            if (child !== null && child !== undefined && item.holder === box) {
                width = Math.max(width, (child.layoutLeft || 0) + (child.layoutWidth || 0));
                height = Math.max(height, (child.layoutTop || 0) + (child.layoutHeight || 0));
            }
        }

        if (insets !== null) {
            width += insets.right;
            height += insets.bottom;
        }

        return [Math.max(Math.round(width), Math.round(canvas.layoutWidth || 0)),
                Math.max(Math.round(height), Math.round(canvas.layoutHeight || 0))];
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
            bar.ownSurface = false;
            bar[s_PartOf] = box;

            bar.addEventListener("paint", () => {
                const ctx = bar.getContext("2d");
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

    /* The box that scrolls whose bar is at a point, from the element that is there : null when none is */
    laneAt(target, native) {
        for (let box = target[s_Box]; box !== undefined && box !== null; box = box.up) {
            if (box.dead || box.canvas === null || box.scrolls === null || !box.scrolls.y) {
                continue;
            }

            const at = box.canvas.getDimensions();

            if (native.x >= at.aleft + at.width - LANE && native.x < at.aleft + at.width
                && native.y >= at.atop && native.y < at.atop + at.height && this.barOf(box) !== null) {
                return box;
            }
        }

        return null;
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
        this.moved = true;
        requestAnimationFrame(() => {});
    }
    /* }}} */

    /* {{{ What the engine of the styles and the document tell */
    stylesChanged() {
    }

    inserted(node, parent) {
        const box = this.boxOf(parent);

        if (box !== undefined) {
            this.restructure(box);
        }
    }

    removed(node, parent) {
        const box = node[s_Box];

        if (box !== undefined) {
            /* Kept with what it contains : a node that is moved comes back */
            if (box.canvas !== null) {
                this.detach(box);
            }

            box.stale = true;
        }

        const parentBox = this.boxOf(parent);

        if (parentBox !== undefined) {
            this.restructure(parentBox);
        }
    }

    text(node) {
        const parent = node[s_Parent];
        const box = parent === null ? undefined : this.boxOf(parent);

        if (box !== undefined) {
            this.restructure(box);
        }
    }

    attribute(element, attr, oldValue, value) {
        const box = element[s_Box];

        if (box !== undefined && box.leaf && box.canvas !== null) {
            if (box.parent !== null) {
                this.layout(box, box.parent, box.itemOf);
            }

            box.canvas.requestPaint();
        }
    }

    /* A <video> has another picture */
    frame(element) {
        const box = element[s_Box];

        if (box !== undefined && box.canvas !== null) {
            box.canvas.requestPaint();
        }
    }

    control(element) {
        const box = element[s_Box];

        if (box !== undefined && box.canvas !== null) {
            if (box.leaf && (element[s_Local] === "img" || element[s_Local] === "canvas" || element[s_Local] === "video")
                && box.parent !== null) {
                /* Its image is there, or its bitmap has another size : its size is the one of its box */
                this.layout(box, box.parent, box.itemOf);
            }

            box.canvas.requestPaint();
        }
    }
    /* }}} */

    /* {{{ Once per frame */
    flush() {
        const engine = this.engine;
        const width = globalThis.innerWidth, height = globalThis.innerHeight;

        /*
            True is returned when there was nothing to do: no style to apply, no box to make, no
            event fired. The frame then doesn't count this call as JS that may have changed
            something (see _onbeforelayout), and an application at rest runs no frame.
        */
        let idle = !this.scrollPass();

        this.passes = 0;

        if (width !== this.width || height !== this.height) {
            idle = false;

            const first = this.width == -1;

            this.width = width;
            this.height = height;
            this.moved = true;

            if (!first) {
                /* What depends on the size of the window : media queries, vw and vh */
                engine.resized();
                css.updateMediaQueryLists();
                events.fire(globalThis, new events.Event("resize"));
            }
        }

        if (!engine.everything && engine.pending.length == 0 && this.structure.size == 0) {
            this.updateCursor();
            return idle;
        }

        const pending = engine.take();
        const everything = engine.everything;

        this.moved = true;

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
            if (!box.dead && !box.stale && !box.span) {
                this.syncChildren(box, 0);

                if (box.dirty && box.parent !== null) {
                    this.layout(box, box.parent, box.itemOf);
                }
            }
        }

        this.structure.clear();
        this.updateBackground();
        this.updateCursor();
    }

    /*
        The cursor of the mouse is the "cursor" of the element it's over, once this element has the style
        of what is hovered. A canvas has the cursor of its parent unless it has one : only the canvas
        under the mouse is given a cursor, and the one before gets the default back.
    */
    updateCursor() {
        const canvas = this.over;
        const node = this.hover;

        if (canvas === null) {
            return;
        }

        let name = "default";

        /* A bar has the arrow, whatever is under it */
        if (this.barOver === null && this.barDrag === null && node !== null && node.isConnected) {
            const box = node[s_Box];

            if (box !== undefined && !box.dead && box.style !== null) {
                name = cursorOf(valueOf(box.style, "cursor"));
            }
        }

        if (canvas === this.pointed && name === this.pointer) {
            return;
        }

        if (this.pointed !== null && this.pointed !== canvas) {
            this.pointed.cursor = "default";
        }

        canvas.cursor = name;
        this.pointed = canvas;
        this.pointer = name;
    }

    /*
        After the layout : the atoms get the place their text kept for them. A place is as big as its atom
        was at the last layout, and the atom is put where the lines of the text have it : when one of them
        changed, true is returned and the layout is computed again.
    */
    /* True: the layout has to be computed again. Null: nothing moved, there was nothing to place */
    place() {
        if (!this.moved) {
            return null;
        }

        let again = false;

        this.clampScroll();

        this.passes++;

        for (const run of this.atomic) {
            const atoms = run.atoms;
            const leaf = run.leaf;

            if (run.dead || run.owner.dead || leaf === null) {
                this.atomic.delete(run);
                continue;
            }

            let resized = false;

            for (let i = 0; i < atoms.length; i++) {
                const atom = atoms[i];
                const canvas = atom.canvas;

                if (canvas === null) {
                    continue;
                }

                const margins = atomOf(atom.style);
                const width = (canvas.layoutWidth || 0) + margins.width;
                const height = (canvas.layoutHeight || 0) + margins.height;
                let baseline = margins.align === 0 ? this.baselineOf(atom) : -1;

                /* Without text, its bottom is on the line */
                baseline = baseline < 0 ? height : baseline + margins.top;

                if (width !== atom.width || height !== atom.height || baseline !== atom.baseline) {
                    atom.width = width;
                    atom.height = height;
                    atom.baseline = baseline;
                    resized = true;
                }
            }

            if (resized) {
                this.build(run);
                leaf.setMeasure(run.paragraph);
                leaf.requestPaint();
                again = true;
                continue;
            }

            const paragraph = run.paragraph;

            paragraph.layout(leaf.layoutWidth || 0);

            if (paragraph.revision !== run.revision) {
                const rects = paragraph.placeholders();

                run.revision = paragraph.revision;

                for (let i = 0; i < atoms.length && i * 4 + 1 < rects.length; i++) {
                    const atom = atoms[i];
                    const left = Math.round(rects[i * 4]), top = Math.round(rects[i * 4 + 1]);

                    if ((left !== atom.left || top !== atom.top) && atom.canvas !== null) {
                        atom.left = left;
                        atom.top = top;
                        atom.canvas.setLayoutPosition(left, top);
                        again = true;
                    }
                }
            }
        }

        if (!again) {
            this.moved = false;
            this.unsettled = 0;
        } else if (this.passes >= 4) {
            /* Atoms in atoms in atoms : the next frame goes on, unless it never ends */
            if (++this.unsettled > 8) {
                this.moved = false;
                this.unsettled = 0;
            } else {
                requestAnimationFrame(() => {});
            }
        }

        return again;
    }

    /* How far under its top the baseline of a box is : the one of its first line of text, -1 without any */
    baselineOf(box) {
        if (box.own !== null) {
            return insetsOf(box.style).top + box.own.paragraph.baseline;
        }

        if (box.leaf) {
            const local = box.node[s_Local];

            if ((local === "input" || local === "textarea" || local === "select") && box.canvas !== null) {
                const type = local === "input" ? (getAttr(box.node, "type") || "text").toLowerCase() : local;

                if (local === "textarea") {
                    /* Its bottom is on the line, as for what scrolls */
                    return -1;
                }

                if (focusing.isTextField(box.node)) {
                    const place = this.fieldPlace(box);

                    return place.top + place.paragraph.baseline;
                }

                if (type !== "checkbox" && type !== "radio") {
                    return Math.round((box.canvas.layoutHeight || 0) / 2 + textStyleOf(box.style).size * 0.36);
                }
            }

            return -1;
        }

        const children = box.children;

        for (let i = 0; i < children.length; i++) {
            const item = children[i];

            if (item.canvas === null || item.outOfFlow === true) {
                continue;
            }

            if (item.run === true) {
                return (item.canvas.layoutTop || 0) + item.paragraph.baseline;
            }

            const baseline = this.baselineOf(item);

            if (baseline >= 0) {
                return (item.canvas.layoutTop || 0) + baseline;
            }
        }

        return -1;
    }

    /* The background of the root element (or of the body) is the one of the window */
    updateBackground() {
        const root = this.doc.documentElement;
        const body = this.doc.body;
        let from = null;
        let color = null, layers = null;

        for (const element of [root, body]) {
            const box = element === null ? undefined : element[s_Box];

            if (box !== undefined && !box.dead && from === null) {
                const paint = paintOf(box.style);

                if (paint !== null && (paint.background !== null || paint.layers !== null)) {
                    color = paint.background;
                    layers = paint.layers;
                    from = box;
                }
            }
        }

        if (from !== this.propagated) {
            const before = this.propagated;

            this.propagated = from;

            /* One paints its background again, the other doesn't anymore */
            for (const box of [before, from]) {
                if (box !== null && !box.dead && box.canvas !== null) {
                    this.paints(box);
                }
            }
        }

        if (color !== this.background || layers !== this.backgroundLayers) {
            this.background = color;
            this.backgroundLayers = layers;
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

        if (this.backgroundLayers !== null) {
            painting.drawLayers(ctx, this.backgroundLayers, width, height, 0, null, noPadding,
                                () => this.root.canvas.requestPaint());
        }
    }

    /* The text of a run that has its own canvas */
    paintRun(run) {
        const canvas = run.leaf;

        if (run.dead || run.self || canvas === null) {
            return;
        }

        const ctx = canvas.getContext("2d");

        canvas.clear();
        run.paragraph.layout(canvas.layoutWidth || 0);
        ctx.drawParagraph(run.paragraph, 0, 0);
    }

    paint(box) {
        if (box.dead || box.canvas === null) {
            return;
        }

        const canvas = box.canvas;
        const ctx = canvas.getContext("2d");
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
        } else if (box.leaf) {
            this.paintControl(box, ctx, width, height);
        } else if (box.own !== null) {
            /* Its text, inside its paddings */
            const insets = insetsOf(box.style);
            const paragraph = box.own.paragraph;

            paragraph.layout(Math.max((canvas.layoutWidth || 0) - insets.left - insets.right, 0));
            ctx.drawParagraph(paragraph, insets.left, insets.top);
        }
    }

    /* An image that wasn't loaded is : the box that shows it is drawn again */
    repaint(box) {
        if (!box.dead && box.canvas !== null) {
            box.canvas.requestPaint();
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

        ctx.save();
        ctx.beginPath();
        ctx.rect(place.left, multiline ? insets.top : 0, place.width, multiline ? place.height : box.canvas.layoutHeight || 0);
        ctx.clip();

        if (focused && !field.placeholder && selection.start < selection.end) {
            const rects = paragraph.rects(selection.start, selection.end);

            ctx.fillStyle = "rgba(10, 132, 255, 0.35)";

            for (let i = 0; i < rects.length; i += 4) {
                ctx.fillRect(x + rects[i], y + rects[i + 1], rects[i + 2], rects[i + 3]);
            }
        }

        ctx.drawParagraph(paragraph, x, y);

        if (focused && this.caretOn && selection.start === selection.end && editing.isEditable(node)) {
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

    /* {{{ Mouse */
    /* The element under the mouse : the one of the canvas that got the event, or the span of its text that is there */
    targetOf(native) {
        const canvas = native.target;
        let node = null;

        if (canvas) {
            const run = canvas[s_Run];

            if (run !== undefined && !run.dead) {
                if (run.spans.length > 0 && canvas === run.leaf) {
                    if (typeof native.layerX === "number") {
                        node = this.spanAt(run, native.layerX, native.layerY);
                    } else {
                        /* An event that nidium didn't make */
                        const place = canvas.getDimensions();

                        node = this.spanAt(run, native.x - place.aleft, native.y - place.atop);
                    }
                }

                if (node === null) {
                    node = run.owner.node;
                }
            } else {
                /* The bar of a box is a part of it, as the surface of a <canvas> */
                const box = canvas[s_Box] || canvas[s_PartOf];

                if (box !== undefined && !box.dead) {
                    node = box.node;
                }
            }
        }

        if (node === null || node === this.doc) {
            node = this.doc.documentElement;
        }

        return node !== null && node.isConnected ? node : this.doc.documentElement;
    }

    /* The element of the span of |run| whose text is at a point of its canvas, null when none is */
    spanAt(run, x, y) {
        const paragraph = run.paragraph;
        const spans = run.spans;
        let width = run.leaf.layoutWidth || 0;

        if (run.self) {
            const insets = insetsOf(run.owner.style);

            x -= insets.left;
            y -= insets.top;
            width -= insets.left + insets.right;
        }

        if (!(x === x && y === y)) {
            return null;
        }

        paragraph.layout(Math.max(width, 0));

        /* The closest place between two characters : the point is in the one before or the one after */
        const offset = paragraph.offsetAt(x, y);
        let index = -1;

        for (let i = offset > 0 ? offset - 1 : 0; i <= offset && index < 0; i++) {
            const at = paragraph.cluster(i);

            if (at !== null && x >= at[2] && x < at[2] + at[4] && y >= at[3] && y < at[3] + at[5]) {
                index = at[0];
            }
        }

        for (let i = 0; index >= 0 && i < spans.length; i += 3) {
            if (index >= spans[i + 1] && index < spans[i + 2] && !spans[i].dead) {
                return spans[i].node;
            }
        }

        return null;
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

        }

        const event = new (init.pointerId === 1 ? PointerEvent : type == "wheel" ? WheelEvent : MouseEvent)(type, init);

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

    /* Where the inside of the borders of the box of an element is in the window : [left, top], null without a box */
    originOf(target) {
        const box = target[s_Box];

        if (box === undefined || box === null || box.dead || box.canvas === null) {
            return null;
        }

        const place = box.canvas.getDimensions();
        const borders = box.style === null ? null : bordersOf(box.style);

        return [place.aleft + (borders === null ? 0 : borders.left), place.atop + (borders === null ? 0 : borders.top)];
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

        focusing.focus(element, "mouse");

        const box = element[s_Box];

        if (focusing.activeOf(this.doc) === element && focusing.isTextField(element) && box !== undefined && !box.dead
            && box.canvas !== null) {
            this.selecting = {
                box, clicks: this.clicks,
                anchor: editing.press(element, this.offsetIn(box, native), this.clicks, Boolean(native.shiftKey))
            };
        }
    }

    mouse(type, native) {
        const target = this.targetOf(native);

        if (target === null) {
            return;
        }

        const button = Math.max((native.which | 0) - 1, 0);

        this.over = native.target || null;

        if (this.barMouse(type, native, target, button)) {
            return;
        }

        this.hoverTo(target, native);

        switch (type) {
            case "mousemove":
                this.fire(target, "pointermove", native);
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

                if (this.fire(target, "mousedown", native, { button, detail: this.clicks }) && button == 0) {
                    this.press(target, native);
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

                this.fire(target, cancelled ? "pointercancel" : "pointerup", native, { button, detail: this.clicks });
                this.fire(target, "mouseup", native, { button, detail: this.clicks });

                /* A finger that leaves isn't a mouse that stays where it is : there is no pointer anymore */
                const gone = cancelled || Boolean(native.touch);

                if (!cancelled && down !== null && down.isConnected) {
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

                if (gone) {
                    this.leave();
                }
                break;
            }
            case "dblclick":
                this.fire(target, "dblclick", native, { detail: 2 });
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
        scroll: { value: scrollTo, writable: true, enumerable: true, configurable: true },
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

/*
    NIDIUM_DISPLAY=native : the boxes are made by nidium from a tree of nodes (DisplayTree, see
    display-native.js), not here. A work in progress : blocks, flex containers
    and text, without what the rest of this file does (fields, images, scrolling, the mouse).
*/
const nativeDisplay = typeof process == "object" && process.env && process.env.NIDIUM_DISPLAY === "native"
                      && typeof DisplayTree == "function";

/* What display-native.js uses of this file : what is worked out of a computed style */
const internals = {
    layoutOf, paintOf, boxStyleOf, textStyleOf, nativeStyle, paragraphOf, decorationOf, shiftOf, isPlain, ownsText,
    scrollOf, atomOf, paintColor, bordersOf, intrinsicSize, cursorOf, inlineDisplays, leaves, noPadding, BLOCK, ATOM,
    FLEX, s_Box, LANE
};

/* Displays |doc| in the window */
function install(doc) {
    baseURL = doc.baseURI || doc.URL;

    if (nativeDisplay && !cascade.passive) {
        main = new NativeDisplay(doc, cascade.engineOf(doc));
        installHooks();

        return main;
    }

    /* NIDIUM_DISPLAY=stylo : nidium styles the elements and makes their boxes, see display-stylo.js */
    main = cascade.passive ? new (makeStyloDisplay(Display, internals))(doc, cascade.engineOf(doc))
                           : new Display(doc, cascade.engineOf(doc));
    defineScrolling();

    /* What the focus and the text fields ask */
    focusing.hooks.rendered = (element) => main.rendered !== undefined ? main.rendered(element)
                                           : element[s_Box] !== undefined && !element[s_Box].dead;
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

export { install, Display, s_Box, internals };
