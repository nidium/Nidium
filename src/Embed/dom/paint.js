/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What a box paints behind its content, besides its color : the layers of
    its background (gradients and images, each with its size, its position
    and how it repeats) and its shadows.

    The values are parsed once per computed style, into what is drawn : a
    layer is a "tile" (a gradient, an image) put in an area of the box, and
    repeated or not in the part of the box that shows it.
*/

import * as images from "./images.js";

/* {{{ Splitting values */
/*
    The parts of |text| separated by spaces, at the top level (not in
    parentheses nor strings). "/" and "," are parts of their own.
*/
function tokens(text) {
    const list = [];
    const length = text.length;
    let start = -1, depth = 0;

    for (let i = 0; i < length; i++) {
        const c = text.charCodeAt(i);

        if (c == 0x22 || c == 0x27) {
            if (start == -1) {
                start = i;
            }

            i++;

            while (i < length && text.charCodeAt(i) != c) {
                i += text.charCodeAt(i) == 0x5c ? 2 : 1;
            }
        } else if (c == 0x28) {
            if (start == -1) {
                start = i;
            }

            depth++;
        } else if (c == 0x29) {
            if (depth > 0) {
                depth--;
            }
        } else if (depth == 0 && (c == 0x20 || c == 0x09 || c == 0x0a || c == 0x0d || c == 0x0c)) {
            if (start != -1) {
                list.push(text.substring(start, i));
                start = -1;
            }
        } else if (depth == 0 && (c == 0x2c || c == 0x2f)) {
            if (start != -1) {
                list.push(text.substring(start, i));
                start = -1;
            }

            list.push(text[i]);
        } else if (start == -1) {
            start = i;
        }
    }

    if (start != -1) {
        list.push(text.substring(start));
    }

    return list;
}

/* |text| cut at the |separator| characters of the top level */
function split(text, separator) {
    const list = [];
    const length = text.length;
    const code = separator.charCodeAt(0);
    let start = 0, depth = 0;

    for (let i = 0; i < length; i++) {
        const c = text.charCodeAt(i);

        if (c == 0x22 || c == 0x27) {
            i++;

            while (i < length && text.charCodeAt(i) != c) {
                i += text.charCodeAt(i) == 0x5c ? 2 : 1;
            }
        } else if (c == 0x28 || c == 0x5b || c == 0x7b) {
            depth++;
        } else if (c == 0x29 || c == 0x5d || c == 0x7d) {
            if (depth > 0) {
                depth--;
            }
        } else if (c == code && depth == 0) {
            list.push(text.substring(start, i).trim());
            start = i + 1;
        }
    }

    list.push(text.substring(start).trim());

    return list;
}

/* "name(arguments)" : the arguments, or null when |text| isn't a call of |name| */
function call(text, name) {
    if (text.length > name.length + 1 && text.charCodeAt(name.length) == 0x28 && text.endsWith(")")
        && text.substring(0, name.length).toLowerCase() == name) {
        return text.substring(name.length + 1, text.length - 1);
    }

    return null;
}
/* }}} */

/* {{{ Colors */
const CURRENT = { current: true };

/*
    A color as a computed value has it for who paints (node.computed(name, pseudo, true) : "rgb(1, 2, 3)",
    "rgba(1, 2, 3, 0.5)", whatever it was written as) : { r, g, b, a } (0 to 255, alpha from 0 to 1),
    CURRENT for "currentcolor", null for anything else
*/
const reColor = /^rgba?\(\s*([\d.]+)[\s,]+([\d.]+)[\s,]+([\d.]+)\s*(?:[,/]\s*([\d.]+)(%?)\s*)?\)$/i;

function parseColor(text) {
    const match = reColor.exec(text);

    if (match !== null) {
        const alpha = match[4] === undefined ? 1 : Number(match[4]) / (match[5] === "%" ? 100 : 1);

        return { r: Number(match[1]), g: Number(match[2]), b: Number(match[3]), a: alpha };
    }

    switch (text.toLowerCase()) {
        case "currentcolor": return CURRENT;
        case "transparent": return { r: 0, g: 0, b: 0, a: 0 };
        default: return null;
    }
}
/* }}} */

const values = { tokens, split, call, parseColor, CURRENT };

