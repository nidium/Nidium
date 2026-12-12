/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The values of CSS : what the properties are (initial value, inherited
    or not, kind of value), the shorthands and what they stand for, colors,
    lengths and calc(). Nothing here knows about the DOM.
*/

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
const namedColors = {};

`aliceblue f0f8ff antiquewhite faebd7 aqua 00ffff aquamarine 7fffd4 azure f0ffff beige f5f5dc bisque ffe4c4
black 000000 blanchedalmond ffebcd blue 0000ff blueviolet 8a2be2 brown a52a2a burlywood deb887 cadetblue 5f9ea0
chartreuse 7fff00 chocolate d2691e coral ff7f50 cornflowerblue 6495ed cornsilk fff8dc crimson dc143c cyan 00ffff
darkblue 00008b darkcyan 008b8b darkgoldenrod b8860b darkgray a9a9a9 darkgreen 006400 darkgrey a9a9a9
darkkhaki bdb76b darkmagenta 8b008b darkolivegreen 556b2f darkorange ff8c00 darkorchid 9932cc darkred 8b0000
darksalmon e9967a darkseagreen 8fbc8f darkslateblue 483d8b darkslategray 2f4f4f darkslategrey 2f4f4f
darkturquoise 00ced1 darkviolet 9400d3 deeppink ff1493 deepskyblue 00bfff dimgray 696969 dimgrey 696969
dodgerblue 1e90ff firebrick b22222 floralwhite fffaf0 forestgreen 228b22 fuchsia ff00ff gainsboro dcdcdc
ghostwhite f8f8ff gold ffd700 goldenrod daa520 gray 808080 green 008000 greenyellow adff2f grey 808080
honeydew f0fff0 hotpink ff69b4 indianred cd5c5c indigo 4b0082 ivory fffff0 khaki f0e68c lavender e6e6fa
lavenderblush fff0f5 lawngreen 7cfc00 lemonchiffon fffacd lightblue add8e6 lightcoral f08080 lightcyan e0ffff
lightgoldenrodyellow fafad2 lightgray d3d3d3 lightgreen 90ee90 lightgrey d3d3d3 lightpink ffb6c1
lightsalmon ffa07a lightseagreen 20b2aa lightskyblue 87cefa lightslategray 778899 lightslategrey 778899
lightsteelblue b0c4de lightyellow ffffe0 lime 00ff00 limegreen 32cd32 linen faf0e6 magenta ff00ff maroon 800000
mediumaquamarine 66cdaa mediumblue 0000cd mediumorchid ba55d3 mediumpurple 9370db mediumseagreen 3cb371
mediumslateblue 7b68ee mediumspringgreen 00fa9a mediumturquoise 48d1cc mediumvioletred c71585
midnightblue 191970 mintcream f5fffa mistyrose ffe4e1 moccasin ffe4b5 navajowhite ffdead navy 000080
oldlace fdf5e6 olive 808000 olivedrab 6b8e23 orange ffa500 orangered ff4500 orchid da70d6 palegoldenrod eee8aa
palegreen 98fb98 paleturquoise afeeee palevioletred db7093 papayawhip ffefd5 peachpuff ffdab9 peru cd853f
pink ffc0cb plum dda0dd powderblue b0e0e6 purple 800080 rebeccapurple 663399 red ff0000 rosybrown bc8f8f
royalblue 4169e1 saddlebrown 8b4513 salmon fa8072 sandybrown f4a460 seagreen 2e8b57 seashell fff5ee
sienna a0522d silver c0c0c0 skyblue 87ceeb slateblue 6a5acd slategray 708090 slategrey 708090 snow fffafa
springgreen 00ff7f steelblue 4682b4 tan d2b48c teal 008080 thistle d8bfd8 tomato ff6347 turquoise 40e0d0
violet ee82ee wheat f5deb3 white ffffff whitesmoke f5f5f5 yellow ffff00 yellowgreen 9acd32
canvas ffffff canvastext 000000 linktext 0000ee visitedtext 551a8b activetext ff0000 buttonface f0f0f0
buttontext 000000 buttonborder 767676 field ffffff fieldtext 000000 highlight b5d5ff highlighttext 000000
selecteditem b5d5ff selecteditemtext 000000 mark ffff00 marktext 000000 graytext 6d6d6d
accentcolor 0075ff accentcolortext ffffff`.split(/\s+/).forEach((word, index, words) => {
    if (index % 2 == 0) {
        namedColors[word] = parseInt(words[index + 1], 16);
    }
});

const CURRENT = { current: true };

function toLinear(value) {
    const sign = value < 0 ? -1 : 1;
    const abs = Math.abs(value);

    return abs <= 0.04045 ? value / 12.92 : sign * Math.pow((abs + 0.055) / 1.055, 2.4);
}

function fromLinear(value) {
    const sign = value < 0 ? -1 : 1;
    const abs = Math.abs(value);

    return abs <= 0.0031308 ? value * 12.92 : sign * (1.055 * Math.pow(abs, 1 / 2.4) - 0.055);
}

function oklabToLinear(L, a, b) {
    const l = Math.pow(L + 0.3963377774 * a + 0.2158037573 * b, 3);
    const m = Math.pow(L - 0.1055613458 * a - 0.0638541728 * b, 3);
    const s = Math.pow(L - 0.0894841775 * a - 1.2914855480 * b, 3);

    return [
        4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
        -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
        -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s
    ];
}

function linearToOklab(r, g, b) {
    const l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);

    return [
        0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
        1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
        0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s
    ];
}

/* CIE Lab, with the D50 white of CSS */
function labToLinear(L, a, b) {
    const fy = (L + 16) / 116;
    const fx = a / 500 + fy;
    const fz = fy - b / 200;
    const e = 216 / 24389, k = 24389 / 27;

    const x = (fx * fx * fx > e ? fx * fx * fx : (116 * fx - 16) / k) * 0.96422;
    const y = L > k * e ? fy * fy * fy : L / k;
    const z = (fz * fz * fz > e ? fz * fz * fz : (116 * fz - 16) / k) * 0.82521;

    return [
        3.1338561 * x - 1.6168667 * y - 0.4906146 * z,
        -0.9787684 * x + 1.9161415 * y + 0.0334540 * z,
        0.0719453 * x - 0.2289914 * y + 1.4052427 * z
    ];
}

function linearToLab(r, g, b) {
    const e = 216 / 24389, k = 24389 / 27;
    const f = (t) => (t > e ? Math.cbrt(t) : (k * t + 16) / 116);

    const fx = f((0.4360747 * r + 0.3850649 * g + 0.1430804 * b) / 0.96422);
    const fy = f(0.2225045 * r + 0.7168786 * g + 0.0606169 * b);
    const fz = f((0.0139322 * r + 0.0971045 * g + 0.7141733 * b) / 0.82521);

    return [116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)];
}

