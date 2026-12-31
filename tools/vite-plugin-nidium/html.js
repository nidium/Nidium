/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    An HTML page of Vite, once built, as an NML file: nidium reads its
    applications as XML, and has no parser of HTML.

    - <title> is the title of the window, the options give its size.
    - The scripts (<head> and <body>) are the <assets>, in their order: a
      module script there waits until the layout is made, as in HTML.
    - The stylesheets (<link rel="stylesheet">, <style>) and what <body> has
      are the <layout>, written as XML: the elements without end tag are
      closed (<br/>), every attribute has a quoted value, and the references
      XML doesn't know are numbers (&nbsp; is &#160;).

    It reads what an index.html of an application has, not any page of the
    web: a start tag isn't closed by the next one (<p> stays open until
    </p>), and an element that isn't closed ends with its parent.
*/

const VOID = new Set(["area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "param", "source",
                      "track", "wbr"]);

/* Their content is text until their end tag */
const RAW = new Set(["script", "style", "title", "textarea"]);

/* The references of HTML that XML doesn't have, the ones an application writes */
const NAMED = {
    nbsp: 160, copy: 169, reg: 174, trade: 8482, deg: 176, middot: 183, bull: 8226, hellip: 8230, mdash: 8212,
    ndash: 8211, laquo: 171, raquo: 187, lsquo: 8216, rsquo: 8217, ldquo: 8220, rdquo: 8221, times: 215,
    divide: 247, euro: 8364, pound: 163, yen: 165, cent: 162, sect: 167, para: 182, larr: 8592, rarr: 8594,
    uarr: 8593, darr: 8595, harr: 8596, check: 10003, hearts: 9829, star: 9734, thinsp: 8201, ensp: 8194,
    emsp: 8195, zwj: 8205, zwnj: 8204, shy: 173
};

const XML_NAMED = new Set(["amp", "lt", "gt", "quot", "apos"]);