/* {{{ Values */
/* "10px", "50%", "0" or "calc(100% - 10px)" (what "right 10px" is once computed) : {px, percent}, null for anything else */
function lengthOf(text) {
    const inside = call(text, "calc");

    if (inside !== null) {
        const sum = { px: 0, percent: 0 };
        let sign = 1;

        for (const token of tokens(inside)) {
            const length = token === "+" || token === "-" ? null : lengthOf(token);

            if (length !== null) {
                sum.px += sign * length.px;
                sum.percent += sign * length.percent;
            } else if (token === "+" || token === "-") {
                sign = token === "+" ? 1 : -1;
            } else {
                return null;
            }
        }

        return sum;
    }

    const match = /^([-+]?(?:\d+\.?\d*|\.\d+)(?:e[-+]?\d+)?)(px|%)?$/i.exec(text);

    if (match === null || (match[2] === undefined && Number(match[1]) !== 0)) {
        return null;
    }

    return match[2] === "%" ? { px: 0, percent: Number(match[1]) } : { px: Number(match[1]), percent: 0 };
}

function resolve(length, base) {
    return length.px + length.percent * base / 100;
}

/* An angle in radians, NaN when |text| isn't one */
function angleOf(text) {
    const match = /^([-+]?(?:\d+\.?\d*|\.\d+))(deg|grad|rad|turn)$/i.exec(text);

    if (match === null) {
        return text === "0" ? 0 : NaN;
    }

    const number = Number(match[1]);

    switch (match[2].toLowerCase()) {
        case "deg": return number * Math.PI / 180;
        case "grad": return number * Math.PI / 200;
        case "turn": return number * Math.PI * 2;
        default: return number;
    }
}

/* A color a 2D context takes, null when |text| isn't one */
function colorOf(text, current) {
    let parsed = values.parseColor(text);

    if (parsed === values.CURRENT) {
        parsed = values.parseColor(current);
    }

    if (parsed === null || parsed === values.CURRENT) {
        return null;
    }

    return `rgba(${Math.round(parsed.r)}, ${Math.round(parsed.g)}, ${Math.round(parsed.b)}, ${parsed.a})`;
}

const CENTER = { px: 0, percent: 50 };

/* One coordinate of a position : a keyword or a length */
function edge(token, start, end) {
    switch (token) {
        case start: return { px: 0, percent: 0 };
        case end: return { px: 0, percent: 100 };
        case "center": return CENTER;
        default: return lengthOf(token);
    }
}

/*
    A position ("center", "10px 20%", "right 10px bottom") : {x, y}, each one
    a length whose percentage is the one of the room that is left
*/
function positionOf(tokens) {
    let x = null, y = null;

    tokens = tokens.map((token) => token.toLowerCase());

    if (tokens.length <= 2) {
        let first = tokens[0] || "center", second = tokens[1] || "center";

        if (first === "top" || first === "bottom" || second === "left" || second === "right") {
            [first, second] = [second, first];
        }

        x = edge(first, "left", "right");
        y = edge(second, "top", "bottom");
    } else {
        /* Sides, each one followed or not by how far from it */
        for (let i = 0; i < tokens.length; i++) {
            const token = tokens[i];
            const offset = i + 1 < tokens.length ? lengthOf(tokens[i + 1]) : null;
            const horizontal = token === "left" || token === "right";
            const far = token === "right" || token === "bottom";
            let value = token === "center" ? CENTER : { px: 0, percent: far ? 100 : 0 };

            if (!horizontal && token !== "top" && token !== "bottom" && token !== "center") {
                return null;
            }

            if (offset !== null && token !== "center") {
                value = far ? { px: -offset.px, percent: 100 - offset.percent } : offset;
                i++;
            }

            if (horizontal || (token === "center" && x === null)) {
                x = value;
            } else {
                y = value;
            }
        }
    }

    return { x: x === null ? CENTER : x, y: y === null ? CENTER : y };
}
/* }}} */

/* {{{ Gradients */
/* The colors of a gradient : [{color, at}], |at| a length or null */
function stopsOf(parts, current) {
    const stops = [];

    for (const part of parts) {
        const tokens = values.tokens(part);
        const color = tokens.length > 0 ? colorOf(tokens[0], current) : null;

        if (color === null) {
            /* A hint (where the middle of two colors is), or something unknown : the colors go on */
            continue;
        }

        const first = tokens.length > 1 ? lengthOf(tokens[1]) : null;
        const second = tokens.length > 2 ? lengthOf(tokens[2]) : null;

        stops.push({ color, at: first });

        if (second !== null) {
            stops.push({ color, at: second });
        }
    }

    return stops.length === 0 ? null : stops;
}