function hslToRGB(h, s, l) {
    h = ((h % 360) + 360) % 360;
    s = Math.min(Math.max(s, 0), 1);
    l = Math.min(Math.max(l, 0), 1);

    const f = (n) => {
        const k = (n + h / 30) % 12;

        return l - s * Math.min(l, 1 - l) * Math.max(-1, Math.min(k - 3, 9 - k, 1));
    };

    return [f(0), f(8), f(4)];
}

function rgbToHSL(r, g, b) {
    const max = Math.max(r, g, b), min = Math.min(r, g, b);
    const l = (max + min) / 2;
    const d = max - min;
    let h = 0, s = 0;

    if (d != 0) {
        s = l == 0 || l == 1 ? 0 : (max - l) / Math.min(l, 1 - l);

        if (max == r) {
            h = (g - b) / d + (g < b ? 6 : 0);
        } else if (max == g) {
            h = (b - r) / d + 2;
        } else {
            h = (r - g) / d + 4;
        }

        h *= 60;
    }

    return [h, s, l];
}

/* A number of a color function : "12", "50%" (of |percentOf|) or "none" */
function component(text, percentOf) {
    if (text === undefined) {
        return NaN;
    }

    if (text === "none") {
        return 0;
    }

    if (text.endsWith("%")) {
        const value = Number(text.substring(0, text.length - 1));

        return text.length > 1 ? value * percentOf / 100 : NaN;
    }

    if (text.startsWith("calc(")) {
        const value = calc(text, null);

        return value !== null && value.unit === "" ? value.px : NaN;
    }

    return text === "" ? NaN : Number(text);
}

function angle(text) {
    if (text === undefined) {
        return NaN;
    }

    const match = /^([-+]?[\d.]+(?:e[-+]?\d+)?)(deg|rad|grad|turn)?$/i.exec(text);

    if (match === null) {
        return text === "none" ? 0 : NaN;
    }

    const value = Number(match[1]);

    switch ((match[2] || "deg").toLowerCase()) {
        case "rad": return value * 180 / Math.PI;
        case "grad": return value * 0.9;
        case "turn": return value * 360;
        default: return value;
    }
}

/* The arguments of a color function : the components, and the alpha after "/" (or the 4th with commas) */
function colorArguments(text) {
    const parts = tokens(text.toLowerCase());
    const values = [];
    let alpha = "1";

    if (parts.includes(",")) {
        for (let i = 0; i < parts.length; i += 2) {
            values.push(parts[i]);

            if (i + 1 < parts.length && parts[i + 1] !== ",") {
                return null;
            }
        }

        if (values.length == 4) {
            alpha = values.pop();
        }
    } else {
        const slash = parts.indexOf("/");

        if (slash != -1) {
            if (slash != parts.length - 2) {
                return null;
            }

            alpha = parts[slash + 1];
            parts.length = slash;
        }

        values.push(...parts);
    }

    const a = component(alpha, 1);

    if (isNaN(a)) {
        return null;
    }

    return { values, alpha: Math.min(Math.max(a, 0), 1) };
}

function rgba(r, g, b, a) {
    return { r: r * 255, g: g * 255, b: b * 255, a };
}

function fromLinearRGB(rgb, a) {
    return rgba(fromLinear(rgb[0]), fromLinear(rgb[1]), fromLinear(rgb[2]), a);
}

/* The coordinates of |color| in a color space, for color-mix() */
function toSpace(color, space) {
    const r = color.r / 255, g = color.g / 255, b = color.b / 255;

    switch (space) {
        case "srgb":
            return [r, g, b];
        case "srgb-linear":
            return [toLinear(r), toLinear(g), toLinear(b)];
        case "hsl":
            return rgbToHSL(r, g, b);
        case "lab":
            return linearToLab(toLinear(r), toLinear(g), toLinear(b));
        case "lch": {
            const lab = linearToLab(toLinear(r), toLinear(g), toLinear(b));

            return [lab[0], Math.hypot(lab[1], lab[2]), Math.atan2(lab[2], lab[1]) * 180 / Math.PI];
        }
        case "oklch": {
            const lab = linearToOklab(toLinear(r), toLinear(g), toLinear(b));

            return [lab[0], Math.hypot(lab[1], lab[2]), Math.atan2(lab[2], lab[1]) * 180 / Math.PI];
        }
        default:
            return linearToOklab(toLinear(r), toLinear(g), toLinear(b));
    }
}

function fromSpace(values, space, a) {
    switch (space) {
        case "srgb":
            return rgba(values[0], values[1], values[2], a);
        case "srgb-linear":
            return fromLinearRGB(values, a);
        case "hsl": {
            const rgb = hslToRGB(values[0], values[1], values[2]);

            return rgba(rgb[0], rgb[1], rgb[2], a);
        }
        case "lab":
            return fromLinearRGB(labToLinear(values[0], values[1], values[2]), a);
        case "lch": {
            const h = values[2] * Math.PI / 180;

            return fromLinearRGB(labToLinear(values[0], values[1] * Math.cos(h), values[1] * Math.sin(h)), a);
        }
        case "oklch": {
            const h = values[2] * Math.PI / 180;

            return fromLinearRGB(oklabToLinear(values[0], values[1] * Math.cos(h), values[1] * Math.sin(h)), a);
        }
        default:
            return fromLinearRGB(oklabToLinear(values[0], values[1], values[2]), a);
    }
}

