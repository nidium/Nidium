/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The document displayed by the display tree of nidium (NIDIUM_DISPLAY=native) :
    each node of the DOM has a DisplayNode, each computed style a DisplayStyle, and nidium makes the
    boxes, the runs of text and their canvases (Graphics/DisplayTree.cpp : what display.js does in
    update(), collect(), order()..., in C++).

    What is left here : telling the tree what the document is told (a node that comes, goes, a text
    that changes), and once a frame computing the styles of what changed (cascade.js) to give each
    element the DisplayStyle of its style.

    A work in progress : blocks, flex containers and text. Not there : the form controls, images,
    <canvas> and <video> (an element that isn't made of its children is an empty box), the layers of
    a background, scrolling and its bars, the events of the mouse, the focus.
*/
import * as tree from "./tree.js";
import * as css from "./css.js";
import * as cascade from "./cascade.js";
import * as selectors from "./selectors.js";
import * as events from "./events.js";
import * as painting from "./paint.js";
import { internals } from "./display.js";

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS, s_Data } = tree.symbols;
const { valueOf, SUBTREE } = cascade;
const ELEMENT_NODE = 1, TEXT_NODE = 3;
const HTML_NS = "http://www.w3.org/1999/xhtml";

/* The DisplayNode of a node of the DOM, and the computed style its element was last given */
const s_Display = Symbol("display node");
const s_Style = Symbol("style");

/*
    The DisplayStyle of a computed style, made once : the same one for every element that has this style.
    |bare| : without its background, for the element that gave it to the window.
*/
function displayStyleOf(style, bare) {
    const key = bare ? "displayBare" : "display$";
    let native = style[key];

    if (native === undefined) {
        const { layoutOf, paintOf, boxStyleOf, textStyleOf, nativeStyle, paragraphOf, decorationOf, shiftOf, isPlain,
                ownsText, scrollOf, atomOf, paintColor, inlineDisplays, BLOCK, ATOM, FLEX } = internals;
        const display = style.display;
        const position = valueOf(style, "position");
        const inlineLevel = inlineDisplays.has(display);
        const flex = display === "flex" || display === "inline-flex";
        const paint = paintOf(style);
        const text = textStyleOf(style);
        const paragraph = paragraphOf(style).options;
        const decoration = decorationOf(style);
        const scrolls = scrollOf(style);
        const atom = inlineLevel ? atomOf(style) : null;

        native = style[key] = new DisplayStyle({
            display: flex ? display : (display === "inline" || display === "contents" ? display
                     : (inlineLevel ? "inline-block" : "block")),
            outOfFlow: position === "absolute" || position === "fixed",
            plain: isPlain(style),
            ownsText: ownsText(style),
            row: flex && !valueOf(style, "flex-direction").startsWith("column"),
            scrollX: scrolls !== null && scrolls.x,
            scrollY: scrolls !== null && scrolls.y,
            opacity: parseFloat(valueOf(style, "opacity")),
            block: layoutOf(style, BLOCK, null),
            flex: layoutOf(style, FLEX, null),
            atom: inlineLevel ? layoutOf(style, ATOM, null) : null,
            box: paint === null ? null : boxStyleOf(paint, bare),
            text: nativeStyle(text, null, null, 0),
            hidden: text.hidden,
            decoration: decoration === null ? 0 : decoration.lines,
            decorationColor: decoration === null ? null : decoration.color,
            decorationStyle: decoration === null ? null : decoration.kind,
            background: paintColor(valueOf(style, "background-color")),
            baselineShift: shiftOf(style, text),
            align: paragraph.align, rtl: paragraph.rtl, wrap: paragraph.wrap, maxLines: paragraph.maxLines,
            collapse: text.collapse, newlines: text.newlines, nowrap: text.nowrap, transform: text.transform,
            atomTop: atom === null ? 0 : atom.top,
            atomWidth: atom === null ? 0 : atom.width,
            atomHeight: atom === null ? 0 : atom.height,
            atomAlign: atom === null ? 0 : atom.align
        });
    }

    return native;
}

