/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/* What the display reads of the computed values : lists and colors */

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

export { split, parseColor, CURRENT };