function colorMix(text) {
    const parts = split(text, ",");

    if (parts.length != 3) {
        return null;
    }

    const method = /^in\s+([a-z0-9-]+)/i.exec(parts[0]);

    if (method === null) {
        return null;
    }

    const space = method[1].toLowerCase();
    const colors = [], weights = [];

    for (let i = 1; i < 3; i++) {
        const words = tokens(parts[i]);
        let weight = NaN;
        let name = "";

        for (const word of words) {
            if (/^[\d.]+%$/.test(word)) {
                weight = Number(word.substring(0, word.length - 1));
            } else {
                name += (name ? " " : "") + word;
            }
        }

        const color = parseColor(name);

        if (color === null) {
            return null;
        }

        if (color === CURRENT) {
            return CURRENT;
        }

        colors.push(color);
        weights.push(weight);
    }

    if (isNaN(weights[0]) && isNaN(weights[1])) {
        weights[0] = weights[1] = 50;
    } else if (isNaN(weights[0])) {
        weights[0] = 100 - weights[1];
    } else if (isNaN(weights[1])) {
        weights[1] = 100 - weights[0];
    }

    const sum = weights[0] + weights[1];

    if (!(sum > 0)) {
        return null;
    }

    const w1 = weights[0] / sum, w2 = weights[1] / sum;
    const a1 = colors[0].a, a2 = colors[1].a;
    const c1 = toSpace(colors[0], space), c2 = toSpace(colors[1], space);
    const alpha = a1 * w1 + a2 * w2;
    const polar = space == "hsl" ? 0 : space == "lch" || space == "oklch" ? 2 : -1;
    const mixed = [0, 0, 0];

    for (let i = 0; i < 3; i++) {
        if (i == polar) {
            /* The hue goes the shorter way, and a color without alpha has no say */
            let h1 = c1[i], h2 = c2[i];

            if (a1 == 0) {
                h1 = h2;
            } else if (a2 == 0) {
                h2 = h1;
            }

            if (h2 - h1 > 180) {
                h1 += 360;
            } else if (h2 - h1 < -180) {
                h2 += 360;
            }

            mixed[i] = h1 * w1 + h2 * w2;
        } else {
            /* With premultiplied components */
            mixed[i] = alpha == 0 ? 0 : (c1[i] * a1 * w1 + c2[i] * a2 * w2) / alpha;
        }
    }

    return clip(fromSpace(mixed, space, alpha * Math.min(sum / 100, 1)));
}

/* What a screen can't show is clipped */
function clip(color) {
    color.r = Math.min(Math.max(color.r, 0), 255);
    color.g = Math.min(Math.max(color.g, 0), 255);
    color.b = Math.min(Math.max(color.b, 0), 255);

    return color;
}

const colorCache = new Map();

/* Returns { r, g, b, a } (0 to 255, alpha from 0 to 1), CURRENT for "currentcolor", null for anything else */
function parseColor(text) {
    let color = colorCache.get(text);

    if (color !== undefined) {
        return color;
    }

    color = parseColorText(text.trim());

    if (colorCache.size >= 4000) {
        colorCache.clear();
    }

    colorCache.set(text, color);

    return color;
}

function parseColorText(text) {
    if (text.charCodeAt(0) == 0x23) {
        const hex = text.substring(1);

        if (!/^[0-9a-f]+$/i.test(hex)) {
            return null;
        }

        const n = parseInt(hex, 16);

        switch (hex.length) {
            case 3:
                return { r: (n >> 8 & 15) * 17, g: (n >> 4 & 15) * 17, b: (n & 15) * 17, a: 1 };
            case 4:
                return { r: (n >> 12 & 15) * 17, g: (n >> 8 & 15) * 17, b: (n >> 4 & 15) * 17, a: (n & 15) / 15 };
            case 6:
                return { r: n >> 16 & 255, g: n >> 8 & 255, b: n & 255, a: 1 };
            case 8:
                return { r: n >>> 24 & 255, g: n >> 16 & 255, b: n >> 8 & 255, a: (n & 255) / 255 };
            default:
                return null;
        }
    }

    const open = text.indexOf("(");

    if (open == -1) {
        const name = text.toLowerCase();

        if (name === "transparent") {
            return { r: 0, g: 0, b: 0, a: 0 };
        }

        if (name === "currentcolor") {
            return CURRENT;
        }

        const value = Object.prototype.hasOwnProperty.call(namedColors, name) ? namedColors[name] : -1;

        return value == -1 ? null : { r: value >> 16 & 255, g: value >> 8 & 255, b: value & 255, a: 1 };
    }

    if (!text.endsWith(")")) {
        return null;
    }

    const name = text.substring(0, open).toLowerCase();
    const inside = text.substring(open + 1, text.length - 1);

    if (name === "color-mix") {
        return colorMix(inside);
    }

    if (name === "light-dark") {
        const parts = split(inside, ",");

        return parts.length == 2 ? parseColor(parts[0]) : null;
    }

    const args = colorArguments(inside);

    if (args === null || args.values[0] === "from") {
        return null;
    }

    const v = args.values;
    const a = args.alpha;
    let result = null;

    switch (name) {
        case "rgb": case "rgba":
            if (v.length == 3) {
                result = rgba(component(v[0], 255) / 255, component(v[1], 255) / 255, component(v[2], 255) / 255, a);
            }
            break;
        case "hsl": case "hsla":
            if (v.length == 3) {
                const rgb = hslToRGB(angle(v[0]), component(v[1], 100) / 100, component(v[2], 100) / 100);

                result = rgba(rgb[0], rgb[1], rgb[2], a);
            }
            break;
        case "hwb":
            if (v.length == 3) {
                let white = component(v[1], 100) / 100, black = component(v[2], 100) / 100;

                if (white + black > 1) {
                    const sum = white + black;

                    white /= sum;
                    black /= sum;
                }

                const rgb = hslToRGB(angle(v[0]), 1, 0.5).map((c) => c * (1 - white - black) + white);

                result = rgba(rgb[0], rgb[1], rgb[2], a);
            }
            break;
        case "lab":
            if (v.length == 3) {
                result = fromLinearRGB(labToLinear(component(v[0], 100), component(v[1], 125), component(v[2], 125)), a);
            }
            break;
        case "lch":
            if (v.length == 3) {
                const c = component(v[1], 150), h = angle(v[2]) * Math.PI / 180;

                result = fromLinearRGB(labToLinear(component(v[0], 100), c * Math.cos(h), c * Math.sin(h)), a);
            }
            break;
        case "oklab":
            if (v.length == 3) {
                result = fromLinearRGB(oklabToLinear(component(v[0], 1), component(v[1], 0.4), component(v[2], 0.4)), a);
            }
            break;
        case "oklch":
            if (v.length == 3) {
                const c = component(v[1], 0.4), h = angle(v[2]) * Math.PI / 180;

                result = fromLinearRGB(oklabToLinear(component(v[0], 1), c * Math.cos(h), c * Math.sin(h)), a);
            }
            break;
        case "color":
            if (v.length == 4) {
                const c = [component(v[1], 1), component(v[2], 1), component(v[3], 1)];

                switch (v[0]) {
                    case "srgb":
                        result = rgba(c[0], c[1], c[2], a);
                        break;
                    case "srgb-linear":
                        result = fromLinearRGB(c, a);
                        break;
                    case "display-p3": {
                        const l = c.map(toLinear);

                        result = fromLinearRGB([
                            1.2249401 * l[0] - 0.2249402 * l[1],
                            -0.0420569 * l[0] + 1.0420571 * l[1],
                            -0.0196376 * l[0] - 0.0786507 * l[1] + 1.0982883 * l[2]
                        ], a);
                        break;
                    }
                }
            }
            break;
    }

    if (result === null || isNaN(result.r) || isNaN(result.g) || isNaN(result.b)) {
        return null;
    }

    return clip(result);
}