/* Where each color is on a line of |length| pixels : [offset, color, ...], offsets from 0 to 1 */
function placeStops(stops, length) {
    const count = stops.length;
    const at = new Array(count);

    for (let i = 0; i < count; i++) {
        at[i] = stops[i].at === null ? NaN : (length > 0 ? resolve(stops[i].at, length) / length : 0);
    }

    if (Number.isNaN(at[0])) {
        at[0] = 0;
    }

    if (Number.isNaN(at[count - 1])) {
        at[count - 1] = 1;
    }

    /* The ones without a place are shared between the ones that have one, and none is before the one before */
    for (let i = 1; i < count; i++) {
        if (Number.isNaN(at[i])) {
            let next = i + 1;

            while (Number.isNaN(at[next])) {
                next++;
            }

            for (let j = i; j < next; j++) {
                at[j] = at[i - 1] + (at[next] - at[i - 1]) * (j - i + 1) / (next - i + 1);
            }
        }

        at[i] = Math.max(at[i], at[i - 1]);
    }

    const out = [];

    for (let i = 0; i < count; i++) {
        out.push(Math.min(Math.max(at[i], 0), 1), stops[i].color);
    }

    return out;
}

const corners = {
    "top right": [1, -1], "right top": [1, -1], "bottom right": [1, 1], "right bottom": [1, 1],
    "bottom left": [-1, 1], "left bottom": [-1, 1], "top left": [-1, -1], "left top": [-1, -1]
};

const sides = { top: 0, right: Math.PI / 2, bottom: Math.PI, left: Math.PI * 3 / 2 };

function linearOf(args, current) {
    const first = args[0].toLowerCase();
    let angle = Math.PI, corner = null, from = 1;

    if (first.startsWith("to ")) {
    const where = first.substring(3).trim().replace(/\s+/g, " ");

    if (corners[where] !== undefined) {
        corner = corners[where];
    } else if (sides[where] !== undefined) {
        angle = sides[where];
    } else {
        return null;
    }
    } else if (!Number.isNaN(angleOf(first))) {
    angle = angleOf(first);
    } else {
    from = 0;
    }

    const stops = stopsOf(args.slice(from), current);

    return stops === null ? null : { kind: "linear", angle, corner, stops, made: null, width: -1, height: -1 };
}

const extents = new Set(["closest-side", "closest-corner", "farthest-side", "farthest-corner"]);

function radialOf(args, current) {
    const tokens = values.tokens(args[0]).map((token) => token.toLowerCase());
    let circle = null, extent = "farthest-corner", size = [], at = { x: CENTER, y: CENTER }, from = 0;
    let shape = tokens.length > 0;

    for (let i = 0; shape && i < tokens.length; i++) {
    const token = tokens[i];

    if (token === "circle" || token === "ellipse") {
        circle = token === "circle";
    } else if (extents.has(token)) {
        extent = token;
    } else if (token === "at") {
        at = positionOf(tokens.slice(i + 1));
        break;
    } else if (lengthOf(token) !== null && colorOf(token, current) === null) {
        size.push(lengthOf(token));
    } else {
        /* The first color */
        shape = false;
    }
    }

    if (shape) {
    from = 1;
    } else {
    circle = null;
    extent = "farthest-corner";
    size = [];
    at = { x: CENTER, y: CENTER };
    }

    if (at === null) {
    return null;
    }

    const stops = stopsOf(args.slice(from), current);

    return stops === null ? null : {
    kind: "radial", circle: circle === null ? size.length === 1 : circle, extent, radius: size, at, stops,
    made: null, width: -1, height: -1, radii: null
};
}

/* The center and the radii of a radial gradient in a tile : [cx, cy, rx, ry] */
function radiiOf(layer, width, height) {
    const cx = resolve(layer.at.x, width), cy = resolve(layer.at.y, height);
    /* The radius it's given, or the two of an ellipse */
    const size = layer.radius;

    if (size.length > 0) {
        const rx = Math.max(resolve(size[0], width), 0);

        return [cx, cy, rx, size.length > 1 && !layer.circle ? Math.max(resolve(size[1], height), 0) : rx];
    }

    const left = Math.abs(cx), right = Math.abs(width - cx), top = Math.abs(cy), bottom = Math.abs(height - cy);
    const closest = layer.extent.startsWith("closest");
    const pick = closest ? Math.min : Math.max;
    /* To the side, then to the corner on this side */
    const dx = pick(left, right), dy = pick(top, bottom);

    if (layer.extent.endsWith("side")) {
        return layer.circle ? [cx, cy, pick(dx, dy), pick(dx, dy)] : [cx, cy, dx, dy];
    }

    if (layer.circle) {
        const radius = Math.hypot(dx, dy);

        return [cx, cy, radius, radius];
    }

    /* The ellipse that has the proportions of the one of the sides, through the corner */
    const ratio = dx > 0 ? dy / dx : 1;
    const rx = ratio > 0 ? Math.hypot(dx, dy / ratio) : dx;

    return [cx, cy, rx, rx * ratio];
}

