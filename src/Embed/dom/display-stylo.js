/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The document displayed and styled by nidium (NIDIUM_DISPLAY=stylo) : each node
    of the DOM has one native node (a DisplayNode of a DisplayTree that has the stylesheets), which is
    told what the document is told : a node that comes or goes, a text, an attribute, a state. Nidium
    computes the styles (Stylo), makes the boxes and the text, and paints them.

    What nidium doesn't do of a box is done here, with what display.js has for it (this display is a
    Display : its mouse, its fields, its images, its bars, its painting) : an element that isn't made
    of its children (a field, an image, a <canvas>, a control), a box whose background has layers, a
    box that scrolls. Such an element has a box of display.js whose canvas is given to its node as its
    box (DisplayNode.setCanvas()), and painted by a script as display.js paints. Its style is the one
    Stylo computed, read through an object the functions of display.js take for one of cascade.js.

    Not there : app-region, the selection of a text of the page, and whatever display.js doesn't do.
*/
import * as tree from "./tree.js";
import * as css from "./css.js";
import * as cascade from "./cascade.js";
import * as selectors from "./selectors.js";
import * as events from "./events.js";
import * as focus from "./focus.js";

const { s_NodeType, s_Parent, s_First, s_Next, s_Local, s_NS, s_Data, s_Attrs } = tree.symbols;
const ELEMENT_NODE = 1, TEXT_NODE = 3;
const HTML_NS = "http://www.w3.org/1999/xhtml";

/* The native node of a node of the DOM, and the style of an element as display.js reads one */
const s_Display = Symbol("display node");
const s_Style = Symbol("style");

/* The states of HTML that come from attributes : nobody can be asked, they are set when they can change */
const states = ["link", "disabled", "enabled", "checked", "required", "optional", "read-write", "placeholder-shown",
                "indeterminate", "default", "valid"];
const stateful = new Set(["a", "area", "button", "input", "select", "textarea", "option", "optgroup", "fieldset"]);
/* The ones that disable what they have */
const containers = new Set(["fieldset", "optgroup"]);

