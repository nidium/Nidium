/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Where an element is : getBoundingClientRect(), and what the libraries that place a menu or a tooltip read with
    it (offsetWidth, offsetParent, clientLeft..., window.scrollX).

    The numbers are nidium's (DisplayNode.getBounds() and getOffset()), with what a script changed since the last frame :
    it's styled and laid out first, only if something changed.
*/

import * as html from "./html.js";
import * as tree from "./tree.js";

/* {{{ DOMRect */
class DOMRect {
    #x;
    #y;
    #width;
    #height;

    constructor(x = 0, y = 0, width = 0, height = 0) {
        this.#x = Number(x);
        this.#y = Number(y);
        this.#width = Number(width);
        this.#height = Number(height);
    }

    get x() {
        return this.#x;
    }

    set x(value) {
        this.#x = Number(value);
    }

    get y() {
        return this.#y;
    }

    set y(value) {
        this.#y = Number(value);
    }

    get width() {
        return this.#width;
    }

    set width(value) {
        this.#width = Number(value);
    }

    get height() {
        return this.#height;
    }

    set height(value) {
        this.#height = Number(value);
    }

    get left() {
        return Math.min(this.x, this.x + this.width);
    }

    get top() {
        return Math.min(this.y, this.y + this.height);
    }

    get right() {
        return Math.max(this.x, this.x + this.width);
    }

    get bottom() {
        return Math.max(this.y, this.y + this.height);
    }

    toJSON() {
        const { x, y, width, height, top, right, bottom, left } = this;

        return { x, y, width, height, top, right, bottom, left };
    }

    static fromRect(other = {}) {
        return new DOMRect(other.x, other.y, other.width, other.height);
    }
}

Object.defineProperty(DOMRect.prototype, Symbol.toStringTag, { value: "DOMRect", configurable: true });
/* }}} */

/* |display| : { node(element) : its native node or undefined, settle() : what the document changed is told, root } */
function install(doc, display) {
    const getter = (get) => ({ get, enumerable: true, configurable: true });

    const border = (element, side) => {
        const native = display.node(element);

        if (native === undefined) {
            return 0;
        }

        display.settle();

        return Math.round(parseFloat(native.computed(`border-${side}-width`))) || 0;
    };

    const positioned = (element) => {
        const native = display.node(element);

        return native !== undefined && (native.computed("position") !== "static" || native.computed("transform") !== "none");
    };

    /* The closest element around that is positioned, or the body : what "top" and "left" are about */
    const parentOf = (element) => {
        const native = display.node(element);

        if (native === undefined || !element.isConnected || element === doc.body || element === doc.documentElement) {
            return null;
        }

        display.settle();

        if (native.computed("position") === "fixed" || native.getBounds(true) === null) {
            return null;
        }

        for (let parent = element.parentElement; parent !== null; parent = parent.parentElement) {
            if (parent === doc.body || positioned(parent)) {
                return parent;
            }
        }

        return null;
    };

    /* As it was laid out : without the transforms, nor what is scrolled */
    const offset = (element, from) => {
        const native = display.node(element);

        if (native === undefined || !element.isConnected) {
            return null;
        }

        display.tell();

        return native.getOffset(from);
    };

    const size = (name) => getter(function() {
        const rect = offset(this, null);

        return rect === null ? 0 : Math.round(rect[name]);
    });

    const place = (name) => getter(function() {
        if (this === doc.body) {
            return 0;
        }

        const parent = parentOf(this);
        /* (from the window for a body that isn't positioned) */
        const rect = offset(this, parent === null || (parent === doc.body && !positioned(parent)) ? null : display.node(parent));

        return rect === null ? 0 : Math.round(rect[name]);
    });

    Object.defineProperties(tree.Element.prototype, {
        getBoundingClientRect: {
            value: function getBoundingClientRect() {
                const native = display.node(this);

                if (native === undefined || !this.isConnected) {
                    return new DOMRect();
                }

                display.tell();

                const rect = native.getBounds(true);

                return rect === null ? new DOMRect() : new DOMRect(rect.left, rect.top, rect.width, rect.height);
            },
            writable: true, enumerable: true, configurable: true
        },
        /* Not on the web : the element and all it has as an encoded image, at any scale (DisplayNode.toImage()) */
        toImage: {
            value: function toImage(options) {
                const native = display.node(this);

                if (native === undefined || !this.isConnected) {
                    return null;
                }

                display.settle();

                return native.toImage(options);
            },
            writable: true, enumerable: true, configurable: true
        },
        clientLeft: getter(function() { return border(this, "left"); }),
        clientTop: getter(function() { return border(this, "top"); })
    });

    Object.defineProperties(html.interfaces.HTMLElement.prototype, {
        offsetWidth: size("width"),
        offsetHeight: size("height"),
        offsetLeft: place("left"),
        offsetTop: place("top"),
        offsetParent: getter(function() { return parentOf(this); })
    });

    /* How far the window is scrolled */
    const scrolled = (name) => ({ get: () => display.root[name], enumerable: true, configurable: true });

    Object.defineProperties(globalThis, {
        scrollX: scrolled("scrollLeft"),
        scrollY: scrolled("scrollTop"),
        pageXOffset: scrolled("scrollLeft"),
        pageYOffset: scrolled("scrollTop")
    });
}

export { DOMRect, install };