/* The gradient of a layer for a tile of this size, made once per size */
function gradientOf(ctx, layer, width, height) {
    if (layer.made !== null && layer.width === width && layer.height === height) {
        return layer.made;
    }

    let gradient, stops;

    if (layer.kind === "linear") {
        let angle = layer.angle;

        if (layer.corner !== null) {
            /* Its middle goes through the two other corners */
            angle = Math.atan2(layer.corner[0] * height, -layer.corner[1] * width);
        }

        const sin = Math.sin(angle), cos = Math.cos(angle);
        const length = Math.abs(width * sin) + Math.abs(height * cos);
        const x = width / 2, y = height / 2;

        gradient = ctx.createLinearGradient(x - sin * length / 2, y + cos * length / 2,
                                            x + sin * length / 2, y - cos * length / 2);
        stops = placeStops(layer.stops, length);
    } else {
        /* A circle of radius 1 : the tile is scaled when it's drawn */
        layer.radii = radiiOf(layer, width, height);
        gradient = ctx.createRadialGradient(0, 0, 0, 0, 0, 1);
        stops = placeStops(layer.stops, layer.radii[2]);
    }

    for (let i = 0; i < stops.length; i += 2) {
        gradient.addColorStop(stops[i], stops[i + 1]);
    }

    layer.made = gradient;
    layer.width = width;
    layer.height = height;

    return gradient;
}
/* }}} */

/* {{{ Layers */
function imageOf(text, current, base) {
    const lower = text.toLowerCase();

    for (const name of ["linear-gradient", "repeating-linear-gradient", "radial-gradient", "repeating-radial-gradient"]) {
        const args = values.call(text, name);

        if (args !== null) {
            const parts = values.split(args, ",");

            return name.endsWith("linear-gradient") ? linearOf(parts, current) : radialOf(parts, current);
        }
    }

    if (lower.startsWith("url(") && text.endsWith(")")) {
        let path = text.substring(4, text.length - 1).trim();

        if (path.length >= 2 && (path[0] === '"' || path[0] === "'") && path[path.length - 1] === path[0]) {
            path = path.substring(1, path.length - 1);
        }

        const url = URL.parse(path, base);

        return path === "" || url === null ? null : { kind: "image", url: url.href };
    }

    return null;
}

function sizeOf(text) {
    const tokens = values.tokens(text.toLowerCase());

    if (tokens[0] === "cover" || tokens[0] === "contain") {
        return tokens[0];
    }

    /* null : auto */
    return [tokens.length > 0 ? lengthOf(tokens[0]) : null, tokens.length > 1 ? lengthOf(tokens[1]) : null];
}

function repeatOf(text) {
    const tokens = values.tokens(text.toLowerCase());

    switch (tokens[0]) {
        case "repeat-x": return [true, false];
        case "repeat-y": return [false, true];
        default: {
            const x = tokens[0] !== "no-repeat";

            return [x, tokens.length > 1 ? tokens[1] !== "no-repeat" : x];
        }
    }
}

/*
    The layers of the background of a style, the first one above the others :
    null when it has none. |valueOf| reads a computed value, |base| is what
    the URLs are relative to.
*/
function layersOf(style, valueOf, base) {
    const image = valueOf(style, "background-image");

    if (image === "none" || image === "") {
        return null;
    }

    const current = valueOf(style, "color");
    const list = (name) => values.split(valueOf(style, name), ",");
    const sizes = list("background-size"), positions = list("background-position"), repeats = list("background-repeat");
    const origins = list("background-origin"), clips = list("background-clip");
    const layers = [];

    values.split(image, ",").forEach((text, i) => {
        const layer = text === "none" ? null : imageOf(text, current, base);

        if (layer === null) {
            return;
        }

        layer.size = sizeOf(sizes[i % sizes.length]);
        layer.position = positionOf(values.tokens(positions[i % positions.length])) || { x: CENTER, y: CENTER };
        layer.repeat = repeatOf(repeats[i % repeats.length]);
        layer.origin = origins[i % origins.length].toLowerCase();
        layer.clip = clips[i % clips.length].toLowerCase();

        layers.push(layer);
    });

    return layers.length === 0 ? null : layers;
}