/* "rgb(1, 2, 3)" or "rgba(1, 2, 3, 0.5)", as getComputedStyle() gives colors */
function serializeColor(color) {
    const r = Math.round(color.r), g = Math.round(color.g), b = Math.round(color.b);

    if (color.a >= 1) {
        return `rgb(${r}, ${g}, ${b})`;
    }

    return `rgba(${r}, ${g}, ${b}, ${Math.round(color.a * 1000) / 1000})`;
}
/* }}} */

/* {{{ Lengths */
const reLength = /^([-+]?(?:\d+\.?\d*|\.\d+)(?:e[-+]?\d+)?)([a-z%]*)$/i;

/* A length relative to the size of the window was computed : the styles depend on it (see StyleEngine.resized()) */
const usage = { viewport: false };

/* The pixels of one |unit|, NaN if it isn't an absolute or relative length */
function unitToPx(unit, ctx) {
    switch (unit) {
        case "px": return 1;
        case "em": return ctx.fontSize;
        case "rem": return ctx.rootFontSize;
        case "vw": case "svw": case "lvw": case "dvw": case "vi": usage.viewport = true; return ctx.viewportWidth / 100;
        case "vh": case "svh": case "lvh": case "dvh": case "vb": usage.viewport = true; return ctx.viewportHeight / 100;
        case "vmin": usage.viewport = true; return Math.min(ctx.viewportWidth, ctx.viewportHeight) / 100;
        case "vmax": usage.viewport = true; return Math.max(ctx.viewportWidth, ctx.viewportHeight) / 100;
        case "pt": return 96 / 72;
        case "pc": return 16;
        case "in": return 96;
        case "cm": return 96 / 2.54;
        case "mm": return 96 / 25.4;
        case "q": return 96 / 101.6;
        case "ex": case "ch": return ctx.fontSize / 2;
        case "ic": case "cap": return ctx.fontSize;
        case "lh": return ctx.lineHeight || ctx.fontSize * 1.2;
        case "rlh": return ctx.rootFontSize * 1.2;
        default: return NaN;
    }
}

const defaultContext = { fontSize: 16, rootFontSize: 16, viewportWidth: 0, viewportHeight: 0, lineHeight: 0 };

/*
    calc(), min(), max() and clamp() : { px, percent, unit } where unit is
    "" for a plain number (in px), "px" for a length, "%" when a percentage
    takes part. null when the expression can't be computed.
*/
function calc(text, ctx) {
    const parser = { text: text.toLowerCase(), pos: 0, ctx: ctx || defaultContext };
    const value = calcSum(parser);

    calcSpaces(parser);

    return value !== null && parser.pos >= parser.text.length ? value : null;
}

function calcSpaces(parser) {
    while (parser.pos < parser.text.length && parser.text.charCodeAt(parser.pos) <= 0x20) {
        parser.pos++;
    }
}

function calcSum(parser) {
    let left = calcProduct(parser);

    for (;;) {
        calcSpaces(parser);

        const c = parser.text[parser.pos];

        if (left === null || (c !== "+" && c !== "-")) {
            return left;
        }

        parser.pos++;

        const right = calcProduct(parser);

        if (right === null || ((left.unit === "") != (right.unit === ""))) {
            return null;
        }

        const sign = c === "+" ? 1 : -1;

        left = {
            px: left.px + sign * right.px, percent: left.percent + sign * right.percent,
            unit: left.unit === "%" || right.unit === "%" ? "%" : left.unit
        };
    }
}

function calcProduct(parser) {
    let left = calcValue(parser);

    for (;;) {
        calcSpaces(parser);

        const c = parser.text[parser.pos];

        if (left === null || (c !== "*" && c !== "/")) {
            return left;
        }

        parser.pos++;

        const right = calcValue(parser);

        if (right === null) {
            return null;
        }

        if (c === "*") {
            if (left.unit !== "" && right.unit !== "") {
                return null;
            }

            const number = left.unit === "" ? left : right;
            const other = left.unit === "" ? right : left;

            left = { px: other.px * number.px, percent: other.percent * number.px, unit: other.unit };
        } else {
            if (right.unit !== "" || right.px == 0) {
                return null;
            }

            left = { px: left.px / right.px, percent: left.percent / right.px, unit: left.unit };
        }
    }
}