/* {{{ The style of an element, for the functions of display.js */
/* A value display.js reads and Stylo has another way : "" for one it doesn't have */
function read(native, name, pseudo = null) {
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

/*
    What cascade.valueOf() takes for a computed style : its values are asked to the node when they are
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
        inh: { values: {}, fontSize: parseFloat(native.computed("font-size")) || 16, color: native.computed("color") || "rgb(0, 0, 0)" },
        display: native.computed("display") || "inline"
    };
}
/* }}} */

function makeStyloDisplay(Display, internals) {
    const { paintOf, scrollOf, intrinsicSize, cursorOf, leaves, s_Box, LANE } = internals;

    class StyloDisplay extends Display {
        constructor(doc, engine) {
            /* The canvas of the window, the mouse, what the selectors ask */
            super(doc, engine);

            this.structure.clear();
            /* Something changed : the background of the window may be another one */
            this.dirty = true;
            this.sheets = false;
            /* The element whose background is the one of the window */
            this.backdrop = null;
            /* The states that may have changed (element, name...) : asked once who changes them is done */
            this.stale = [];
            /* The elements whose "style" changed : a script that moves one sets several properties, each one
               writes the attribute again. It's told once, before nidium styles. */
            this.restyled = new Set();

            this.tree = new DisplayTree(this.root.canvas);
            /* The fonts of what says nothing are the ones the DOM has by default */
            this.tree.addSheet(cascade.defaultSheetText + "\n:root { font-family: system-ui; }", true);
            doc[s_Display] = this.tree.root;

            /* What the document already has */
            for (let node = doc[s_First]; node !== null; node = node[s_Next]) {
                this.inserted(node, doc);
            }

            /* getComputedStyle() : what Stylo computed, once it has styled what changed since the last frame */
            cascade.setComputed((element, name, pseudo) => {
                const native = element[s_Display];

                if (native === undefined) {
                    return "";
                }

                if (this.dirty) {
                    this.sync();
                    this.tree.flush();
                }

                return read(native, name, pseudo);
            });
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
                const leaf = !html || leaves.has(local);

                native = node[s_Display] = this.tree.createElement(local, node);

                if (!html) {
                    native.namespace = node[s_NS] === null ? "" : node[s_NS];
                }

                if (html && local === "br") {
                    native.lineBreak = true;
                } else if (leaf) {
                    native.leaf = true;
                    /* What it shows is drawn here */
                    this.scriptBox(node);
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
            for (let node = root; node !== null; node = tree.internals.following(node, root)) {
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

            canvas.ownSurface = false;
            box = this.createBox(element, canvas);
            box.leaf = element[s_NS] !== HTML_NS || leaves.has(element[s_Local]);
            box.style = this.styleOf(element);
            box.bar = null;
            box.surface = null;
            box.dirty = false;
            box.up = this.root;

            /* The closest box that is drawn here : where a bar is looked for */
            for (let parent = element[s_Parent]; parent !== null && parent !== this.doc; parent = parent[s_Parent]) {
                if (parent[s_Box] !== undefined && !parent[s_Box].dead) {
                    box.up = parent[s_Box];
                    break;
                }
            }

            /* Always painted by its listener : Display.paint() */
            box.painter = 1;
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
                } else if (!box.leaf && !native.needsScript) {
                    this.release(box);
                    continue;
                }

                this.refresh(box);
            }

            return changed.length > 0;
        }
        /* }}} */

        /* {{{ What the document tells */
        stylesChanged() {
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

            if (moved && node[s_NodeType] === ELEMENT_NODE) {
                this.statesIn(node);
            }
        }

        /* What has the focus came in |parent|, or left it, with |node| : what it's in may not be ":focus-within" anymore */
        focusMoved(node, parent) {
            const active = this.doc[focus.symbols.s_Active];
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
                this.focusMoved(node, parent);
            }
        }

        text(node) {
            const native = node[s_Display];

            if (native !== undefined) {
                native.text = node[s_Data];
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

            /* What a field, an image or a <canvas> shows can depend on any of its attributes */
            if (box !== undefined && !box.dead && box.leaf) {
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

            /* Its image is there, its bitmap has another size, its value is another one */
            if (box !== undefined && !box.dead) {
                this.refresh(box);
            }
        }
        /* }}} */

        /* {{{ Once per frame */
        /* Before the layout, and before nidium styles what changed */
        flush() {
            const engine = this.engine;
            const width = globalThis.innerWidth, height = globalThis.innerHeight;
            let idle = !this.scrollPass();

            this.passes = 0;

            if (width !== this.width || height !== this.height) {
                const first = this.width == -1;

                idle = false;
                this.width = width;
                this.height = height;
                this.dirty = true;

                if (!first) {
                    engine.resized();
                    css.updateMediaQueryLists();
                    events.fire(globalThis, new events.Event("resize"));
                }
            }

            if (this.sync()) {
                idle = false;
            }

            return idle;
        }

        /* What nidium has to know before it styles : the states that changed, the sheets of the document. True when it had something. */
        sync() {
            const engine = this.engine;
            let told = false;

            if (this.restyled.size > 0) {
                for (const element of this.restyled) {
                    element[s_Display].styleText = tree.internals.getAttr(element, "style") || "";
                }

                this.restyled.clear();
                told = true;
            }

            if (this.stale.length > 0) {
                this.settle();
                told = true;
            }

            if (engine.everything || !this.sheets) {
                /* The sheets of the document are others */
                engine.everything = false;
                this.sheets = true;
                this.dirty = true;
                this.tree.clearSheets();

                for (const text of engine.sheetTexts()) {
                    this.tree.addSheet(text, false);
                }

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

        /* The boxes aren't made here */
        update() {
            return null;
        }

        syncChildren() {
        }

        layout() {
        }

        restructure() {
        }
        /* }}} */
    }

    const profile = globalThis.__nidium__?.profile;

    if (profile?.enabled) {
        const timed = (names, label) => {
            for (const name of names) {
                const method = StyloDisplay.prototype[name];

                StyloDisplay.prototype[name] = function() {
                    profile.begin(label);

                    try {
                        return method.apply(this, arguments);
                    } finally {
                        profile.end();
                    }
                };
            }
        };

        timed(["inserted", "removed", "text", "attribute", "state", "control"], "dom: display, told of a change");
        timed(["flush", "place"], "dom: flush, the rest");
    }

    return StyloDisplay;
}

export { makeStyloDisplay, s_Display };