/* The part of a box of this size that a keyword names : [x, y, width, height, how far in the border box] */
function partOf(keyword, width, height, borders, padding) {
    let top = 0, right = 0, bottom = 0, left = 0;

    if (keyword !== "border-box" && borders !== null) {
        top = borders.top;
        right = borders.right;
        bottom = borders.bottom;
        left = borders.left;
    }

    if (keyword === "content-box") {
        top += padding.top;
        right += padding.right;
        bottom += padding.bottom;
        left += padding.left;
    }

    return [left, top, Math.max(width - left - right, 0), Math.max(height - top - bottom, 0), Math.max(top, left)];
}

/* How big a layer draws its image in an area : [width, height] */
function tileOf(layer, picture, areaWidth, areaHeight) {
    const size = layer.size;
    /* A gradient is as big as where it's put */
    const natural = picture === null ? [areaWidth, areaHeight] : [picture.width, picture.height];

    if (size === "cover" || size === "contain") {
        if (picture === null || natural[0] <= 0 || natural[1] <= 0) {
            return [areaWidth, areaHeight];
        }

        const scale = (size === "cover" ? Math.max : Math.min)(areaWidth / natural[0], areaHeight / natural[1]);

        return [natural[0] * scale, natural[1] * scale];
    }

    let width = size[0] === null ? NaN : resolve(size[0], areaWidth);
    let height = size[1] === null ? NaN : resolve(size[1], areaHeight);

    /* The one that isn't given follows the other */
    if (Number.isNaN(width) && Number.isNaN(height)) {
        return natural;
    }

    if (Number.isNaN(width)) {
        width = picture === null || natural[1] <= 0 ? areaWidth : height * natural[0] / natural[1];
    } else if (Number.isNaN(height)) {
        height = picture === null || natural[0] <= 0 ? areaHeight : width * natural[1] / natural[0];
    }

    return [width, height];
}

/*
    Draws the layers of a background in a box that is at 0, 0, the last one
    first. |borders| and |padding| are its widths ({top, right, bottom,
    left}, null without borders), |radius| the one of its corners.
    |changed| is called when an image that wasn't loaded is : it has to be
    drawn again.
*/
function drawLayers(ctx, layers, width, height, radius, borders, padding, changed) {
    for (let index = layers.length - 1; index >= 0; index--) {
        const layer = layers[index];
        let picture = null;

        if (layer.kind === "image") {
            /* Asked once for a style : one that failed would be loaded again, and the box drawn again, at each frame */
            if (layer.picture === undefined) {
                layer.picture = images.get(layer.url, changed);
            } else if (layer.picture.state === images.LOADING) {
                layer.picture.waiting.push(changed);
            }

            picture = layer.picture;

            if (picture.state !== images.READY) {
                continue;
            }
        }

        const area = partOf(layer.origin, width, height, borders, padding);
        const clip = partOf(layer.clip, width, height, borders, padding);
        const [tileWidth, tileHeight] = tileOf(layer, picture, area[2], area[3]);

        if (!(tileWidth > 0 && tileHeight > 0) || clip[2] <= 0 || clip[3] <= 0) {
            continue;
        }

        let x = area[0] + resolve(layer.position.x, area[2] - tileWidth);
        let y = area[1] + resolve(layer.position.y, area[3] - tileHeight);
        let columns = 1, rows = 1;

        if (layer.repeat[0]) {
            x -= Math.ceil((x - clip[0]) / tileWidth) * tileWidth;
            columns = Math.ceil((clip[0] + clip[2] - x) / tileWidth);
        }

        if (layer.repeat[1]) {
            y -= Math.ceil((y - clip[1]) / tileHeight) * tileHeight;
            rows = Math.ceil((clip[1] + clip[3] - y) / tileHeight);
        }

        if (columns * rows > 10000) {
            continue;
        }

        const gradient = picture === null ? gradientOf(ctx, layer, tileWidth, tileHeight) : null;

        ctx.save();
        ctx.beginPath();
        ctx.roundRect(clip[0], clip[1], clip[2], clip[3], Math.max(radius - clip[4], 0));
        ctx.clip();

        for (let row = 0; row < rows; row++) {
            for (let column = 0; column < columns; column++) {
                const left = x + column * tileWidth, top = y + row * tileHeight;

                if (picture !== null) {
                    ctx.drawImage(picture.image, left, top, tileWidth, tileHeight);
                    continue;
                }

                ctx.save();
                ctx.fillStyle = gradient;

                if (layer.kind === "linear") {
                    ctx.translate(left, top);
                    ctx.fillRect(0, 0, tileWidth, tileHeight);
                } else {
                    const [cx, cy, rx, ry] = layer.radii;

                    if (rx > 0 && ry > 0) {
                        ctx.translate(left + cx, top + cy);
                        ctx.scale(rx, ry);
                        ctx.fillRect(-cx / rx, -cy / ry, tileWidth / rx, tileHeight / ry);
                    } else {
                        /* Nothing of the gradient is left but its last color */
                        ctx.fillStyle = layer.stops[layer.stops.length - 1].color;
                        ctx.fillRect(left, top, tileWidth, tileHeight);
                    }
                }

                ctx.restore();
            }
        }

        ctx.restore();
    }
}
/* }}} */