class NativeDisplay {
    constructor(doc, engine) {
        const canvas = new Canvas();

        this.doc = doc;
        this.engine = engine;
        this.canvas = canvas;
        this.width = -1;
        this.height = -1;
        /* The background of the window : the one of the root element, or of the body */
        this.background = null;
        this.backgroundLayers = null;
        this.propagated = null;
        /* The elements that came since the last frame : their style isn't known */
        this.fresh = [];

        canvas.ownSurface = false;
        /* A document that is higher than the window is scrolled */
        canvas.setLayout({ width: "100%", height: "100%", overflow: "scroll" });
        canvas.scrollableY = true;
        canvas.addEventListener("paint", () => this.paintViewport());

        this.tree = new DisplayTree(canvas);
        doc[s_Display] = this.tree.root;
        doc.addToRootCanvas(canvas);

        engine.listener = this;
        selectors.hooks.isHovered = () => false;
        selectors.hooks.isActive = () => false;

        /* What the document already has */
        for (let node = doc[s_First]; node !== null; node = node[s_Next]) {
            this.inserted(node, doc);
        }
    }

    /* The DisplayNode of a node, made with the ones of what it has. Null for what is never displayed (a comment). */
    nodeOf(node) {
        let native = node[s_Display];

        if (native === undefined) {
            const type = node[s_NodeType];

            if (type === TEXT_NODE) {
                native = new DisplayNode(node[s_Data], node);
            } else if (type === ELEMENT_NODE) {
                native = new DisplayNode(undefined, node);

                if (node[s_Local] === "br" && node[s_NS] === HTML_NS) {
                    native.lineBreak = true;
                }

                for (let child = node[s_First]; child !== null; child = child[s_Next]) {
                    const inner = this.nodeOf(child);

                    if (inner !== null) {
                        native.appendChild(inner);
                    }
                }
            } else {
                native = null;
            }

            node[s_Display] = native;
        }

        return native;
    }

    /* {{{ What the engine of the styles and the document tell */
    stylesChanged() {
    }

    inserted(node, parent) {
        const native = this.nodeOf(node);
        const holder = parent === this.doc ? this.tree.root : this.nodeOf(parent);

        if (native === null || holder === null || holder === undefined) {
            return;
        }

        let next = node[s_Next];

        /* The next node that has one */
        while (next !== null && (next[s_Display] === undefined || next[s_Display] === null)) {
            next = next[s_Next];
        }

        holder.insertBefore(native, next === null ? null : next[s_Display]);

        if (node[s_NodeType] === ELEMENT_NODE) {
            this.fresh.push(node);
        }
    }

    removed(node, parent) {
        const native = node[s_Display];

        if (native !== undefined && native !== null) {
            native.remove();
        }
    }

    text(node) {
        const native = node[s_Display];

        if (native !== undefined && native !== null) {
            native.text = node[s_Data];
        }
    }

    attribute(element, attr, oldValue, value) {
    }

    frame(element) {
    }

    control(element) {
    }
    /* }}} */

    /* {{{ Once per frame */
    /* True for an element whose children are displayed : it has a style, which isn't "display: none" */
    shows(parent) {
        if (parent === this.doc) {
            return true;
        }

        const style = parent[s_Style];

        return style !== undefined && style !== null && !internals.leaves.has(parent[s_Local]);
    }