function calcValue(parser) {
    calcSpaces(parser);

    const text = parser.text;
    const start = parser.pos;

    if (text[start] === "(") {
        parser.pos++;

        const value = calcSum(parser);

        calcSpaces(parser);

        if (text[parser.pos] !== ")") {
            return null;
        }

        parser.pos++;

        return value;
    }

    const word = /^[-+]?[a-z][a-z-]*\(/.exec(text.substring(start, start + 12));

    if (word !== null) {
        const negative = word[0][0] === "-" && word[0][1] !== "-";
        const name = word[0].substring(word[0][0] === "-" || word[0][0] === "+" ? 1 : 0, word[0].length - 1);
        const args = [];

        parser.pos += word[0].length;

        for (;;) {
            const value = calcSum(parser);

            if (value === null) {
                return null;
            }

            args.push(value);
            calcSpaces(parser);

            if (text[parser.pos] === ",") {
                parser.pos++;
                continue;
            }

            if (text[parser.pos] !== ")") {
                return null;
            }

            parser.pos++;
            break;
        }

        let result = null;

        /* A percentage can't be compared with a length before the layout : only when all are of one kind */
        const comparable = args.every((arg) => arg.unit === args[0].unit
                                               && (arg.unit !== "%" || arg.px == 0));
        const key = args[0].unit === "%" ? "percent" : "px";
        const make = (value) => ({ px: key === "px" ? value : 0, percent: key === "px" ? 0 : value, unit: args[0].unit });

        switch (name) {
            case "calc":
                result = args.length == 1 ? args[0] : null;
                break;
            case "min":
                result = comparable ? make(Math.min(...args.map((arg) => arg[key]))) : null;
                break;
            case "max":
                result = comparable ? make(Math.max(...args.map((arg) => arg[key]))) : null;
                break;
            case "clamp":
                result = comparable && args.length == 3
                    ? make(Math.max(args[0][key], Math.min(args[1][key], args[2][key]))) : null;
                break;
        }

        if (result !== null && negative) {
            result = { px: -result.px, percent: -result.percent, unit: result.unit };
        }

        return result;
    }

    const match = /^[-+]?(?:\d+\.?\d*|\.\d+)(?:e[-+]?\d+)?/.exec(text.substring(start, start + 40));

    if (match === null) {
        return null;
    }

    let end = start + match[0].length;
    const unitStart = end;

    while (end < text.length && (text.charCodeAt(end) == 0x25 || (text.charCodeAt(end) >= 0x61 && text.charCodeAt(end) <= 0x7a))) {
        end++;
    }

    parser.pos = end;

    const number = Number(match[0]);
    const unit = text.substring(unitStart, end);

    if (unit === "") {
        return { px: number, percent: 0, unit: "" };
    }

    if (unit === "%") {
        return { px: 0, percent: number, unit: "%" };
    }

    const factor = unitToPx(unit, parser.ctx);

    return isNaN(factor) ? null : { px: number * factor, percent: 0, unit: "px" };
}

function round(value) {
    return Math.round(value * 10000) / 10000;
}

/*
    The computed value of a length or a percentage : "12px", "50%",
    "calc(50% + 4px)". Anything else (a keyword) is returned as it is.
*/
function computeLength(text, ctx) {
    const match = reLength.exec(text);

    if (match !== null) {
        const unit = match[2].toLowerCase();

        if (unit === "px") {
            return match[1].charCodeAt(0) == 0x2b || /[.e]/i.test(match[1]) ? round(Number(match[1])) + "px" : text;
        }

        if (unit === "%") {
            return text;
        }

        if (unit === "") {
            /* Only 0 is a length without unit */
            return Number(match[1]) == 0 ? "0px" : text;
        }

        const factor = unitToPx(unit, ctx);

        return isNaN(factor) ? text : round(Number(match[1]) * factor) + "px";
    }

    if (text.includes("(") && /^(calc|min|max|clamp)\(/i.test(text)) {
        const value = calc(text, ctx);

        if (value !== null && value.unit !== "") {
            if (value.unit === "px") {
                return round(value.px) + "px";
            }

            if (value.px == 0) {
                return round(value.percent) + "%";
            }

            return `calc(${round(value.percent)}% ${value.px < 0 ? "-" : "+"} ${round(Math.abs(value.px))}px)`;
        }
    }

    return text;
}

/* A computed length as numbers : { px, percent } ("calc(50% + 4px)" has both), null for a keyword */
const lengthCache = new Map();

function lengthParts(text) {
    let parts = lengthCache.get(text);

    if (parts !== undefined) {
        return parts;
    }

    parts = null;

    if (text.endsWith("px")) {
        const value = Number(text.substring(0, text.length - 2));

        parts = isNaN(value) ? null : { px: value, percent: 0 };
    } else if (text.endsWith("%")) {
        const value = Number(text.substring(0, text.length - 1));

        parts = isNaN(value) ? null : { px: 0, percent: value };
    } else if (text.startsWith("calc(")) {
        const value = calc(text, null);

        parts = value === null ? null : { px: value.px, percent: value.percent };
    } else if (text === "0") {
        parts = { px: 0, percent: 0 };
    }

    if (lengthCache.size >= 4000) {
        lengthCache.clear();
    }

    lengthCache.set(text, parts);

    return parts;
}
/* }}} */

/* {{{ The properties */
const INHERITED = 1;

/* Kinds of values : what computing one means */
const RAW = 0, LENGTH = 1, COLOR = 2, KEYWORD = 3, NUMBER = 4;

const longhands = new Map();

function declare(kind, inherited, text) {
    for (const line of text.trim().split("\n")) {
        const space = line.trim().indexOf(" ");
        const name = line.trim().substring(0, space);

        longhands.set(name, { name, initial: line.trim().substring(space + 1).trim(), inherited, kind });
    }
}

declare(KEYWORD, false, `
    align-content normal
    align-items normal
    align-self auto
    appearance none
    background-attachment scroll
    background-clip border-box
    background-origin padding-box
    background-repeat repeat
    border-top-style none
    border-right-style none
    border-bottom-style none
    border-left-style none
    box-sizing content-box
    clear none
    display inline
    flex-direction row
    flex-wrap nowrap
    float none
    isolation auto
    justify-content normal
    justify-items normal
    justify-self auto
    mix-blend-mode normal
    object-fit fill
    outline-style none
    overflow-x visible
    overflow-y visible
    position static
    resize none
    table-layout auto
    text-decoration-style solid
    unicode-bidi normal
    user-select auto
    app-region none
`);

declare(KEYWORD, true, `
    border-collapse separate
    caption-side top
    direction ltr
    empty-cells show
    font-style normal
    font-kerning auto
    list-style-position outside
    list-style-type disc
    overflow-wrap normal
    pointer-events auto
    text-align start
    text-rendering auto
    text-transform none
    visibility visible
    white-space normal
    word-break normal
    writing-mode horizontal-tb
`);

declare(LENGTH, false, `
    border-top-width 3px
    border-right-width 3px
    border-bottom-width 3px
    border-left-width 3px
    border-top-left-radius 0px
    border-top-right-radius 0px
    border-bottom-right-radius 0px
    border-bottom-left-radius 0px
    bottom auto
    column-gap normal
    flex-basis auto
    height auto
    left auto
    margin-top 0px
    margin-right 0px
    margin-bottom 0px
    margin-left 0px
    max-height none
    max-width none
    min-height auto
    min-width auto
    outline-offset 0px
    outline-width 3px
    padding-top 0px
    padding-right 0px
    padding-bottom 0px
    padding-left 0px
    right auto
    row-gap normal
    top auto
    width auto
    background-position 0% 0%
    background-size auto
    object-position 50% 50%
    transform-origin 50% 50%
    vertical-align baseline
    scroll-margin-top 0px
    scroll-margin-right 0px
    scroll-margin-bottom 0px
    scroll-margin-left 0px
    scroll-padding-top auto
    scroll-padding-right auto
    scroll-padding-bottom auto
    scroll-padding-left auto
`);

declare(LENGTH, true, `
    border-spacing 0px 0px
    letter-spacing normal
    text-indent 0px
    word-spacing 0px
`);

declare(COLOR, false, `
    background-color rgba(0, 0, 0, 0)
    border-top-color currentcolor
    border-right-color currentcolor
    border-bottom-color currentcolor
    border-left-color currentcolor
    outline-color currentcolor
    text-decoration-color currentcolor
`);

declare(COLOR, true, `
    color rgb(0, 0, 0)
    caret-color auto
    accent-color auto
    -webkit-text-fill-color currentcolor
`);

declare(NUMBER, false, `
    flex-grow 0
    flex-shrink 1
    opacity 1
    order 0
`);

declare(RAW, false, `
    animation none
    aspect-ratio auto
    backdrop-filter none
    background-image none
    box-shadow none
    clip-path none
    content normal
    filter none
    rotate none
    scale none
    line-clamp none
    text-decoration-line none
    text-decoration-thickness auto
    text-overflow clip
    transform none
    transition all
    translate none
    will-change auto
    z-index auto
    zoom 1
`);

declare(RAW, true, `
    cursor auto
    font-family system-ui
    font-feature-settings normal
    font-size 16px
    font-stretch 100%
    font-variant normal
    font-variation-settings normal
    font-weight 400
    line-height normal
    list-style-image none
    quotes auto
    tab-size 8
    text-shadow none
    -webkit-font-smoothing auto
    -webkit-tap-highlight-color rgba(0, 0, 0, 0.18)
`);

const inheritedNames = [];

for (const property of longhands.values()) {
    if (property.inherited) {
        inheritedNames.push(property.name);
    }
}

/* Other names of the same properties : the logical ones (the text goes from left to right) and old ones */
const aliases = new Map(Object.entries({
    "margin-inline-start": "margin-left", "margin-inline-end": "margin-right",
    "margin-block-start": "margin-top", "margin-block-end": "margin-bottom",
    "padding-inline-start": "padding-left", "padding-inline-end": "padding-right",
    "padding-block-start": "padding-top", "padding-block-end": "padding-bottom",
    "inset-inline-start": "left", "inset-inline-end": "right",
    "inset-block-start": "top", "inset-block-end": "bottom",
    "border-inline-start-width": "border-left-width", "border-inline-end-width": "border-right-width",
    "border-block-start-width": "border-top-width", "border-block-end-width": "border-bottom-width",
    "border-inline-start-style": "border-left-style", "border-inline-end-style": "border-right-style",
    "border-block-start-style": "border-top-style", "border-block-end-style": "border-bottom-style",
    "border-inline-start-color": "border-left-color", "border-inline-end-color": "border-right-color",
    "border-block-start-color": "border-top-color", "border-block-end-color": "border-bottom-color",
    "border-inline-start": "border-left", "border-inline-end": "border-right",
    "border-block-start": "border-top", "border-block-end": "border-bottom",
    "border-start-start-radius": "border-top-left-radius", "border-start-end-radius": "border-top-right-radius",
    "border-end-start-radius": "border-bottom-left-radius", "border-end-end-radius": "border-bottom-right-radius",
    "inline-size": "width", "block-size": "height",
    "min-inline-size": "min-width", "min-block-size": "min-height",
    "max-inline-size": "max-width", "max-block-size": "max-height",
    "overflow-inline": "overflow-x", "overflow-block": "overflow-y",
    "word-wrap": "overflow-wrap", "grid-gap": "gap", "grid-row-gap": "row-gap", "grid-column-gap": "column-gap",
    "-webkit-appearance": "appearance", "-moz-appearance": "appearance",
    "-webkit-user-select": "user-select", "-moz-user-select": "user-select",
    "-webkit-app-region": "app-region",
    "-webkit-transform": "transform", "-webkit-transition": "transition", "-webkit-animation": "animation",
    "-webkit-filter": "filter", "-webkit-backdrop-filter": "backdrop-filter",
    "-webkit-box-sizing": "box-sizing", "-webkit-box-shadow": "box-shadow", "-webkit-line-clamp": "line-clamp",
    "-webkit-border-radius": "border-radius", "-webkit-flex": "flex", "-webkit-align-items": "align-items",
    "-webkit-justify-content": "justify-content", "-webkit-flex-direction": "flex-direction",
    "-webkit-order": "order", "-webkit-opacity": "opacity"
}));

const sides = ["top", "right", "bottom", "left"];
const borderStyles = new Set(["none", "hidden", "dotted", "dashed", "solid", "double", "groove", "ridge", "inset",
                              "outset"]);
const wide = new Set(["inherit", "initial", "unset", "revert", "revert-layer"]);

function isLength(token) {
    return reLength.test(token) || /^(calc|min|max|clamp|var|env)\(/i.test(token);
}

function isWidth(token) {
    return token === "thin" || token === "medium" || token === "thick" || isLength(token);
}

/* 1 to 4 values, for the 4 sides : top, right, bottom, left */
function fourSides(value, names, out) {
    const parts = tokens(value);

    if (parts.length < 1 || parts.length > 4 || parts.includes(",") || parts.includes("/")) {
        return false;
    }

    out.push(names[0], parts[0], names[1], parts[1] || parts[0], names[2], parts[2] || parts[0],
             names[3], parts[3] || parts[1] || parts[0]);

    return true;
}

function twoValues(value, first, second, out) {
    const parts = tokens(value);

    if (parts.length < 1 || parts.length > 2) {
        return false;
    }

    out.push(first, parts[0], second, parts[1] || parts[0]);

    return true;
}

/* "1px solid red", in any order : a width, a style and a color */
function borderParts(value) {
    const parts = tokens(value);
    let width = null, style = null, color = null;

    for (const part of parts) {
        const lower = part.toLowerCase();

        if (style === null && borderStyles.has(lower)) {
            style = lower;
        } else if (width === null && isWidth(lower)) {
            width = part;
        } else if (color === null) {
            color = part;
        } else {
            return null;
        }
    }

    return { width: width || "medium", style: style || "none", color: color || "currentcolor" };
}

function expandBorder(value, edges, out) {
    const parts = borderParts(value);

    if (parts === null) {
        return false;
    }

    for (const side of edges) {
        out.push(`border-${side}-width`, parts.width, `border-${side}-style`, parts.style,
                 `border-${side}-color`, parts.color);
    }

    return true;
}

const fontSizes = new Set(["xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large", "xxx-large",
                           "larger", "smaller", "math"]);
const systemFonts = new Set(["caption", "icon", "menu", "message-box", "small-caption", "status-bar"]);

function expandFont(value, out) {
    const parts = tokens(value);
    let style = "normal", variant = "normal", weight = "normal", stretch = "normal";
    let i = 0;

    if (parts.length == 1 && systemFonts.has(parts[0].toLowerCase())) {
        out.push("font-style", "normal", "font-variant", "normal", "font-weight", "400", "font-stretch", "100%",
                 "font-size", "13px", "line-height", "normal", "font-family", "system-ui");

        return true;
    }

    for (; i < parts.length; i++) {
        const lower = parts[i].toLowerCase();

        if (lower === "normal") {
            continue;
        }

        if (lower === "italic" || lower === "oblique") {
            style = lower;
        } else if (lower === "small-caps") {
            variant = lower;
        } else if (lower === "bold" || lower === "bolder" || lower === "lighter" || /^[1-9]\d{0,3}$/.test(lower)) {
            weight = lower;
        } else if (/^(ultra-|extra-|semi-)?(condensed|expanded)$/.test(lower)) {
            stretch = lower;
        } else {
            break;
        }
    }

    if (i >= parts.length || !(fontSizes.has(parts[i].toLowerCase()) || isLength(parts[i]))) {
        return false;
    }

    const size = parts[i++];
    let lineHeight = "normal";

    if (parts[i] === "/") {
        lineHeight = parts[i + 1];
        i += 2;
    }

    if (lineHeight === undefined || i >= parts.length) {
        return false;
    }

    /* The family is the rest, as it was written */
    let family = "";

    for (; i < parts.length; i++) {
        family += parts[i] === "," ? ", " : (family === "" || family.endsWith(", ") ? "" : " ") + parts[i];
    }

    out.push("font-style", style, "font-variant", variant, "font-weight", weight, "font-stretch", stretch,
             "font-size", size, "line-height", lineHeight, "font-family", family);

    return true;
}

const repeats = new Set(["repeat", "no-repeat", "repeat-x", "repeat-y", "space", "round"]);
const boxes = new Set(["border-box", "padding-box", "content-box"]);
const attachments = new Set(["scroll", "fixed", "local"]);

function isImage(token) {
    return /^(url|image|image-set|cross-fade|element|paint|(-webkit-)?(repeating-)?(linear|radial|conic)-gradient)\(/i
        .test(token);
}

function expandBackground(value, out) {
    const layers = split(value, ",");
    const images = [], positions = [], sizes = [], repeat = [], attachment = [], origin = [], clip = [];
    let color = "rgba(0, 0, 0, 0)";

    for (let l = 0; l < layers.length; l++) {
        const parts = tokens(layers[l]);
        let image = "none", position = "", size = "", rep = "", attach = "scroll", box = [];
        let afterSlash = false;

        for (const part of parts) {
            const lower = part.toLowerCase();

            if (part === "/") {
                afterSlash = true;
            } else if (isImage(part) || lower === "none") {
                image = part;
            } else if (repeats.has(lower)) {
                rep += (rep ? " " : "") + lower;
            } else if (attachments.has(lower)) {
                attach = lower;
            } else if (boxes.has(lower)) {
                box.push(lower);
            } else if (/^(left|right|top|bottom|center)$/.test(lower) || isLength(lower)
                       || lower === "auto" || lower === "cover" || lower === "contain") {
                if (afterSlash) {
                    size += (size ? " " : "") + part;
                } else {
                    position += (position ? " " : "") + part;
                }
            } else if (l == layers.length - 1 && parseColor(part) !== null || /^var\(/i.test(part)) {
                color = part;
            } else {
                return false;
            }
        }

        images.push(image);
        positions.push(position || "0% 0%");
        sizes.push(size || "auto");
        repeat.push(rep || "repeat");
        attachment.push(attach);
        origin.push(box[0] || "padding-box");
        clip.push(box[1] || box[0] || "border-box");
    }

    out.push("background-image", images.join(", "), "background-position", positions.join(", "),
             "background-size", sizes.join(", "), "background-repeat", repeat.join(", "),
             "background-attachment", attachment.join(", "), "background-origin", origin.join(", "),
             "background-clip", clip.join(", "), "background-color", color);

    return true;
}

const shorthands = new Map();

function shorthand(name, names, expandValue) {
    shorthands.set(name, { name, names, expand: expandValue });
}

for (const [name, format] of [["margin", "margin-%"], ["padding", "padding-%"], ["inset", "%"],
                              ["border-width", "border-%-width"], ["border-style", "border-%-style"],
                              ["border-color", "border-%-color"], ["scroll-margin", "scroll-margin-%"],
                              ["scroll-padding", "scroll-padding-%"]]) {
    const names = sides.map((side) => format.replace("%", side));

    shorthand(name, names, (value, out) => fourSides(value, names, out));
}

for (const [name, first, second] of [
    ["margin-inline", "margin-left", "margin-right"], ["margin-block", "margin-top", "margin-bottom"],
    ["padding-inline", "padding-left", "padding-right"], ["padding-block", "padding-top", "padding-bottom"],
    ["inset-inline", "left", "right"], ["inset-block", "top", "bottom"],
    ["border-inline-width", "border-left-width", "border-right-width"],
    ["border-block-width", "border-top-width", "border-bottom-width"],
    ["border-inline-style", "border-left-style", "border-right-style"],
    ["border-block-style", "border-top-style", "border-bottom-style"],
    ["border-inline-color", "border-left-color", "border-right-color"],
    ["border-block-color", "border-top-color", "border-bottom-color"],
    ["gap", "row-gap", "column-gap"], ["overflow", "overflow-x", "overflow-y"],
    ["place-content", "align-content", "justify-content"], ["place-items", "align-items", "justify-items"],
    ["place-self", "align-self", "justify-self"]
]) {
    shorthand(name, [first, second], (value, out) => twoValues(value, first, second, out));
}

function borderNames(edges) {
    const names = [];

    for (const side of edges) {
        names.push(`border-${side}-width`, `border-${side}-style`, `border-${side}-color`);
    }

    return names;
}

shorthand("border", borderNames(sides), (value, out) => expandBorder(value, sides, out));
shorthand("border-inline", borderNames(["left", "right"]), (value, out) => expandBorder(value, ["left", "right"], out));
shorthand("border-block", borderNames(["top", "bottom"]), (value, out) => expandBorder(value, ["top", "bottom"], out));

for (const side of sides) {
    shorthand(`border-${side}`, borderNames([side]), (value, out) => expandBorder(value, [side], out));
}

const corners = ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius",
                 "border-bottom-left-radius"];

shorthand("border-radius", corners, (value, out) => {
    const parts = split(value, "/");

    if (parts.length > 2) {
        return false;
    }

    const horizontal = [], vertical = [];

    if (!fourSides(parts[0], corners, horizontal) || (parts.length == 2 && !fourSides(parts[1], corners, vertical))) {
        return false;
    }

    for (let i = 0; i < 8; i += 2) {
        out.push(horizontal[i], vertical.length && vertical[i + 1] !== horizontal[i + 1]
                                ? horizontal[i + 1] + " " + vertical[i + 1] : horizontal[i + 1]);
    }

    return true;
});

shorthand("outline", ["outline-width", "outline-style", "outline-color"], (value, out) => {
    const parts = tokens(value);
    let width = "medium", style = "none", color = "currentcolor";

    for (const part of parts) {
        const lower = part.toLowerCase();

        if (borderStyles.has(lower) || lower === "auto") {
            style = lower;
        } else if (isWidth(lower)) {
            width = part;
        } else {
            color = part;
        }
    }

    out.push("outline-width", width, "outline-style", style, "outline-color", color);

    return true;
});

shorthand("flex", ["flex-grow", "flex-shrink", "flex-basis"], (value, out) => {
    const parts = tokens(value);
    let grow = "1", shrink = "1", basis = "0%";

    if (parts.length == 1 && parts[0].toLowerCase() === "none") {
        grow = "0";
        shrink = "0";
        basis = "auto";
    } else if (parts.length == 1 && parts[0].toLowerCase() === "auto") {
        basis = "auto";
    } else if (parts.length == 1 && parts[0].toLowerCase() === "initial") {
        grow = "0";
        basis = "auto";
    } else {
        let numbers = 0;

        if (parts.length < 1 || parts.length > 3) {
            return false;
        }

        for (const part of parts) {
            if (/^[-+]?[\d.]+(e[-+]?\d+)?$/i.test(part) && !(numbers == 2)) {
                if (numbers++ == 0) {
                    grow = part;
                } else {
                    shrink = part;
                }
            } else {
                basis = part;
            }
        }
    }

    out.push("flex-grow", grow, "flex-shrink", shrink, "flex-basis", basis);

    return true;
});

shorthand("flex-flow", ["flex-direction", "flex-wrap"], (value, out) => {
    let direction = "row", wrap = "nowrap";

    for (const part of tokens(value.toLowerCase())) {
        if (part === "wrap" || part === "nowrap" || part === "wrap-reverse") {
            wrap = part;
        } else {
            direction = part;
        }
    }

    out.push("flex-direction", direction, "flex-wrap", wrap);

    return true;
});

shorthand("background", ["background-image", "background-position", "background-size", "background-repeat",
                         "background-attachment", "background-origin", "background-clip", "background-color"],
          expandBackground);

shorthand("font", ["font-style", "font-variant", "font-weight", "font-stretch", "font-size", "line-height",
                   "font-family"], expandFont);

shorthand("text-decoration", ["text-decoration-line", "text-decoration-style", "text-decoration-color",
                              "text-decoration-thickness"], (value, out) => {
    let line = "", style = "solid", color = "currentcolor", thickness = "auto";

    for (const part of tokens(value)) {
        const lower = part.toLowerCase();

        if (/^(none|underline|overline|line-through|blink)$/.test(lower)) {
            line += (line ? " " : "") + lower;
        } else if (/^(solid|double|dotted|dashed|wavy)$/.test(lower)) {
            style = lower;
        } else if (lower === "auto" || lower === "from-font" || isLength(lower)) {
            thickness = part;
        } else {
            color = part;
        }
    }

    out.push("text-decoration-line", line || "none", "text-decoration-style", style,
             "text-decoration-color", color, "text-decoration-thickness", thickness);

    return true;
});

shorthand("list-style", ["list-style-type", "list-style-position", "list-style-image"], (value, out) => {
    let type = "disc", position = "outside", image = "none";
    let none = 0;

    for (const part of tokens(value)) {
        const lower = part.toLowerCase();

        if (lower === "inside" || lower === "outside") {
            position = lower;
        } else if (lower === "none") {
            none++;
        } else if (isImage(part)) {
            image = part;
        } else {
            type = part;
            none--;
        }
    }

    if (none > 0) {
        type = "none";
    }

    out.push("list-style-type", type, "list-style-position", position, "list-style-image", image);

    return true;
});

/*
    The longhands a declaration sets, appended to |out| as name, value,
    name, value... Returns false when the value isn't one the property
    takes. A value with var() can't be expanded before the variables are
    known : the caller keeps the declaration as it is until then.
*/
function expand(name, value, out) {
    const alias = aliases.get(name);

    if (alias !== undefined) {
        name = alias;
    }

    const property = shorthands.get(name);

    if (property === undefined) {
        out.push(name, value);

        return true;
    }

    if (wide.has(value.toLowerCase())) {
        for (const longhand of property.names) {
            out.push(longhand, value);
        }

        return true;
    }

    return property.expand(value, out);
}

function isShorthand(name) {
    return shorthands.has(aliases.get(name) || name);
}

/* What a shorthand reads as, from the values of its longhands (|get| gives one) */
function serializeShorthand(name, get) {
    const property = shorthands.get(name);

    if (property === undefined) {
        return "";
    }

    const values = property.names.map(get);

    if (values.some((value) => value === "" || value === undefined)) {
        return "";
    }

    switch (name) {
        case "margin": case "padding": case "inset": case "border-width": case "border-style":
        case "border-color": case "scroll-margin": case "scroll-padding": case "border-radius": {
            const [top, right, bottom, left] = values;

            if (name === "border-radius" && values.some((value) => value.includes(" "))) {
                return "";
            }

            if (left !== right) {
                return `${top} ${right} ${bottom} ${left}`;
            }

            if (bottom !== top) {
                return `${top} ${right} ${bottom}`;
            }

            return right !== top ? `${top} ${right}` : top;
        }
        case "border": case "border-inline": case "border-block":
            for (let i = 3; i < values.length; i++) {
                if (values[i] !== values[i % 3]) {
                    return "";
                }
            }

            return `${values[0]} ${values[1]} ${values[2]}`;
        case "flex-flow":
            return values[1] === "nowrap" ? values[0] : values[0] === "row" ? values[1] : values.join(" ");
        case "background":
            return values[0] === "none" ? values[7] : "";
        case "font":
            return `${values[0] === "normal" ? "" : values[0] + " "}${values[2] === "400" ? "" : values[2] + " "}`
                 + `${values[4]}${values[5] === "normal" ? "" : " / " + values[5]} ${values[6]}`;
        case "text-decoration":
            return values[0] + (values[1] === "solid" ? "" : " " + values[1]) + " " + values[2];
        default:
            if (property.names.length == 2) {
                return values[0] === values[1] ? values[0] : values.join(" ");
            }

            return values.join(" ");
    }
}
/* }}} */

export { tokens, split, call, parseColor, serializeColor, CURRENT, calc, computeLength, lengthParts, unitToPx,
    usage, longhands, shorthands, aliases, inheritedNames, expand, isShorthand, serializeShorthand, borderStyles,
    wide, RAW, LENGTH, COLOR, KEYWORD, NUMBER, INHERITED };