/* {{{ Shadows */
/* The shadows of a box-shadow value : [{x, y, blur, spread, color, inset}], the first one above, null without any */
function shadowsOf(value, current) {
    if (value === "none" || value === "") {
        return null;
    }

    const shadows = [];

    for (const item of values.split(value, ",")) {
        const numbers = [];
        let color = null, inset = false;

        for (const token of values.tokens(item)) {
            if (token.toLowerCase() === "inset") {
                inset = true;
            } else if (/^[-+.\d]/.test(token)) {
                numbers.push(parseFloat(token) || 0);
            } else {
                color = colorOf(token, current);
            }
        }

        if (numbers.length < 2) {
            continue;
        }

        if (color === null) {
            color = colorOf(current, current);
        }

        if (color !== null) {
            shadows.push({ x: numbers[0], y: numbers[1], blur: Math.max(numbers[2] || 0, 0), spread: numbers[3] || 0, color, inset });
        }
    }

    return shadows.length === 0 ? null : shadows;
}

/* How far around a box its shadows go */
function shadowReach(shadows) {
    let reach = 0;

    for (const shadow of shadows) {
        if (!shadow.inset) {
            reach = Math.max(reach, shadow.blur + shadow.spread + Math.max(Math.abs(shadow.x), Math.abs(shadow.y)));
        }
    }

    return Math.max(Math.ceil(reach), 0);
}

/* Draws the shadows that are around a box (the ones that are inside it with |inset|) : the last one first */
function drawShadows(ctx, shadows, inset, x, y, width, height, radius) {
    for (let i = shadows.length - 1; i >= 0; i--) {
        const shadow = shadows[i];

        if (shadow.inset === inset) {
            ctx.boxShadow(x, y, width, height, radius, shadow.x, shadow.y, shadow.blur, shadow.spread, shadow.color, inset);
        }
    }
}
/* }}} */

/* {{{ Images in a box */
/*
    Where object-fit and object-position put an image of this size in a box :
    [sx, sy, sw, sh, dx, dy, dw, dh], the part of the image that is drawn and
    where, in the box (which starts at 0, 0)
*/
function fit(mode, position, imageWidth, imageHeight, width, height) {
    let drawnWidth = width, drawnHeight = height;

    if (mode !== "fill" && imageWidth > 0 && imageHeight > 0) {
        let scale = 1;

        if (mode === "contain" || mode === "scale-down") {
            scale = Math.min(width / imageWidth, height / imageHeight);

            if (mode === "scale-down") {
                scale = Math.min(scale, 1);
            }
        } else if (mode === "cover") {
            scale = Math.max(width / imageWidth, height / imageHeight);
        }

        drawnWidth = imageWidth * scale;
        drawnHeight = imageHeight * scale;
    }

    const at = positionOf(values.tokens(position)) || { x: CENTER, y: CENTER };
    const x = resolve(at.x, width - drawnWidth), y = resolve(at.y, height - drawnHeight);
    /* What is out of the box isn't drawn */
    const left = Math.max(x, 0), top = Math.max(y, 0);
    const right = Math.min(x + drawnWidth, width), bottom = Math.min(y + drawnHeight, height);

    if (right <= left || bottom <= top || drawnWidth <= 0 || drawnHeight <= 0) {
        return null;
    }

    const scaleX = imageWidth / drawnWidth, scaleY = imageHeight / drawnHeight;

    return [(left - x) * scaleX, (top - y) * scaleY, (right - left) * scaleX, (bottom - top) * scaleY,
            left, top, right - left, bottom - top];
}
/* }}} */

export { layersOf, drawLayers, shadowsOf, shadowReach, drawShadows, fit, values };