    /*
        Computes the style of an element and gives it to its node, then does the same for its children
        when it's another style (what they inherit may be another). |level| : 2 computes everything
        under it again.
    */
    style(element, parentStyle, level) {
        const style = this.engine.compute(element, parentStyle);
        const old = element[s_Style];
        const shown = style.display !== "none";

        if (style !== old) {
            element[s_Style] = shown ? style : null;
            element[s_Display].setStyle(shown ? displayStyleOf(style, element === this.propagated) : null);
        }

        if (shown && (style !== old || level === 2) && !internals.leaves.has(element[s_Local])) {
            for (let child = element[s_First]; child !== null; child = child[s_Next]) {
                if (child[s_NodeType] === ELEMENT_NODE && child[s_Display] !== undefined) {
                    this.style(child, style, level);
                }
            }
        }
    }

    /* The style of an element whose parent is displayed, or nothing */
    restyle(element, level) {
        const parent = element[s_Parent];

        if (parent !== null && element[s_Display] !== undefined && this.shows(parent)) {
            this.style(element, parent === this.doc ? null : parent[s_Style], level);
        }
    }

    flush() {
        const engine = this.engine;
        const width = globalThis.innerWidth, height = globalThis.innerHeight;
        let idle = true;

        if (width !== this.width || height !== this.height) {
            const first = this.width == -1;

            idle = false;
            this.width = width;
            this.height = height;

            if (!first) {
                /* What depends on the size of the window : media queries, vw and vh */
                engine.resized();
                css.updateMediaQueryLists();
                events.fire(globalThis, new events.Event("resize"));
            }
        }

        if (!engine.everything && engine.pending.length == 0 && this.fresh.length == 0) {
            return idle;
        }

        const pending = engine.take();
        const everything = engine.everything;
        const fresh = this.fresh;

        engine.everything = false;
        this.fresh = [];

        if (everything) {
            for (let node = this.doc[s_First]; node !== null; node = node[s_Next]) {
                if (node[s_NodeType] === ELEMENT_NODE) {
                    this.restyle(node, 2);
                }
            }
        } else {
            for (let i = 0; i < pending.length; i += 2) {
                this.restyle(pending[i], pending[i + 1] >= SUBTREE ? 2 : 0);
            }

            for (let i = 0; i < fresh.length; i++) {
                this.restyle(fresh[i], 0);
            }
        }

        this.updateBackground();

        return false;
    }

    /* Nidium puts the atoms where their text has them : nothing to do here */
    place() {
        return null;
    }

    /* The background of the root element (or of the body) is the one of the window */
    updateBackground() {
        let from = null, color = null, layers = null;

        for (const element of [this.doc.documentElement, this.doc.body]) {
            const style = element === null ? undefined : element[s_Style];

            if (style !== undefined && style !== null && from === null) {
                const paint = internals.paintOf(style);

                if (paint !== null && (paint.background !== null || paint.layers !== null)) {
                    color = paint.background;
                    layers = paint.layers;
                    from = element;
                }
            }
        }

        if (from !== this.propagated) {
            const before = this.propagated;

            this.propagated = from;

            /* One paints its background again, the other doesn't anymore */
            for (const element of [before, from]) {
                const style = element === null ? undefined : element[s_Style];

                if (style !== undefined && style !== null) {
                    element[s_Display].setStyle(displayStyleOf(style, element === from));
                }
            }
        }

        if (color !== this.background || layers !== this.backgroundLayers) {
            this.background = color;
            this.backgroundLayers = layers;
            this.canvas.requestPaint();
        }
    }

    paintViewport() {
        const canvas = this.canvas;
        const ctx = canvas.getContext("2d");
        const { width, height } = canvas.getDimensions();

        canvas.clear();
        ctx.fillStyle = this.background === null ? "#ffffff" : this.background;
        ctx.fillRect(0, 0, width, height);

        if (this.backgroundLayers !== null) {
            painting.drawLayers(ctx, this.backgroundLayers, width, height, 0, null, internals.noPadding,
                                () => this.canvas.requestPaint());
        }
    }
    /* }}} */

    /* {{{ What display.js does and isn't done yet */
    leave() {
    }

    activate() {
    }

    reveal() {
    }
    /* }}} */
}

export { NativeDisplay, s_Display };