/* {{{ Reading */
function parse(html, warn) {
    const root = { name: "#root", attrs: [], children: [] };
    const stack = [root];
    const attrRe = /\s*([^\s"'>/=]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/y;
    let i = 0;

    const top = () => stack[stack.length - 1];

    while (i < html.length) {
        if (html.startsWith("<!--", i)) {
            const end = html.indexOf("-->", i + 4);
            i = end < 0 ? html.length : end + 3;
            continue;
        }

        if (html.startsWith("<!", i) || html.startsWith("<?", i)) {
            const end = html.indexOf(">", i);
            i = end < 0 ? html.length : end + 1;
            continue;
        }

        const end = /^<\/([a-zA-Z][^\s>/]*)\s*>/.exec(html.slice(i, i + 256));

        if (end) {
            const name = end[1].toLowerCase();
            const at = stack.findLastIndex((node) => node.name === name);

            if (at > 0) {
                stack.length = at;
            } else {
                warn(`</${name}> closes nothing`);
            }

            i += end[0].length;
            continue;
        }

        const start = /^<([a-zA-Z][^\s>/]*)/.exec(html.slice(i, i + 256));

        if (!start) {
            const next = html.indexOf("<", i + 1);
            const text = html.slice(i, next < 0 ? html.length : next);

            top().children.push({ text });
            i += text.length;
            continue;
        }

        const element = { name: start[1].toLowerCase(), attrs: [], children: [] };
        let match;

        i += start[0].length;
        attrRe.lastIndex = i;

        while ((match = attrRe.exec(html)) !== null) {
            const value = match[2] ?? match[3] ?? match[4] ?? null;

            element.attrs.push([match[1].toLowerCase(), value]);
            i = attrRe.lastIndex;
        }

        const close = /^\s*(\/?)>/.exec(html.slice(i, i + 64));

        if (!close) {
            throw new Error(`The tag <${element.name}> isn't closed`);
        }

        i += close[0].length;
        top().children.push(element);

        if (RAW.has(element.name)) {
            const endTag = new RegExp(`</${element.name}\\s*>`, "ig");

            endTag.lastIndex = i;

            const found = endTag.exec(html);
            const to = found ? found.index : html.length;

            element.raw = html.slice(i, to);
            i = found ? endTag.lastIndex : html.length;
        } else if (!VOID.has(element.name) && close[1] !== "/") {
            stack.push(element);
        }
    }

    return root;
}

function find(node, name) {
    for (const child of node.children || []) {
        if (child.name === name) {
            return child;
        }
    }

    return null;
}

function attr(element, name) {
    const found = element.attrs.find((entry) => entry[0] === name);

    return found ? found[1] ?? "" : null;
}
/* }}} */

/* {{{ Writing */
/* Text of HTML as XML: its references are kept, the ones XML doesn't know are numbers */
function escapeText(text) {
    return text.replace(/&(#[0-9]+;|#[xX][0-9a-fA-F]+;|([a-zA-Z][a-zA-Z0-9]*);)?/g, (all, ref, name) => {
        if (ref === undefined) {
            return "&amp;";
        }

        if (name === undefined || XML_NAMED.has(name)) {
            return all;
        }

        return name in NAMED ? `&#${NAMED[name]};` : `&amp;${name};`;
    }).replace(/</g, "&lt;");
}

function escapeAttribute(value) {
    return escapeText(value).replace(/"/g, "&quot;");
}

/* Raw text (a stylesheet, a script) as the content of an element of XML */
function escapeRaw(text) {
    return text.replace(/&/g, "&amp;").replace(/</g, "&lt;");
}

function cdata(text) {
    return `<![CDATA[${text.replace(/]]>/g, "]]]]><![CDATA[>")}]]>`;
}

function writeAttributes(attrs) {
    return attrs.map(([name, value]) => ` ${name}="${escapeAttribute(value ?? "")}"`).join("");
}

function writeNode(node) {
    if (node.text !== undefined) {
        return escapeText(node.text);
    }

    const open = `<${node.name}${writeAttributes(node.attrs)}`;

    if (VOID.has(node.name)) {
        return `${open}/>`;
    }

    if (node.raw !== undefined) {
        return `${open}>${escapeRaw(node.raw)}</${node.name}>`;
    }

    return `${open}>${node.children.map(writeNode).join("")}</${node.name}>`;
}

/* What a script of the page is in <assets> */
function writeScript(script) {
    const src = attr(script, "src");
    const type = attr(script, "type");
    const module = type !== null && type.toLowerCase() === "module";
    const attrs = module ? ' type="module"' : "";

    if (src !== null) {
        return `<script${attrs} src="${escapeAttribute(src)}"></script>`;
    }

    return `<script${attrs}>${cdata(script.raw || "")}</script>`;
}
/* }}} */

/*
    |options| : { width, height, resizable, minWidth, minHeight, orientation, statusBar, titleBar, windowButtons, corners, identifier, icon, documents, title }
*/
export function htmlToNML(html, options = {}, warn = () => {}) {
    const root = parse(html, warn);
    const page = find(root, "html") || root;
    /* Without <head>, what can only be in a head is taken from the page */
    const HEAD_ONLY = new Set(["title", "meta", "link", "base"]);
    const head = find(page, "head") || { children: page.children.filter((node) => HEAD_ONLY.has(node.name)) };
    const body = find(page, "body") || {
        attrs: [], children: page.children.filter((node) => node.name !== "head" && !head.children.includes(node))
    };

    const scripts = [];
    const styles = [];
    let title = options.title ?? null;

    for (const node of head.children) {
        if (node.name === "title" && title === null) {
            title = (node.raw || "").trim();
        } else if (node.name === "script") {
            scripts.push(node);
        } else if (node.name === "style") {
            styles.push(node);
        } else if (node.name === "link" && /(^|\s)stylesheet(\s|$)/i.test(attr(node, "rel") || "")) {
            styles.push({ name: "link", attrs: node.attrs.filter(([name]) => name !== "crossorigin"), children: [] });
        }
    }

    /* The scripts of the body go to <assets> too: nidium runs them from there */
    const takeScripts = (node) => {
        node.children = node.children.filter((child) => {
            if (child.name === "script") {
                scripts.push(child);
                return false;
            }

            if (child.children) {
                takeScripts(child);
            }

            return true;
        });
    };

    takeScripts(body);

    const width = options.width ?? 1024, height = options.height ?? 768;
    const meta = [
        `        <title>${escapeText(title || "nidium")}</title>`,
        `        <viewport>${width}x${height}</viewport>`
    ];

    if (options.resizable !== false) {
        meta.push("        <resizable>true</resizable>");

        /* The smallest size the user can give the window: one alone keeps the default of the other */
        if (options.minWidth || options.minHeight) {
            meta.push(`        <minsize>${options.minWidth || 320}x${options.minHeight || 240}</minsize>`);
        }
    }

    /* Where the screen turns (a phone): the only way the window does */
    if (options.orientation === "landscape" || options.orientation === "portrait") {
        meta.push(`        <orientation>${options.orientation}</orientation>`);
    }

    /* The text of the status bar of a phone from the start ("dark", "light"), or none ("hidden") */
    if (["dark", "light", "hidden"].includes(options.statusBar)) {
        meta.push(`        <statusbar>${options.statusBar}</statusbar>`);
    }

    /* No title bar: the page fills the window, the buttons of the system stay over it (macOS) */
    if (options.titleBar === "hidden") {
        meta.push("        <titlebar>hidden</titlebar>");

        if (Array.isArray(options.windowButtons)) {
            meta.push(`        <windowbuttons>${options.windowButtons[0]},${options.windowButtons[1]}</windowbuttons>`);
        }
    }

    /* Square corners for the window (macOS) */
    if (options.corners === "square") {
        meta.push("        <corners>square</corners>");
    }

    if (options.identifier) {
        meta.push(`        <identifier>${escapeText(options.identifier)}</identifier>`);
    }

    /* public/icon.png is found without it */
    if (options.icon) {
        meta.push(`        <icon>${escapeText(options.icon)}</icon>`);
    }

    /* The files the application opens: `nidium build` declares them to macOS */
    for (const document of options.documents || []) {
        const attrs = ["extension", "name", "icon", "type"].filter((name) => document[name]).map((name) => [name, document[name]]);

        meta.push(`        <document${writeAttributes(attrs)}/>`);
    }

    const assets = scripts
        /* nidium runs modules: what is for the browsers that don't is left out */
        .filter((script) => attr(script, "nomodule") === null)
        .map((script) => `        ${writeScript(script)}`);

    const layout = styles.map((style) => writeNode(style)).join("\n        ");
    const content = body.children.map(writeNode).join("").trim();

    return [
        "<!-- Made by @nidium/vite-plugin from the HTML page Vite built -->",
        "<application>",
        "    <meta>",
        ...meta,
        "    </meta>",
        "    <assets>",
        ...assets,
        "    </assets>",
        `    <layout${writeAttributes(body.attrs || [])}>`,
        ...(layout ? [`        ${layout}`] : []),
        ...(content ? [`        ${content}`] : []),
        "    </layout>",
        "</application>",
        ""
    ].join("\n");
}
