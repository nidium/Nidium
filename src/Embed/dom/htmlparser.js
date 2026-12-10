/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The HTML parser (https://html.spec.whatwg.org/multipage/parsing.html) :
    a tokenizer and the tree construction of the standard, with its insertion
    modes, the list of active formatting elements, the adoption agency, foster
    parenting and foreign content. What innerHTML and DOMParser use.

    Not done : scripts are never run by the parser, and there is no encoding
    to detect (the input is a string).
*/

const tree = require("./tree.js");

const {
    s_NodeType, s_Parent, s_First, s_Last, s_Prev, s_Data, s_Target, s_Local, s_NS, s_Attrs, s_CreateElement
} = tree.symbols;
const { TEXT_NODE, HTML_NS, SVG_NS, MATHML_NS, XML_NS, XMLNS_NS } = tree.constants;
const { insert, remove, createText, createFragment, createDoctype, createCharacterData, appendAttr } = tree.internals;

const XLINK_NS = "http://www.w3.org/1999/xlink";

/* {{{ Tokenizer */
/* What the tokenizer reads : the tree construction changes it after some start tags */
const DATA = 0;
const RCDATA = 1;
const RAWTEXT = 2;
const SCRIPT = 3;
const PLAINTEXT = 4;

/* What the numeric references of the C1 controls stand for */
const windows1252 = [
    0x20ac, 0, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017d, 0,
    0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0, 0x017e, 0x0178
];

let entities = null;

function isSpace(c) {
    return c == 0x20 || c == 0x0a || c == 0x09 || c == 0x0c || c == 0x0d;
}

function isAlpha(c) {
    return (c >= 0x61 && c <= 0x7a) || (c >= 0x41 && c <= 0x5a);
}

function isAlnum(c) {
    return (c >= 0x61 && c <= 0x7a) || (c >= 0x41 && c <= 0x5a) || (c >= 0x30 && c <= 0x39);
}

/* Lowercase for the letters of ASCII only, as HTML defines it */
function asciiLower(text) {
    return /[A-Z]/.test(text) ? text.replace(/[A-Z]+/g, (letters) => letters.toLowerCase()) : text;
}

function noNull(text) {
    return text.includes("\0") ? text.replace(/\0/g, "�") : text;
}

const endTagPatterns = new Map();

class Tokenizer {
    constructor(input, sink) {
        /* Newlines are normalized before anything is read */
        this.input = input.includes("\r") ? input.replace(/\r\n?/g, "\n") : input;
        this.pos = 0;
        this.state = DATA;
        /* The name of the end tag that ends RCDATA, RAWTEXT or a script */
        this.endTag = "";
        this.sink = sink;
    }

    run() {
        const length = this.input.length;

        while (this.pos < length) {
            switch (this.state) {
                case DATA:
                    this.data();
                    break;
                case PLAINTEXT:
                    this.sink.characters(noNull(this.input.substring(this.pos)));
                    this.pos = length;
                    break;
                default:
                    this.rawText();
                    break;
            }
        }

        this.sink.eof();
    }

    data() {
        const input = this.input;
        const length = input.length;
        const start = this.pos;
        let pos = start;
        let c = 0;

        for (; pos < length; pos++) {
            c = input.charCodeAt(pos);

            if (c == 0x3c || c == 0x26) {
                break;
            }
        }

        if (pos > start) {
            this.sink.characters(input.substring(start, pos));
        }

        this.pos = pos;

        if (pos >= length) {
            return;
        }

        if (c == 0x26) {
            this.pos++;

            const reference = this.reference(false);

            this.sink.characters(reference === null ? "&" : reference);

            return;
        }

        this.tagOpen();
    }

    /*
        A "&" was read : returns the characters of the reference that follows,
        or null if there is none (nothing is consumed then)
    */
    reference(inAttribute) {
        const input = this.input;
        const pos = this.pos;
        const c = input.charCodeAt(pos);

        if (c == 0x23) {
            let p = pos + 1;
            let hex = false;
            const x = input.charCodeAt(p);

            if (x == 0x78 || x == 0x58) {
                hex = true;
                p++;
            }

            const start = p;
            let value = 0;

            for (;; p++) {
                const d = input.charCodeAt(p);
                let digit;

                if (d >= 0x30 && d <= 0x39) {
                    digit = d - 0x30;
                } else if (hex && d >= 0x61 && d <= 0x66) {
                    digit = d - 0x57;
                } else if (hex && d >= 0x41 && d <= 0x46) {
                    digit = d - 0x37;
                } else {
                    break;
                }

                value = value * (hex ? 16 : 10) + digit;

                if (value > 0x10ffff) {
                    value = 0x110000;
                }
            }

            if (p == start) {
                return null;
            }

            if (input.charCodeAt(p) == 0x3b) {
                p++;
            }

            this.pos = p;

            if (value == 0 || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) {
                return "�";
            }

            if (value >= 0x80 && value <= 0x9f && windows1252[value - 0x80] != 0) {
                value = windows1252[value - 0x80];
            }

            return String.fromCodePoint(value);
        }

        if (!isAlnum(c)) {
            return null;
        }

        let end = pos;

        while (end - pos < 32 && isAlnum(input.charCodeAt(end))) {
            end++;
        }

        if (entities === null) {
            entities = require("./entities.js");
        }

        const run = input.substring(pos, end);

        if (input.charCodeAt(end) == 0x3b && Object.hasOwn(entities.names, run)) {
            this.pos = end + 1;

            return entities.names[run];
        }

        /* The longest of the names that can be written without their semicolon */
        for (let n = Math.min(run.length, 6); n > 1; n--) {
            const name = run.substring(0, n);

            if (entities.legacy.has(name)) {
                if (inAttribute) {
                    const next = input.charCodeAt(pos + n);

                    if (next == 0x3d || isAlnum(next)) {
                        return null;
                    }
                }

                this.pos = pos + n;

                return entities.names[name];
            }
        }

        return null;
    }

    /* The text between |start| and |end|, with its references replaced */
    decode(start, end, inAttribute) {
        const input = this.input;
        let text = input.substring(start, end);

        if (text.includes("&")) {
            const saved = this.pos;
            let decoded = "";
            let from = start;

            for (;;) {
                const amp = input.indexOf("&", from);

                if (amp == -1 || amp >= end) {
                    break;
                }

                this.pos = amp + 1;

                const reference = this.reference(inAttribute);

                if (reference === null) {
                    decoded += input.substring(from, amp + 1);
                    from = amp + 1;
                } else {
                    decoded += input.substring(from, amp) + reference;
                    from = this.pos;
                }
            }

            text = decoded + input.substring(from, end);
            this.pos = saved;
        }

        return noNull(text);
    }

    /* At a "<" of the data */
    tagOpen() {
        const input = this.input;
        const pos = this.pos;
        const c = input.charCodeAt(pos + 1);

        if (isAlpha(c)) {
            this.pos = pos + 1;
            this.tag(false);
        } else if (c == 0x2f) {
            const d = input.charCodeAt(pos + 2);

            if (isAlpha(d)) {
                this.pos = pos + 2;
                this.tag(true);
            } else if (d == 0x3e) {
                /* "</>" is nothing */
                this.pos = pos + 3;
            } else if (pos + 2 >= input.length) {
                this.sink.characters("</");
                this.pos = input.length;
            } else {
                this.pos = pos + 2;
                this.bogusComment();
            }
        } else if (c == 0x21) {
            this.pos = pos + 2;
            this.markupDeclaration();
        } else if (c == 0x3f) {
            this.pos = pos + 1;
            this.instruction();
        } else {
            this.sink.characters("<");
            this.pos = pos + 1;
        }
    }

    /*
        At the "?" of "<?target data?>" : a processing instruction when the
        target is a name made of ASCII letters, digits, "_" and "-" that
        doesn't start as "xml", a comment otherwise (what it always was)
    */
    instruction() {
        const input = this.input;
        const length = input.length;
        let pos = this.pos + 1;
        let c = input.charCodeAt(pos);

        if (pos >= length) {
            /* "<?" at the end is nothing */
            this.pos = length;
            return;
        }

        if (!isAlpha(c) && c != 0x5f) {
            this.bogusComment();
            return;
        }

        const start = pos;

        while (pos < length && (isAlnum(c = input.charCodeAt(pos)) || c == 0x5f || c == 0x2d)) {
            pos++;
        }

        if (pos >= length) {
            this.pos = length;
            return;
        }

        const target = input.substring(start, pos);

        if ((c != 0x3e && c != 0x3f && !isSpace(c)) || target.substring(0, 3).toLowerCase() == "xml") {
            this.bogusComment();
            return;
        }

        while (pos < length && isSpace(input.charCodeAt(pos))) {
            pos++;
        }

        const end = input.indexOf(">", pos);

        if (end == -1) {
            /* The end of the input in a processing instruction drops it */
            this.pos = length;
            return;
        }

        this.pos = end + 1;
        this.sink.instruction(target, noNull(input.substring(pos, end > pos && input.charCodeAt(end - 1) == 0x3f
                                                                  ? end - 1 : end)));
    }

    /* What isn't a tag is a comment that ends at the first ">" */
    bogusComment() {
        const input = this.input;
        let end = input.indexOf(">", this.pos);

        if (end == -1) {
            end = input.length;
        }

        this.sink.comment(noNull(input.substring(this.pos, end)));
        this.pos = Math.min(end + 1, input.length);
    }

    /* After "<!" */
    markupDeclaration() {
        const input = this.input;
        const pos = this.pos;

        if (input.startsWith("--", pos)) {
            this.comment(pos + 2);
        } else if (input.substring(pos, pos + 7).toLowerCase() == "doctype") {
            this.doctype(pos + 7);
        } else if (input.startsWith("[CDATA[", pos) && this.sink.inForeign()) {
            let end = input.indexOf("]]>", pos + 7);

            if (end == -1) {
                end = input.length;
            }

            if (end > pos + 7) {
                this.sink.characters(input.substring(pos + 7, end));
            }

            this.pos = Math.min(end + 3, input.length);
        } else {
            this.bogusComment();
        }
    }

    comment(start) {
        const input = this.input;

        /* "<!-->" and "<!--->" are empty comments */
        if (input.charCodeAt(start) == 0x3e) {
            this.sink.comment("");
            this.pos = start + 1;
            return;
        }

        if (input.startsWith("->", start)) {
            this.sink.comment("");
            this.pos = start + 2;
            return;
        }

        for (let i = start;;) {
            i = input.indexOf("--", i);

            if (i == -1) {
                break;
            }

            const c = input.charCodeAt(i + 2);

            if (c == 0x3e || (c == 0x21 && input.charCodeAt(i + 3) == 0x3e)) {
                this.sink.comment(noNull(input.substring(start, i)));
                this.pos = i + (c == 0x3e ? 3 : 4);
                return;
            }

            i++;
        }

        /* The end of the input closes the comment, whose end was maybe started */
        let data = input.substring(start);

        if (data.endsWith("--!")) {
            data = data.substring(0, data.length - 3);
        } else if (data.endsWith("--")) {
            data = data.substring(0, data.length - 2);
        } else if (data.endsWith("-")) {
            data = data.substring(0, data.length - 1);
        }

        this.sink.comment(noNull(data));
        this.pos = input.length;
    }

    /* After "<!doctype" */
    doctype(start) {
        const input = this.input;
        const length = input.length;
        let pos = start;
        let name = null, publicId = null, systemId = null;
        let quirks = false;

        const skip = () => {
            while (pos < length && isSpace(input.charCodeAt(pos))) {
                pos++;
            }
        };

        /* A quoted identifier : a ">" before its end ends the doctype */
        const quoted = () => {
            const quote = input.charCodeAt(pos++);
            const from = pos;

            for (; pos < length; pos++) {
                const c = input.charCodeAt(pos);

                if (c == quote) {
                    return noNull(input.substring(from, pos++));
                }

                if (c == 0x3e) {
                    quirks = true;
                    return noNull(input.substring(from, pos));
                }
            }

            quirks = true;

            return noNull(input.substring(from, pos));
        };

        const isQuote = () => input.charCodeAt(pos) == 0x22 || input.charCodeAt(pos) == 0x27;

        skip();

        if (pos < length && input.charCodeAt(pos) != 0x3e) {
            const from = pos;

            while (pos < length && !isSpace(input.charCodeAt(pos)) && input.charCodeAt(pos) != 0x3e) {
                pos++;
            }

            name = asciiLower(noNull(input.substring(from, pos)));
            skip();

            if (pos < length && input.charCodeAt(pos) != 0x3e) {
                const keyword = input.substring(pos, pos + 6).toLowerCase();

                if (keyword == "public") {
                    pos += 6;
                    skip();

                    if (isQuote()) {
                        publicId = quoted();

                        if (!quirks) {
                            skip();

                            if (isQuote()) {
                                systemId = quoted();
                            } else if (pos < length && input.charCodeAt(pos) != 0x3e) {
                                quirks = true;
                            }
                        }
                    } else {
                        quirks = true;
                    }
                } else if (keyword == "system") {
                    pos += 6;
                    skip();

                    if (isQuote()) {
                        systemId = quoted();
                    } else {
                        quirks = true;
                    }
                } else {
                    quirks = true;
                }
            }
        } else {
            quirks = true;
        }

        if (pos >= length) {
            quirks = true;
        }

        /* What is left up to the ">" is ignored */
        const end = input.indexOf(">", pos);

        this.pos = end == -1 ? length : end + 1;
        this.sink.doctype(name, publicId, systemId, quirks);
    }

    /* At the first letter of the name of a tag. A tag the input ends in is dropped. */
    tag(isEnd) {
        const input = this.input;
        const length = input.length;
        let pos = this.pos;
        let start = pos;
        let c = 0;

        for (;; pos++) {
            if (pos >= length) {
                this.pos = length;
                return;
            }

            c = input.charCodeAt(pos);

            if (c == 0x3e || c == 0x2f || isSpace(c)) {
                break;
            }
        }

        const name = asciiLower(noNull(input.substring(start, pos)));
        let attrs = null;
        let selfClosing = false;

        for (;;) {
            while (isSpace(c = input.charCodeAt(pos))) {
                pos++;
            }

            if (pos >= length) {
                this.pos = length;
                return;
            }

            if (c == 0x3e) {
                pos++;
                break;
            }

            if (c == 0x2f) {
                if (input.charCodeAt(pos + 1) == 0x3e) {
                    selfClosing = true;
                    pos += 2;
                    break;
                }

                pos++;
                continue;
            }

            /* The name of an attribute : a "=" it starts with is a part of it */
            start = pos;

            if (c == 0x3d) {
                pos++;
            }

            for (; pos < length; pos++) {
                c = input.charCodeAt(pos);

                if (c == 0x3d || c == 0x3e || c == 0x2f || isSpace(c)) {
                    break;
                }
            }

            const attribute = asciiLower(noNull(input.substring(start, pos)));
            let value = "";

            while (isSpace(input.charCodeAt(pos))) {
                pos++;
            }

            if (input.charCodeAt(pos) == 0x3d) {
                pos++;

                while (isSpace(input.charCodeAt(pos))) {
                    pos++;
                }

                c = input.charCodeAt(pos);

                if (c == 0x22 || c == 0x27) {
                    const close = input.indexOf(c == 0x22 ? "\"" : "'", pos + 1);

                    if (close == -1) {
                        this.pos = length;
                        return;
                    }

                    value = this.decode(pos + 1, close, true);
                    pos = close + 1;
                } else if (c != 0x3e) {
                    start = pos;

                    for (; pos < length; pos++) {
                        c = input.charCodeAt(pos);

                        if (c == 0x3e || isSpace(c)) {
                            break;
                        }
                    }

                    value = this.decode(start, pos, true);
                }
            }

            if (!isEnd) {
                /* The first attribute of a name is the one that is kept */
                if (attrs === null) {
                    attrs = [{ name: attribute, value }];
                } else {
                    let found = false;

                    for (let i = 0; i < attrs.length; i++) {
                        if (attrs[i].name === attribute) {
                            found = true;
                            break;
                        }
                    }

                    if (!found) {
                        attrs.push({ name: attribute, value });
                    }
                }
            }
        }

        this.pos = pos;

        if (isEnd) {
            this.sink.endTag(name);
        } else {
            this.sink.startTag(name, attrs, selfClosing);
        }
    }

    /* The content of <title>, <style>, <script>... : text up to their end tag */
    rawText() {
        const input = this.input;
        const start = this.pos;
        let end;

        if (this.state == SCRIPT) {
            end = this.scriptEnd(start);
        } else {
            let pattern = endTagPatterns.get(this.endTag);

            if (pattern === undefined) {
                pattern = new RegExp("</" + this.endTag + "(?=[\\t\\n\\f />])", "gi");
                endTagPatterns.set(this.endTag, pattern);
            }

            pattern.lastIndex = start;

            const match = pattern.exec(input);

            end = match === null ? -1 : match.index;
        }

        const stop = end == -1 ? input.length : end;

        if (stop > start) {
            this.sink.characters(this.state == RCDATA ? this.decode(start, stop, false)
                                                      : noNull(input.substring(start, stop)));
        }

        if (end == -1) {
            this.pos = input.length;
            return;
        }

        this.state = DATA;
        this.pos = end + 2;
        this.tag(true);
    }

    /*
        Where the "</script" that ends a script is : not the ones of a script
        written in a comment ("<!-- <script> </script> -->")
    */
    scriptEnd(from) {
        const input = this.input;
        const pattern = /<!--|-->|<\/?script(?=[\t\n\f \/>])/gi;
        let escaped = 0;
        let match;

        if (this.endTag !== "script") {
            /* The text of a <script> innerHTML is set on */
            return -1;
        }

        pattern.lastIndex = from;

        while ((match = pattern.exec(input)) !== null) {
            const text = match[0];

            if (text == "<!--") {
                if (escaped == 0) {
                    escaped = 1;
                }

                /* Its dashes can be the ones of "-->" */
                pattern.lastIndex = match.index + 2;
            } else if (text == "-->") {
                escaped = 0;
            } else if (text.charCodeAt(1) == 0x2f) {
                if (escaped == 2) {
                    escaped = 1;
                } else {
                    return match.index;
                }
            } else if (escaped == 1) {
                escaped = 2;
            }
        }

        return -1;
    }
}
/* }}} */

/* {{{ What the tree construction knows about the elements */
function words(text) {
    return new Set(text.trim().split(/\s+/));
}

const special = words(`
    address applet area article aside base basefont bgsound blockquote body br button caption center col colgroup dd
    details dir div dl dt embed fieldset figcaption figure footer form frame frameset h1 h2 h3 h4 h5 h6 head header
    hgroup hr html iframe img input keygen li link listing main marquee menu meta nav noembed noframes noscript object
    ol p param plaintext pre script search section select source style summary table tbody td template textarea tfoot
    th thead title tr track ul wbr xmp`);

const formattingNames = words("a b big code em font i nobr s small strike strong tt u");
const impliedEnd = words("dd dt li optgroup option p rb rp rt rtc");
const impliedEndThoroughly = words("caption colgroup dd dt li optgroup option p rb rp rt rtc tbody td tfoot th thead tr");
const headings = words("h1 h2 h3 h4 h5 h6");

const blocksStart = words(`
    address article aside blockquote center details dialog dir div dl fieldset figcaption figure footer header hgroup
    main menu nav ol p search section summary ul`);
const blocksEnd = words(`
    address article aside blockquote button center details dialog dir div dl fieldset figcaption figure footer header
    hgroup listing main menu nav ol pre search section select summary ul`);

const inHeadStart = words("base basefont bgsound link meta noframes script style template title");
const tableParts = words("caption col colgroup tbody td tfoot th thead tr");

/* What ends the look for an element "in scope" */
const scopeHTML = words("applet caption html table td th marquee object select template");
const scopeMathML = words("mi mo mn ms mtext annotation-xml");
const scopeSVG = words("foreignObject desc title");

/* A start tag of HTML in SVG or MathML : the content is HTML again */
const breakout = words(`
    b big blockquote body br center code dd div dl dt em embed h1 h2 h3 h4 h5 h6 head hr i img li listing menu meta
    nobr ol p pre ruby s small span strong strike sub sup table tt u ul var`);

function caseMap(text) {
    const map = new Map();

    for (const name of text.trim().split(/\s+/)) {
        map.set(name.toLowerCase(), name);
    }

    return map;
}

/* The names of SVG that have capitals : the tokenizer gives everything in lowercase */
const svgTags = caseMap(`
    altGlyph altGlyphDef altGlyphItem animateColor animateMotion animateTransform clipPath feBlend feColorMatrix
    feComponentTransfer feComposite feConvolveMatrix feDiffuseLighting feDisplacementMap feDistantLight feDropShadow
    feFlood feFuncA feFuncB feFuncG feFuncR feGaussianBlur feImage feMerge feMergeNode feMorphology feOffset
    fePointLight feSpecularLighting feSpotLight feTile feTurbulence foreignObject glyphRef linearGradient
    radialGradient textPath`);

const svgAttributes = caseMap(`
    attributeName attributeType baseFrequency baseProfile calcMode clipPathUnits diffuseConstant edgeMode filterUnits
    glyphRef gradientTransform gradientUnits kernelMatrix kernelUnitLength keyPoints keySplines keyTimes lengthAdjust
    limitingConeAngle markerHeight markerUnits markerWidth maskContentUnits maskUnits numOctaves pathLength
    patternContentUnits patternTransform patternUnits pointsAtX pointsAtY pointsAtZ preserveAlpha preserveAspectRatio
    primitiveUnits refX refY repeatCount repeatDur requiredExtensions requiredFeatures specularConstant
    specularExponent spreadMethod startOffset stdDeviation stitchTiles surfaceScale systemLanguage tableValues targetX
    targetY textLength viewBox viewTarget xChannelSelector yChannelSelector zoomAndPan`);

/* The attributes of foreign elements that have a namespace : name -> [prefix, local name, namespace] */
const foreignAttributes = new Map([
    ["xlink:actuate", ["xlink", "actuate", XLINK_NS]], ["xlink:arcrole", ["xlink", "arcrole", XLINK_NS]],
    ["xlink:href", ["xlink", "href", XLINK_NS]], ["xlink:role", ["xlink", "role", XLINK_NS]],
    ["xlink:show", ["xlink", "show", XLINK_NS]], ["xlink:title", ["xlink", "title", XLINK_NS]],
    ["xlink:type", ["xlink", "type", XLINK_NS]], ["xml:lang", ["xml", "lang", XML_NS]],
    ["xml:space", ["xml", "space", XML_NS]], ["xmlns", [null, "xmlns", XMLNS_NS]],
    ["xmlns:xlink", ["xmlns", "xlink", XMLNS_NS]]
]);

/* The public identifiers of the doctypes of the documents written for the browsers of the 90s */
const quirksPrefixes = [
    "+//silmaril//dtd html pro v0r11 19970101//", "-//as//dtd html 3.0 aswedit + extensions//",
    "-//advasoft ltd//dtd html 3.0 aswedit + extensions//", "-//ietf//dtd html 2.0 level 1//",
    "-//ietf//dtd html 2.0 level 2//", "-//ietf//dtd html 2.0 strict level 1//",
    "-//ietf//dtd html 2.0 strict level 2//", "-//ietf//dtd html 2.0 strict//", "-//ietf//dtd html 2.0//",
    "-//ietf//dtd html 2.1e//", "-//ietf//dtd html 3.0//", "-//ietf//dtd html 3.2 final//", "-//ietf//dtd html 3.2//",
    "-//ietf//dtd html 3//", "-//ietf//dtd html level 0//", "-//ietf//dtd html level 1//",
    "-//ietf//dtd html level 2//", "-//ietf//dtd html level 3//", "-//ietf//dtd html strict level 0//",
    "-//ietf//dtd html strict level 1//", "-//ietf//dtd html strict level 2//", "-//ietf//dtd html strict level 3//",
    "-//ietf//dtd html strict//", "-//ietf//dtd html//", "-//metrius//dtd metrius presentational//",
    "-//microsoft//dtd internet explorer 2.0 html strict//", "-//microsoft//dtd internet explorer 2.0 html//",
    "-//microsoft//dtd internet explorer 2.0 tables//", "-//microsoft//dtd internet explorer 3.0 html strict//",
    "-//microsoft//dtd internet explorer 3.0 html//", "-//microsoft//dtd internet explorer 3.0 tables//",
    "-//netscape comm. corp.//dtd html//", "-//netscape comm. corp.//dtd strict html//",
    "-//o'reilly and associates//dtd html 2.0//", "-//o'reilly and associates//dtd html extended 1.0//",
    "-//o'reilly and associates//dtd html extended relaxed 1.0//", "-//sq//dtd html 2.0 hotmetal + extensions//",
    "-//softquad software//dtd hotmetal pro 6.0::19990601::extensions to html 4.0//",
    "-//softquad//dtd hotmetal pro 4.0::19971010::extensions to html 4.0//", "-//spyglass//dtd html 2.0 extended//",
    "-//sun microsystems corp.//dtd hotjava html//", "-//sun microsystems corp.//dtd hotjava strict html//",
    "-//w3c//dtd html 3 1995-03-24//", "-//w3c//dtd html 3.2 draft//", "-//w3c//dtd html 3.2 final//",
    "-//w3c//dtd html 3.2//", "-//w3c//dtd html 3.2s draft//", "-//w3c//dtd html 4.0 frameset//",
    "-//w3c//dtd html 4.0 transitional//", "-//w3c//dtd html experimental 19960712//",
    "-//w3c//dtd html experimental 970421//", "-//w3c//dtd w3 html//", "-//w3o//dtd w3 html 3.0//",
    "-//webtechs//dtd mozilla html 2.0//", "-//webtechs//dtd mozilla html//"
];

function isQuirksDoctype(name, publicId, systemId, force) {
    if (force || name !== "html") {
        return true;
    }

    const pub = publicId === null ? null : publicId.toLowerCase();
    const sys = systemId === null ? null : systemId.toLowerCase();

    if (sys === "http://www.ibm.com/data/dtd/v11/ibmxhtml1-transitional.dtd") {
        return true;
    }

    if (pub === null) {
        return false;
    }

    if (pub === "-//w3o//dtd w3 html strict 3.0//en//" || pub === "-/w3c/dtd html 4.0 transitional/en"
        || pub === "html") {
        return true;
    }

    for (let i = 0; i < quirksPrefixes.length; i++) {
        if (pub.startsWith(quirksPrefixes[i])) {
            return true;
        }
    }

    return sys === null && (pub.startsWith("-//w3c//dtd html 4.01 frameset//")
                            || pub.startsWith("-//w3c//dtd html 4.01 transitional//"));
}

function isHTML(element, name) {
    return element[s_Local] === name && element[s_NS] === HTML_NS;
}

function isSpecial(element) {
    const ns = element[s_NS];
    const local = element[s_Local];

    return ns === HTML_NS ? special.has(local)
        : (ns === MATHML_NS ? scopeMathML.has(local) : (ns === SVG_NS && scopeSVG.has(local)));
}

function isMathMLTextIntegration(element) {
    if (element[s_NS] !== MATHML_NS) {
        return false;
    }

    const local = element[s_Local];

    return local === "mi" || local === "mo" || local === "mn" || local === "ms" || local === "mtext";
}

function isHTMLIntegration(element) {
    const ns = element[s_NS];
    const local = element[s_Local];

    if (ns === SVG_NS) {
        return local === "foreignObject" || local === "desc" || local === "title";
    }

    if (ns === MATHML_NS && local === "annotation-xml") {
        const attrs = element[s_Attrs];

        if (attrs !== null) {
            for (let i = 0; i < attrs.length; i++) {
                if (attrs[i].name === "encoding") {
                    const value = attrs[i].value.toLowerCase();

                    return value == "text/html" || value == "application/xhtml+xml";
                }
            }
        }
    }

    return false;
}

function attributeOf(attrs, name) {
    if (attrs !== null) {
        for (let i = 0; i < attrs.length; i++) {
            if (attrs[i].name === name) {
                return attrs[i].value;
            }
        }
    }

    return null;
}

/* How many of the first characters of |text| are spaces */
function leadingSpaces(text) {
    let i = 0;

    while (i < text.length && isSpace(text.charCodeAt(i))) {
        i++;
    }

    return i;
}
/* }}} */

/* {{{ Tree construction */
/* Tokens */
const CHARS = 1;
const COMMENT = 2;
const DOCTYPE = 3;
const START = 4;
const END = 5;
const EOF = 6;

/* Insertion modes */
const INITIAL = 0;
const BEFORE_HTML = 1;
const BEFORE_HEAD = 2;
const IN_HEAD = 3;
const IN_HEAD_NOSCRIPT = 4;
const AFTER_HEAD = 5;
const IN_BODY = 6;
const TEXT = 7;
const IN_TABLE = 8;
const IN_TABLE_TEXT = 9;
const IN_CAPTION = 10;
const IN_COLUMN_GROUP = 11;
const IN_TABLE_BODY = 12;
const IN_ROW = 13;
const IN_CELL = 14;
const IN_TEMPLATE = 15;
const AFTER_BODY = 16;
const IN_FRAMESET = 17;
const AFTER_FRAMESET = 18;
const AFTER_AFTER_BODY = 19;
const AFTER_AFTER_FRAMESET = 20;

class TreeBuilder {
    /*
        |doc| : the document the nodes are created in.
        |root| : what the nodes are added to, the document itself or, for a
        fragment, an <html> element that isn't kept.
        |context| : the element the fragment is parsed for.
    */
    constructor(doc, root, context, scripting) {
        this.doc = doc;
        this.root = root;
        this.context = context;
        this.scripting = scripting;
        this.tokenizer = null;

        this.open = [];
        this.current = null;
        /* Active formatting elements : { element, name, attrs }, or null for a marker */
        this.formatting = [];
        this.templateModes = [];
        /* What framesetOk becomes at the end of each open template */
        this.templateFrameset = [];
        this.mode = INITIAL;
        this.originalMode = INITIAL;
        this.head = null;
        this.form = null;
        this.framesetOk = true;
        this.foster = false;
        this.quirks = false;
        this.skipNewline = false;
        this.tableText = null;
        this.stopped = false;
    }

    /* {{{ Tokens, as the tokenizer gives them */
    characters(text) {
        if (this.skipNewline) {
            this.skipNewline = false;

            if (text.charCodeAt(0) == 0x0a) {
                if (text.length == 1) {
                    return;
                }

                text = text.substring(1);
            }
        }

        this.dispatch({ type: CHARS, name: "", attrs: null, selfClosing: false, data: text });
    }

    startTag(name, attrs, selfClosing) {
        this.skipNewline = false;
        this.dispatch({ type: START, name, attrs, selfClosing, data: "" });
    }

    endTag(name) {
        this.skipNewline = false;
        this.dispatch({ type: END, name, attrs: null, selfClosing: false, data: "" });
    }

    comment(data) {
        this.skipNewline = false;
        this.dispatch({ type: COMMENT, name: "", attrs: null, selfClosing: false, data });
    }

    /* A processing instruction goes where a comment would */
    instruction(target, data) {
        this.skipNewline = false;
        this.dispatch({ type: COMMENT, name: "", attrs: null, selfClosing: false, data, target });
    }

    doctype(name, publicId, systemId, quirks) {
        this.skipNewline = false;
        this.dispatch({ type: DOCTYPE, name, attrs: null, selfClosing: false, data: "", publicId, systemId, quirks });
    }

    eof() {
        this.dispatch({ type: EOF, name: "", attrs: null, selfClosing: false, data: "" });
    }

    inForeign() {
        const node = this.adjustedCurrent();

        return node !== null && node[s_NS] !== HTML_NS;
    }
    /* }}} */

    /* {{{ The stack of open elements */
    adjustedCurrent() {
        return this.context !== null && this.open.length == 1 ? this.context : this.current;
    }

    push(element) {
        this.open.push(element);
        this.current = element;
    }

    pop() {
        const open = this.open;
        const element = open.pop();

        this.current = open.length ? open[open.length - 1] : null;

        return element;
    }

    /* Pops up to an HTML element of this name, included */
    popUntil(name) {
        const open = this.open;

        while (open.length) {
            if (isHTML(open.pop(), name)) {
                break;
            }
        }

        this.current = open.length ? open[open.length - 1] : null;
    }

    popUntilElement(element) {
        const open = this.open;

        while (open.length) {
            if (open.pop() === element) {
                break;
            }
        }

        this.current = open.length ? open[open.length - 1] : null;
    }

    removeFromStack(element) {
        const open = this.open;
        const index = open.lastIndexOf(element);

        if (index != -1) {
            open.splice(index, 1);
            this.current = open.length ? open[open.length - 1] : null;
        }
    }

    /* Is what is parsed the content of a template : one that is open, or the one innerHTML is set on */
    inTemplateContent() {
        return this.templateModes.length > 0;
    }

    hasTemplate() {
        const open = this.open;

        for (let i = open.length - 1; i >= 0; i--) {
            if (isHTML(open[i], "template")) {
                return true;
            }
        }

        return false;
    }

    /*
        Is there an HTML element of this name in the stack, before an element
        that ends the look : |kind| is 0 for the scope, 1 for the scope of the
        list items, 2 for the one of the buttons
    */
    inScope(name, kind = 0) {
        const open = this.open;

        for (let i = open.length - 1; i >= 0; i--) {
            const node = open[i];
            const ns = node[s_NS];
            const local = node[s_Local];

            if (ns === HTML_NS) {
                if (local === name) {
                    return true;
                }

                if (scopeHTML.has(local) || (kind == 1 && (local === "ol" || local === "ul"))
                    || (kind == 2 && local === "button")) {
                    return false;
                }
            } else if (ns === MATHML_NS ? scopeMathML.has(local) : (ns === SVG_NS && scopeSVG.has(local))) {
                return false;
            }
        }

        return false;
    }

    inTableScope(name) {
        const open = this.open;

        for (let i = open.length - 1; i >= 0; i--) {
            const node = open[i];

            if (node[s_NS] === HTML_NS) {
                const local = node[s_Local];

                if (local === name) {
                    return true;
                }

                if (local === "html" || local === "table" || local === "template") {
                    return false;
                }
            }
        }

        return false;
    }

    inSelectScope(name) {
        const open = this.open;

        for (let i = open.length - 1; i >= 0; i--) {
            const node = open[i];

            if (node[s_NS] !== HTML_NS) {
                return false;
            }

            const local = node[s_Local];

            if (local === name) {
                return true;
            }

            if (local !== "optgroup" && local !== "option") {
                return false;
            }
        }

        return false;
    }

    inSelect() {
        return this.inScope("select") || (this.context !== null && isHTML(this.context, "select"));
    }

    generateImpliedEndTags(except = null) {
        let node = this.current;

        while (node !== null && node[s_NS] === HTML_NS && impliedEnd.has(node[s_Local]) && node[s_Local] !== except) {
            this.pop();
            node = this.current;
        }
    }

    generateAllImpliedEndTags() {
        let node = this.current;

        while (node !== null && node[s_NS] === HTML_NS && impliedEndThoroughly.has(node[s_Local])) {
            this.pop();
            node = this.current;
        }
    }

    closeP() {
        this.generateImpliedEndTags("p");
        this.popUntil("p");
    }

    /* Pops up to a table (0), a group of rows (1) or a row (2), which stays */
    clearToTableContext(kind) {
        for (;;) {
            const node = this.current;

            if (node[s_NS] === HTML_NS) {
                const local = node[s_Local];

                if (local === "html" || local === "template"
                    || (kind == 0 ? local === "table"
                        : (kind == 1 ? (local === "tbody" || local === "tfoot" || local === "thead") : local === "tr"))) {
                    return;
                }
            }

            this.pop();
        }
    }
    /* }}} */

    /* {{{ Creating and inserting nodes */
    createElement(name, ns, attrs) {
        const element = this.doc[s_CreateElement](name, ns, null);

        if (attrs !== null) {
            for (let i = 0; i < attrs.length; i++) {
                const attr = attrs[i];

                appendAttr(element, {
                    ns: attr.ns === undefined ? null : attr.ns, prefix: attr.prefix === undefined ? null : attr.prefix,
                    local: attr.local === undefined ? attr.name : attr.local, name: attr.name, value: attr.value,
                    owner: null, node: null
                });
            }
        }

        return element;
    }

    /*
        Where a node is inserted : in the current node (or |target|), unless
        it is a table whose content is being moved before it (what is written
        in a table and isn't a part of one)
    */
    place(target = null) {
        if (target === null) {
            target = this.current;
        }

        let parent = target;
        let before = null;

        if (this.foster && target[s_NS] === HTML_NS) {
            const local = target[s_Local];

            if (local === "table" || local === "tbody" || local === "tfoot" || local === "thead" || local === "tr") {
                const open = this.open;
                let template = -1, table = -1;

                for (let i = open.length - 1; i >= 0 && (template == -1 || table == -1); i--) {
                    if (template == -1 && isHTML(open[i], "template")) {
                        template = i;
                    } else if (table == -1 && isHTML(open[i], "table")) {
                        table = i;
                    }
                }

                if (template != -1 && (table == -1 || template > table)) {
                    parent = open[template];
                } else if (table == -1) {
                    parent = open[0];
                } else if (open[table][s_Parent] !== null) {
                    parent = open[table][s_Parent];
                    before = open[table];
                } else {
                    parent = open[table - 1];
                }
            }
        }

        if (before === null && isHTML(parent, "template")) {
            parent = parent.content;
        }

        return { parent, before };
    }

    insertNode(node, target = null) {
        const { parent, before } = this.place(target);

        insert(node, parent, before);
    }

    insertElement(name, attrs) {
        const element = this.createElement(name, HTML_NS, attrs);

        this.insertNode(element);
        this.push(element);

        return element;
    }

    insertForeign(token, ns) {
        let name = token.name;
        let attrs = token.attrs;

        if (ns === SVG_NS) {
            name = svgTags.get(name) || name;
        }

        if (attrs !== null) {
            for (let i = 0; i < attrs.length; i++) {
                const attr = attrs[i];
                const foreign = foreignAttributes.get(attr.name);

                if (foreign !== undefined) {
                    attr.prefix = foreign[0];
                    attr.local = foreign[1];
                    attr.ns = foreign[2];
                } else if (ns === SVG_NS) {
                    attr.name = svgAttributes.get(attr.name) || attr.name;
                } else if (attr.name === "definitionurl") {
                    attr.name = "definitionURL";
                }
            }
        }

        const element = this.createElement(name, ns, attrs);

        this.insertNode(element);
        this.push(element);

        return element;
    }

    insertText(data) {
        const { parent, before } = this.place();

        if (parent === this.doc && this.doc === this.root) {
            /* A document has no text */
            return;
        }

        const previous = before === null ? parent[s_Last] : before[s_Prev];

        if (previous !== null && previous[s_NodeType] === TEXT_NODE) {
            /* Nothing observes what the parser builds : the text only gets longer */
            previous[s_Data] += data;
        } else {
            insert(createText(this.doc, data), parent, before);
        }
    }

    insertComment(token, parent = null) {
        const comment = createCharacterData(token.target === undefined ? tree.Comment : tree.ProcessingInstruction,
                                            this.doc, token.data);

        if (token.target !== undefined) {
            comment[s_Target] = token.target;
        }

        if (parent !== null) {
            insert(comment, parent, null);
        } else {
            this.insertNode(comment);
        }
    }

    /* The attributes of |attrs| that |element| doesn't have */
    addMissingAttributes(element, attrs) {
        if (attrs === null) {
            return;
        }

        for (let i = 0; i < attrs.length; i++) {
            const existing = element[s_Attrs];
            let found = false;

            if (existing !== null) {
                for (let j = 0; j < existing.length; j++) {
                    if (existing[j].name === attrs[i].name) {
                        found = true;
                        break;
                    }
                }
            }

            if (!found) {
                appendAttr(element, { ns: null, prefix: null, local: attrs[i].name, name: attrs[i].name,
                                      value: attrs[i].value, owner: null, node: null });
            }
        }
    }
    /* }}} */

    /* {{{ Active formatting elements */
    pushFormatting(element, token) {
        const list = this.formatting;
        let same = 0;

        /* No more than three of the same element (same name, same attributes) since the last marker */
        for (let i = list.length - 1; i >= 0 && list[i] !== null; i--) {
            const entry = list[i];

            if (entry.name === token.name && sameAttributes(entry.attrs, token.attrs)) {
                same++;

                if (same == 3) {
                    list.splice(i, 1);
                    break;
                }
            }
        }

        list.push({ element, name: token.name, attrs: token.attrs });
    }

    clearFormattingToMarker() {
        const list = this.formatting;

        while (list.length) {
            if (list.pop() === null) {
                break;
            }
        }
    }

    formattingIndex(element) {
        const list = this.formatting;

        for (let i = list.length - 1; i >= 0; i--) {
            if (list[i] !== null && list[i].element === element) {
                return i;
            }
        }

        return -1;
    }

    /* Opens again the formatting elements that were closed by the end of another element */
    reconstructFormatting() {
        const list = this.formatting;
        const open = this.open;

        if (list.length == 0) {
            return;
        }

        let index = list.length - 1;
        let entry = list[index];

        if (entry === null || open.lastIndexOf(entry.element) != -1) {
            return;
        }

        while (index > 0) {
            entry = list[index - 1];

            if (entry === null || open.lastIndexOf(entry.element) != -1) {
                break;
            }

            index--;
        }

        for (; index < list.length; index++) {
            entry = list[index];
            entry.element = this.insertElement(entry.name, cloneAttributes(entry.attrs));
        }
    }

    /*
        The end tag of a formatting element that isn't the current node :
        "<b><p>one</b>two" gives a <b> around the <p> and another in it
    */
    adoptionAgency(token) {
        const subject = token.name;
        const list = this.formatting;
        const open = this.open;

        if (isHTML(this.current, subject) && this.formattingIndex(this.current) == -1) {
            this.pop();
            return;
        }

        for (let outer = 0; outer < 8; outer++) {
            let formattingIndex = -1;

            for (let i = list.length - 1; i >= 0 && list[i] !== null; i--) {
                if (list[i].name === subject) {
                    formattingIndex = i;
                    break;
                }
            }

            if (formattingIndex == -1) {
                this.anyOtherEndTag(token);
                return;
            }

            const formattingEntry = list[formattingIndex];
            const formattingElement = formattingEntry.element;
            const stackIndex = open.lastIndexOf(formattingElement);

            if (stackIndex == -1) {
                list.splice(formattingIndex, 1);
                return;
            }

            if (!this.inScope(subject)) {
                return;
            }

            /* The first special element that was opened in the formatting element */
            let furthestIndex = -1;

            for (let i = stackIndex + 1; i < open.length; i++) {
                if (isSpecial(open[i])) {
                    furthestIndex = i;
                    break;
                }
            }

            if (furthestIndex == -1) {
                this.popUntilElement(formattingElement);
                list.splice(formattingIndex, 1);
                return;
            }

            const furthestBlock = open[furthestIndex];
            const commonAncestor = open[stackIndex - 1];
            let bookmark = formattingIndex;
            let lastNode = furthestBlock;
            let nodeIndex = furthestIndex;

            for (let inner = 1;; inner++) {
                nodeIndex--;

                let node = open[nodeIndex];

                if (node === formattingElement) {
                    break;
                }

                let entryIndex = this.formattingIndex(node);

                if (inner > 3 && entryIndex != -1) {
                    list.splice(entryIndex, 1);

                    if (entryIndex < bookmark) {
                        bookmark--;
                    }

                    entryIndex = -1;
                }

                if (entryIndex == -1) {
                    open.splice(nodeIndex, 1);
                    continue;
                }

                /* A new element stands for this one, in the list and in the stack */
                const entry = list[entryIndex];
                const copy = this.createElement(entry.name, HTML_NS, cloneAttributes(entry.attrs));

                entry.element = copy;
                open[nodeIndex] = copy;
                node = copy;

                if (lastNode === furthestBlock) {
                    bookmark = entryIndex + 1;
                }

                insert(lastNode, node, null);
                lastNode = node;
            }

            /* lastNode goes where a child of the common ancestor would */
            {
                const { parent, before } = this.place(commonAncestor);

                insert(lastNode, parent, before);
            }

            const copy = this.createElement(formattingEntry.name, HTML_NS, cloneAttributes(formattingEntry.attrs));

            for (let child = furthestBlock[s_First]; child !== null; child = furthestBlock[s_First]) {
                insert(child, copy, null);
            }

            insert(copy, furthestBlock, null);

            /* In the list : at the bookmark, in place of the formatting element */
            const at = list.indexOf(formattingEntry);

            list.splice(at, 1);

            if (at < bookmark) {
                bookmark--;
            }

            list.splice(bookmark, 0, { element: copy, name: formattingEntry.name, attrs: formattingEntry.attrs });

            /* In the stack : just below the furthest block */
            open.splice(open.lastIndexOf(formattingElement), 1);
            open.splice(open.lastIndexOf(furthestBlock) + 1, 0, copy);
            this.current = open[open.length - 1];
        }
    }

    anyOtherEndTag(token) {
        const open = this.open;
        const name = token.name;

        for (let i = open.length - 1; i >= 0; i--) {
            const node = open[i];

            if (isHTML(node, name)) {
                this.generateImpliedEndTags(name);
                this.popUntilElement(node);
                return;
            }

            if (isSpecial(node)) {
                return;
            }
        }
    }
    /* }}} */

    resetInsertionMode() {
        const open = this.open;

        for (let i = open.length - 1; i >= 0; i--) {
            const last = i == 0;
            const node = last && this.context !== null ? this.context : open[i];

            if (node[s_NS] === HTML_NS) {
                switch (node[s_Local]) {
                    case "td":
                    case "th":
                        if (!last) {
                            this.mode = IN_CELL;
                            return;
                        }
                        break;
                    case "tr":
                        this.mode = IN_ROW;
                        return;
                    case "tbody":
                    case "thead":
                    case "tfoot":
                        this.mode = IN_TABLE_BODY;
                        return;
                    case "caption":
                        this.mode = IN_CAPTION;
                        return;
                    case "colgroup":
                        this.mode = IN_COLUMN_GROUP;
                        return;
                    case "table":
                        this.mode = IN_TABLE;
                        return;
                    case "template":
                        this.mode = this.templateModes[this.templateModes.length - 1];
                        return;
                    case "head":
                        if (!last) {
                            this.mode = IN_HEAD;
                            return;
                        }
                        break;
                    case "body":
                        this.mode = IN_BODY;
                        return;
                    case "frameset":
                        this.mode = IN_FRAMESET;
                        return;
                    case "html":
                        this.mode = this.head === null ? BEFORE_HEAD : AFTER_HEAD;
                        return;
                }
            }

            if (last) {
                this.mode = IN_BODY;
                return;
            }
        }
    }

    /* {{{ Dispatch */
    /* A token is for the insertion mode, unless the current node is an element of SVG or MathML */
    dispatch(token) {
        if (this.stopped) {
            return;
        }

        const node = this.adjustedCurrent();
        const type = token.type;

        if (node === null || node[s_NS] === HTML_NS || type == EOF
            || (isMathMLTextIntegration(node)
                && (type == CHARS || (type == START && token.name !== "mglyph" && token.name !== "malignmark")))
            || (type == START && token.name === "svg" && node[s_NS] === MATHML_NS && node[s_Local] === "annotation-xml")
            || ((type == START || type == CHARS) && isHTMLIntegration(node))) {
            this.handle(this.mode, token);
        } else {
            this.foreign(token);
        }
    }

    handle(mode, token) {
        switch (mode) {
            case INITIAL: return this.initial(token);
            case BEFORE_HTML: return this.beforeHtml(token);
            case BEFORE_HEAD: return this.beforeHead(token);
            case IN_HEAD: return this.inHead(token);
            case IN_HEAD_NOSCRIPT: return this.inHeadNoscript(token);
            case AFTER_HEAD: return this.afterHead(token);
            case IN_BODY: return this.inBody(token);
            case TEXT: return this.text(token);
            case IN_TABLE: return this.inTable(token);
            case IN_TABLE_TEXT: return this.inTableText(token);
            case IN_CAPTION: return this.inCaption(token);
            case IN_COLUMN_GROUP: return this.inColumnGroup(token);
            case IN_TABLE_BODY: return this.inTableBody(token);
            case IN_ROW: return this.inRow(token);
            case IN_CELL: return this.inCell(token);
            case IN_TEMPLATE: return this.inTemplate(token);
            case AFTER_BODY: return this.afterBody(token);
            case IN_FRAMESET: return this.inFrameset(token);
            case AFTER_FRAMESET: return this.afterFrameset(token);
            case AFTER_AFTER_BODY: return this.afterAfterBody(token);
            case AFTER_AFTER_FRAMESET: return this.afterAfterFrameset(token);
        }
    }

    /* The same token, for the mode that was just set */
    reprocess(token) {
        this.dispatch(token);
    }

    /*
        The spaces a token of characters starts with are given to |spaces|,
        and the token then only has what follows. Returns false if nothing does.
    */
    splitSpaces(token, spaces) {
        const count = leadingSpaces(token.data);

        if (count > 0) {
            if (spaces !== null) {
                spaces.call(this, token.data.substring(0, count));
            }

            if (count == token.data.length) {
                return false;
            }

            token.data = token.data.substring(count);
        }

        return true;
    }

    /* The content of an element that is text : the tokenizer reads up to its end tag */
    rawText(token, state) {
        this.insertElement(token.name, token.attrs);
        this.tokenizer.state = state;
        this.tokenizer.endTag = token.name;
        this.originalMode = this.mode;
        this.mode = TEXT;
    }
    /* }}} */

    /* {{{ Foreign content */
    foreign(token) {
        switch (token.type) {
            case CHARS: {
                this.insertText(noNull(token.data));

                if (this.framesetOk && /[^\t\n\f\r \0]/.test(token.data)) {
                    this.framesetOk = false;
                }

                return;
            }
            case COMMENT:
                this.insertComment(token);
                return;
            case DOCTYPE:
                return;
            case START: {
                const name = token.name;

                if (breakout.has(name)
                    || (name === "font" && (attributeOf(token.attrs, "color") !== null
                                            || attributeOf(token.attrs, "face") !== null
                                            || attributeOf(token.attrs, "size") !== null))) {
                    this.leaveForeign();
                    this.handle(this.mode, token);
                    return;
                }

                this.insertForeign(token, this.adjustedCurrent()[s_NS]);

                if (token.selfClosing) {
                    this.pop();
                }

                return;
            }
            case END: {
                const name = token.name;

                if (name === "br" || name === "p") {
                    this.leaveForeign();
                    this.handle(this.mode, token);
                    return;
                }

                const open = this.open;

                for (let i = open.length - 1; i > 0; i--) {
                    const node = open[i];

                    if (node[s_NS] === HTML_NS) {
                        this.handle(this.mode, token);
                        return;
                    }

                    if (asciiLower(node[s_Local]) === name) {
                        this.popUntilElement(node);
                        return;
                    }
                }

                return;
            }
        }
    }

    /* Pops the foreign elements, down to where HTML is expected */
    leaveForeign() {
        for (;;) {
            const node = this.current;

            if (node === null || node[s_NS] === HTML_NS || isMathMLTextIntegration(node) || isHTMLIntegration(node)) {
                return;
            }

            this.pop();
        }
    }
    /* }}} */

    /* {{{ Before the body */
    initial(token) {
        switch (token.type) {
            case CHARS:
                if (!this.splitSpaces(token, null)) {
                    return;
                }
                break;
            case COMMENT:
                this.insertComment(token, this.root);
                return;
            case DOCTYPE:
                insert(createDoctype(this.doc, token.name === null ? "" : token.name,
                                     token.publicId === null ? "" : token.publicId,
                                     token.systemId === null ? "" : token.systemId), this.root, null);
                this.quirks = isQuirksDoctype(token.name, token.publicId, token.systemId, token.quirks);
                this.mode = BEFORE_HTML;
                return;
        }

        this.quirks = true;
        this.mode = BEFORE_HTML;
        this.reprocess(token);
    }

    beforeHtml(token) {
        switch (token.type) {
            case DOCTYPE:
                return;
            case COMMENT:
                this.insertComment(token, this.root);
                return;
            case CHARS:
                if (!this.splitSpaces(token, null)) {
                    return;
                }
                break;
            case START:
                if (token.name === "html") {
                    const element = this.createElement("html", HTML_NS, token.attrs);

                    insert(element, this.root, null);
                    this.push(element);
                    this.mode = BEFORE_HEAD;

                    return;
                }
                break;
            case END:
                if (token.name !== "head" && token.name !== "body" && token.name !== "html" && token.name !== "br") {
                    return;
                }
                break;
        }

        const element = this.createElement("html", HTML_NS, null);

        insert(element, this.root, null);
        this.push(element);
        this.mode = BEFORE_HEAD;
        this.reprocess(token);
    }

    beforeHead(token) {
        switch (token.type) {
            case CHARS:
                if (!this.splitSpaces(token, null)) {
                    return;
                }
                break;
            case COMMENT:
                this.insertComment(token);
                return;
            case DOCTYPE:
                return;
            case START:
                if (token.name === "html") {
                    this.inBody(token);
                    return;
                }

                if (token.name === "head") {
                    this.head = this.insertElement("head", token.attrs);
                    this.mode = IN_HEAD;
                    return;
                }
                break;
            case END:
                if (token.name !== "head" && token.name !== "body" && token.name !== "html" && token.name !== "br") {
                    return;
                }
                break;
        }

        this.head = this.insertElement("head", null);
        this.mode = IN_HEAD;
        this.reprocess(token);
    }

    inHead(token) {
        switch (token.type) {
            case CHARS:
                if (!this.splitSpaces(token, this.insertText)) {
                    return;
                }
                break;
            case COMMENT:
                this.insertComment(token);
                return;
            case DOCTYPE:
                return;
            case START:
                switch (token.name) {
                    case "html":
                        this.inBody(token);
                        return;
                    case "base":
                    case "basefont":
                    case "bgsound":
                    case "link":
                    case "meta":
                        this.insertElement(token.name, token.attrs);
                        this.pop();
                        return;
                    case "title":
                        this.rawText(token, RCDATA);
                        return;
                    case "noscript":
                        if (this.scripting) {
                            this.rawText(token, RAWTEXT);
                        } else {
                            this.insertElement("noscript", token.attrs);
                            this.mode = IN_HEAD_NOSCRIPT;
                        }
                        return;
                    case "noframes":
                    case "style":
                        this.rawText(token, RAWTEXT);
                        return;
                    case "script":
                        this.rawText(token, SCRIPT);
                        return;
                    case "template":
                        /*
                            A template forbids a <frameset> later on, but one of the head :
                            what it contains doesn't count (the tests of html5lib expect so)
                        */
                        this.templateFrameset.push(isHTML(this.current, "head") ? this.framesetOk : false);
                        this.insertElement("template", token.attrs);
                        this.formatting.push(null);
                        this.framesetOk = false;
                        this.mode = IN_TEMPLATE;
                        this.templateModes.push(IN_TEMPLATE);
                        return;
                    case "head":
                        return;
                }
                break;
            case END:
                switch (token.name) {
                    case "head":
                        this.pop();
                        this.mode = AFTER_HEAD;
                        return;
                    case "body":
                    case "html":
                    case "br":
                        break;
                    case "template":
                        if (!this.hasTemplate()) {
                            return;
                        }

                        this.generateAllImpliedEndTags();
                        this.popUntil("template");
                        this.clearFormattingToMarker();
                        this.templateModes.pop();
                        this.framesetOk = this.templateFrameset.pop() === true;
                        this.resetInsertionMode();
                        return;
                    default:
                        return;
                }
                break;
        }

        this.pop();
        this.mode = AFTER_HEAD;
        this.reprocess(token);
    }

    inHeadNoscript(token) {
        switch (token.type) {
            case DOCTYPE:
                return;
            case CHARS:
                if (!this.splitSpaces(token, this.insertText)) {
                    return;
                }
                break;
            case COMMENT:
                this.inHead(token);
                return;
            case START:
                switch (token.name) {
                    case "html":
                        this.inBody(token);
                        return;
                    case "basefont":
                    case "bgsound":
                    case "link":
                    case "meta":
                    case "noframes":
                    case "style":
                        this.inHead(token);
                        return;
                    case "head":
                    case "noscript":
                        return;
                }
                break;
            case END:
                if (token.name === "noscript") {
                    this.pop();
                    this.mode = IN_HEAD;
                    return;
                }

                if (token.name !== "br") {
                    return;
                }
                break;
        }

        this.pop();
        this.mode = IN_HEAD;
        this.reprocess(token);
    }

    afterHead(token) {
        switch (token.type) {
            case CHARS:
                if (!this.splitSpaces(token, this.insertText)) {
                    return;
                }
                break;
            case COMMENT:
                this.insertComment(token);
                return;
            case DOCTYPE:
                return;
            case START:
                switch (token.name) {
                    case "html":
                        this.inBody(token);
                        return;
                    case "body":
                        this.insertElement("body", token.attrs);
                        this.framesetOk = false;
                        this.mode = IN_BODY;
                        return;
                    case "frameset":
                        this.insertElement("frameset", token.attrs);
                        this.mode = IN_FRAMESET;
                        return;
                    case "head":
                        return;
                    default:
                        if (inHeadStart.has(token.name)) {
                            /* What belongs to the head goes there, even after its end */
                            const head = this.head;

                            this.push(head);
                            this.inHead(token);
                            this.removeFromStack(head);

                            return;
                        }
                }
                break;
            case END:
                if (token.name === "template") {
                    this.inHead(token);
                    return;
                }

                if (token.name !== "body" && token.name !== "html" && token.name !== "br") {
                    return;
                }
                break;
        }

        this.insertElement("body", null);
        this.mode = IN_BODY;
        this.reprocess(token);
    }
    /* }}} */

    /* {{{ In the body */
    inBody(token) {
        switch (token.type) {
            case CHARS: {
                let data = token.data;

                if (data.includes("\0")) {
                    data = data.replace(/\0/g, "");

                    if (data === "") {
                        return;
                    }
                }

                this.reconstructFormatting();
                this.insertText(data);

                if (this.framesetOk && leadingSpaces(data) != data.length) {
                    this.framesetOk = false;
                }

                return;
            }
            case COMMENT:
                this.insertComment(token);
                return;
            case DOCTYPE:
                return;
            case START:
                this.inBodyStart(token);
                return;
            case END:
                this.inBodyEnd(token);
                return;
            case EOF:
                if (this.templateModes.length) {
                    this.inTemplate(token);
                } else {
                    this.stopped = true;
                }
                return;
        }
    }

    inBodyStart(token) {
        const name = token.name;
        const open = this.open;

        switch (name) {
            case "html":
                if (!this.hasTemplate()) {
                    this.addMissingAttributes(open[0], token.attrs);
                }
                return;
            case "base": case "basefont": case "bgsound": case "link": case "meta": case "noframes": case "script":
            case "style": case "template": case "title":
                this.inHead(token);
                return;
            case "body":
                if (open.length > 1 && isHTML(open[1], "body") && !this.hasTemplate()) {
                    this.framesetOk = false;
                    this.addMissingAttributes(open[1], token.attrs);
                }
                return;
            case "frameset":
                if (open.length > 1 && isHTML(open[1], "body") && this.framesetOk) {
                    if (open[1][s_Parent] !== null) {
                        remove(open[1], true);
                    }

                    open.length = 1;
                    this.current = open[0];
                    this.insertElement("frameset", token.attrs);
                    this.mode = IN_FRAMESET;
                }
                return;
            case "h1": case "h2": case "h3": case "h4": case "h5": case "h6":
                if (this.inScope("p", 2)) {
                    this.closeP();
                }

                if (this.current[s_NS] === HTML_NS && headings.has(this.current[s_Local])) {
                    this.pop();
                }

                this.insertElement(name, token.attrs);
                return;
            case "pre": case "listing":
                if (this.inScope("p", 2)) {
                    this.closeP();
                }

                this.insertElement(name, token.attrs);
                this.skipNewline = true;
                this.framesetOk = false;
                return;
            case "form":
                if (this.form !== null && !this.inTemplateContent()) {
                    return;
                }

                if (this.inScope("p", 2)) {
                    this.closeP();
                }

                if (this.inTemplateContent()) {
                    this.insertElement("form", token.attrs);
                } else {
                    this.form = this.insertElement("form", token.attrs);
                }
                return;
            case "li":
            case "dd":
            case "dt":
                this.framesetOk = false;

                for (let i = open.length - 1; i >= 0; i--) {
                    const node = open[i];

                    if (node[s_NS] === HTML_NS) {
                        const local = node[s_Local];

                        if (name === "li" ? local === "li" : (local === "dd" || local === "dt")) {
                            this.generateImpliedEndTags(local);
                            this.popUntil(local);
                            break;
                        }

                        if (special.has(local) && local !== "address" && local !== "div" && local !== "p") {
                            break;
                        }
                    } else if (isSpecial(node)) {
                        break;
                    }
                }

                if (this.inScope("p", 2)) {
                    this.closeP();
                }

                this.insertElement(name, token.attrs);
                return;
            case "plaintext":
                if (this.inScope("p", 2)) {
                    this.closeP();
                }

                this.insertElement(name, token.attrs);
                this.tokenizer.state = PLAINTEXT;
                return;
            case "button":
                if (this.inScope("button")) {
                    this.generateImpliedEndTags();
                    this.popUntil("button");
                }

                this.reconstructFormatting();
                this.insertElement(name, token.attrs);
                this.framesetOk = false;
                return;
            case "a": {
                const list = this.formatting;

                for (let i = list.length - 1; i >= 0 && list[i] !== null; i--) {
                    if (list[i].name === "a") {
                        const element = list[i].element;

                        this.adoptionAgency({ type: END, name: "a", attrs: null, selfClosing: false, data: "" });

                        const index = this.formattingIndex(element);

                        if (index != -1) {
                            list.splice(index, 1);
                        }

                        this.removeFromStack(element);
                        break;
                    }
                }

                this.reconstructFormatting();
                this.pushFormatting(this.insertElement(name, token.attrs), token);
                return;
            }
            case "b": case "big": case "code": case "em": case "font": case "i": case "s": case "small": case "strike":
            case "strong": case "tt": case "u":
                this.reconstructFormatting();
                this.pushFormatting(this.insertElement(name, token.attrs), token);
                return;
            case "nobr":
                this.reconstructFormatting();

                if (this.inScope("nobr")) {
                    this.adoptionAgency({ type: END, name: "nobr", attrs: null, selfClosing: false, data: "" });
                    this.reconstructFormatting();
                }

                this.pushFormatting(this.insertElement(name, token.attrs), token);
                return;
            case "applet": case "marquee": case "object":
                this.reconstructFormatting();
                this.insertElement(name, token.attrs);
                this.formatting.push(null);
                this.framesetOk = false;
                return;
            case "table":
                if (!this.quirks && this.inScope("p", 2)) {
                    this.closeP();
                }

                this.insertElement(name, token.attrs);
                this.framesetOk = false;
                this.mode = IN_TABLE;
                return;
            case "area": case "br": case "embed": case "img": case "keygen": case "wbr":
                this.reconstructFormatting();
                this.insertElement(name, token.attrs);
                this.pop();
                this.framesetOk = false;
                return;
            case "input": {
                if (this.context !== null && isHTML(this.context, "select")) {
                    return;
                }

                if (this.inScope("select")) {
                    this.popUntil("select");
                }

                this.reconstructFormatting();
                this.insertElement(name, token.attrs);
                this.pop();

                const type = attributeOf(token.attrs, "type");

                if (type === null || type.toLowerCase() != "hidden") {
                    this.framesetOk = false;
                }

                return;
            }
            case "param": case "source": case "track":
                this.insertElement(name, token.attrs);
                this.pop();
                return;
            case "hr":
                if (this.inScope("p", 2)) {
                    this.closeP();
                }

                if (this.inSelect()) {
                    this.generateImpliedEndTags();
                }

                this.insertElement(name, token.attrs);
                this.pop();
                this.framesetOk = false;
                return;
            case "image":
                /* "Don't ask." */
                token.name = "img";
                this.inBodyStart(token);
                return;
            case "textarea":
                this.insertElement(name, token.attrs);
                this.skipNewline = true;
                this.tokenizer.state = RCDATA;
                this.tokenizer.endTag = name;
                this.originalMode = this.mode;
                this.framesetOk = false;
                this.mode = TEXT;
                return;
            case "xmp":
                if (this.inScope("p", 2)) {
                    this.closeP();
                }

                this.reconstructFormatting();
                this.framesetOk = false;
                this.rawText(token, RAWTEXT);
                return;
            case "iframe":
                this.framesetOk = false;
                this.rawText(token, RAWTEXT);
                return;
            case "noembed":
                this.rawText(token, RAWTEXT);
                return;
            case "noscript":
                if (this.scripting) {
                    this.rawText(token, RAWTEXT);
                    return;
                }
                break;
            case "select":
                /* A select in a select ends the first one */
                if (this.context !== null && isHTML(this.context, "select")) {
                    return;
                }

                if (this.inScope("select")) {
                    this.popUntil("select");
                    return;
                }

                this.reconstructFormatting();
                this.insertElement(name, token.attrs);
                this.framesetOk = false;
                return;
            case "optgroup": case "option":
                if (this.inSelect()) {
                    this.generateImpliedEndTags(name === "option" ? "optgroup" : null);
                } else if (isHTML(this.current, "option")) {
                    this.pop();
                }

                this.reconstructFormatting();
                this.insertElement(name, token.attrs);
                return;
            case "rb": case "rtc":
                if (this.inScope("ruby")) {
                    this.generateImpliedEndTags();
                }

                this.insertElement(name, token.attrs);
                return;
            case "rp": case "rt":
                if (this.inScope("ruby")) {
                    this.generateImpliedEndTags("rtc");
                }

                this.insertElement(name, token.attrs);
                return;
            case "math":
            case "svg":
                this.reconstructFormatting();
                this.insertForeign(token, name === "svg" ? SVG_NS : MATHML_NS);

                if (token.selfClosing) {
                    this.pop();
                }
                return;
            case "caption": case "col": case "colgroup": case "frame": case "head": case "tbody": case "td":
            case "tfoot": case "th": case "thead": case "tr":
                return;
        }

        if (blocksStart.has(name)) {
            if (this.inScope("p", 2)) {
                this.closeP();
            }

            this.insertElement(name, token.attrs);
            return;
        }

        this.reconstructFormatting();
        this.insertElement(name, token.attrs);
    }

    inBodyEnd(token) {
        const name = token.name;

        switch (name) {
            case "template":
                this.inHead(token);
                return;
            case "body":
                if (this.inScope("body")) {
                    this.mode = AFTER_BODY;
                }
                return;
            case "html":
                if (this.inScope("body")) {
                    this.mode = AFTER_BODY;
                    this.reprocess(token);
                }
                return;
            case "form":
                if (!this.inTemplateContent()) {
                    const node = this.form;

                    this.form = null;

                    if (node === null || !this.inScope("form")) {
                        return;
                    }

                    this.generateImpliedEndTags();
                    this.removeFromStack(node);
                } else if (this.inScope("form")) {
                    this.generateImpliedEndTags();
                    this.popUntil("form");
                }
                return;
            case "p":
                if (!this.inScope("p", 2)) {
                    this.insertElement("p", null);
                }

                this.closeP();
                return;
            case "li":
                if (this.inScope("li", 1)) {
                    this.generateImpliedEndTags("li");
                    this.popUntil("li");
                }
                return;
            case "dd": case "dt":
                if (this.inScope(name)) {
                    this.generateImpliedEndTags(name);
                    this.popUntil(name);
                }
                return;
            case "h1": case "h2": case "h3": case "h4": case "h5": case "h6":
                if (this.inScope("h1") || this.inScope("h2") || this.inScope("h3") || this.inScope("h4")
                    || this.inScope("h5") || this.inScope("h6")) {
                    this.generateImpliedEndTags();

                    const open = this.open;

                    while (open.length) {
                        const node = open.pop();

                        if (node[s_NS] === HTML_NS && headings.has(node[s_Local])) {
                            break;
                        }
                    }

                    this.current = open.length ? open[open.length - 1] : null;
                }
                return;
            case "a": case "b": case "big": case "code": case "em": case "font": case "i": case "nobr": case "s":
            case "small": case "strike": case "strong": case "tt": case "u":
                this.adoptionAgency(token);
                return;
            case "applet": case "marquee": case "object":
                if (this.inScope(name)) {
                    this.generateImpliedEndTags();
                    this.popUntil(name);
                    this.clearFormattingToMarker();
                }
                return;
            case "br":
                this.inBodyStart({ type: START, name: "br", attrs: null, selfClosing: false, data: "" });
                return;
        }

        if (blocksEnd.has(name)) {
            if (this.inScope(name)) {
                this.generateImpliedEndTags();
                this.popUntil(name);
            }

            return;
        }

        this.anyOtherEndTag(token);
    }

    text(token) {
        switch (token.type) {
            case CHARS:
                this.insertText(token.data);
                return;
            case EOF:
                this.pop();
                this.mode = this.originalMode;
                this.reprocess(token);
                return;
            case END:
                this.pop();
                this.mode = this.originalMode;
                return;
        }
    }
    /* }}} */

    /* {{{ Tables */
    inTable(token) {
        const name = token.name;

        switch (token.type) {
            case CHARS: {
                const node = this.current;

                if (node[s_NS] === HTML_NS) {
                    const local = node[s_Local];

                    if (local === "table" || local === "tbody" || local === "template" || local === "tfoot"
                        || local === "thead" || local === "tr") {
                        this.tableText = [];
                        this.originalMode = this.mode;
                        this.mode = IN_TABLE_TEXT;
                        this.reprocess(token);

                        return;
                    }
                }
                break;
            }
            case COMMENT:
                this.insertComment(token);
                return;
            case DOCTYPE:
                return;
            case START:
                switch (name) {
                    case "caption":
                        this.clearToTableContext(0);
                        this.formatting.push(null);
                        this.insertElement(name, token.attrs);
                        this.mode = IN_CAPTION;
                        return;
                    case "colgroup":
                        this.clearToTableContext(0);
                        this.insertElement(name, token.attrs);
                        this.mode = IN_COLUMN_GROUP;
                        return;
                    case "col":
                        this.clearToTableContext(0);
                        this.insertElement("colgroup", null);
                        this.mode = IN_COLUMN_GROUP;
                        this.reprocess(token);
                        return;
                    case "tbody": case "tfoot": case "thead":
                        this.clearToTableContext(0);
                        this.insertElement(name, token.attrs);
                        this.mode = IN_TABLE_BODY;
                        return;
                    case "td": case "th": case "tr":
                        this.clearToTableContext(0);
                        this.insertElement("tbody", null);
                        this.mode = IN_TABLE_BODY;
                        this.reprocess(token);
                        return;
                    case "table":
                        if (this.inTableScope("table")) {
                            this.popUntil("table");
                            this.resetInsertionMode();
                            this.reprocess(token);
                        }
                        return;
                    case "style": case "script": case "template":
                        this.inHead(token);
                        return;
                    case "input": {
                        const type = attributeOf(token.attrs, "type");

                        if (type !== null && type.toLowerCase() == "hidden") {
                            this.insertElement(name, token.attrs);
                            this.pop();
                            return;
                        }
                        break;
                    }
                    case "form":
                        if (this.inTemplateContent()) {
                            this.insertElement(name, token.attrs);
                            this.pop();
                        } else if (this.form === null) {
                            this.form = this.insertElement(name, token.attrs);
                            this.pop();
                        }
                        return;
                }
                break;
            case END:
                switch (name) {
                    case "table":
                        if (this.inTableScope("table")) {
                            this.popUntil("table");
                            this.resetInsertionMode();
                        }
                        return;
                    case "body": case "caption": case "col": case "colgroup": case "html": case "tbody": case "td":
                    case "tfoot": case "th": case "thead": case "tr":
                        return;
                    case "template":
                        this.inHead(token);
                        return;
                }
                break;
            case EOF:
                this.inBody(token);
                return;
        }

        /* What isn't a part of a table is moved before it */
        this.foster = true;
        this.inBody(token);
        this.foster = false;
    }

    inTableText(token) {
        if (token.type == CHARS) {
            const data = token.data.includes("\0") ? token.data.replace(/\0/g, "") : token.data;

            if (data !== "") {
                this.tableText.push(data);
            }

            return;
        }

        const data = this.tableText.join("");

        this.tableText = null;

        if (data !== "") {
            if (leadingSpaces(data) == data.length) {
                this.insertText(data);
            } else {
                this.foster = true;
                this.inBody({ type: CHARS, name: "", attrs: null, selfClosing: false, data });
                this.foster = false;
            }
        }

        this.mode = this.originalMode;
        this.reprocess(token);
    }

    /* Returns false if there is no caption to end */
    endCaption() {
        if (!this.inTableScope("caption")) {
            return false;
        }

        this.generateImpliedEndTags();
        this.popUntil("caption");
        this.clearFormattingToMarker();
        this.mode = IN_TABLE;

        return true;
    }

    inCaption(token) {
        const name = token.name;

        if (token.type == END) {
            switch (name) {
                case "caption":
                    this.endCaption();
                    return;
                case "table":
                    if (this.endCaption()) {
                        this.reprocess(token);
                    }
                    return;
                case "body": case "col": case "colgroup": case "html": case "tbody": case "td": case "tfoot": case "th":
                case "thead": case "tr":
                    return;
            }
        } else if (token.type == START && tableParts.has(name)) {
            if (this.endCaption()) {
                this.reprocess(token);
            }

            return;
        }

        this.inBody(token);
    }

    inColumnGroup(token) {
        const name = token.name;

        switch (token.type) {
            case CHARS:
                if (!this.splitSpaces(token, this.insertText)) {
                    return;
                }
                break;
            case COMMENT:
                this.insertComment(token);
                return;
            case DOCTYPE:
                return;
            case START:
                switch (name) {
                    case "html":
                        this.inBody(token);
                        return;
                    case "col":
                        this.insertElement(name, token.attrs);
                        this.pop();
                        return;
                    case "template":
                        this.inHead(token);
                        return;
                }
                break;
            case END:
                switch (name) {
                    case "colgroup":
                        if (isHTML(this.current, "colgroup")) {
                            this.pop();
                            this.mode = IN_TABLE;
                        }
                        return;
                    case "col":
                        return;
                    case "template":
                        this.inHead(token);
                        return;
                }
                break;
            case EOF:
                this.inBody(token);
                return;
        }

        if (isHTML(this.current, "colgroup")) {
            this.pop();
            this.mode = IN_TABLE;
            this.reprocess(token);
        }
    }

    inTableBody(token) {
        const name = token.name;

        if (token.type == START) {
            switch (name) {
                case "tr":
                    this.clearToTableContext(1);
                    this.insertElement(name, token.attrs);
                    this.mode = IN_ROW;
                    return;
                case "th": case "td":
                    this.clearToTableContext(1);
                    this.insertElement("tr", null);
                    this.mode = IN_ROW;
                    this.reprocess(token);
                    return;
                case "caption": case "col": case "colgroup": case "tbody": case "tfoot": case "thead":
                    if (this.inTableScope("tbody") || this.inTableScope("thead") || this.inTableScope("tfoot")) {
                        this.clearToTableContext(1);
                        this.pop();
                        this.mode = IN_TABLE;
                        this.reprocess(token);
                    }
                    return;
            }
        } else if (token.type == END) {
            switch (name) {
                case "tbody": case "tfoot": case "thead":
                    if (this.inTableScope(name)) {
                        this.clearToTableContext(1);
                        this.pop();
                        this.mode = IN_TABLE;
                    }
                    return;
                case "table":
                    if (this.inTableScope("tbody") || this.inTableScope("thead") || this.inTableScope("tfoot")) {
                        this.clearToTableContext(1);
                        this.pop();
                        this.mode = IN_TABLE;
                        this.reprocess(token);
                    }
                    return;
                case "body": case "caption": case "col": case "colgroup": case "html": case "td": case "th": case "tr":
                    return;
            }
        }

        this.inTable(token);
    }

    /* Returns false if there is no row to end */
    endRow() {
        if (!this.inTableScope("tr")) {
            return false;
        }

        this.clearToTableContext(2);
        this.pop();
        this.mode = IN_TABLE_BODY;

        return true;
    }

    inRow(token) {
        const name = token.name;

        if (token.type == START) {
            switch (name) {
                case "th": case "td":
                    this.clearToTableContext(2);
                    this.insertElement(name, token.attrs);
                    this.mode = IN_CELL;
                    this.formatting.push(null);
                    return;
                case "caption": case "col": case "colgroup": case "tbody": case "tfoot": case "thead": case "tr":
                    if (this.endRow()) {
                        this.reprocess(token);
                    }
                    return;
            }
        } else if (token.type == END) {
            switch (name) {
                case "tr":
                    this.endRow();
                    return;
                case "table":
                    if (this.endRow()) {
                        this.reprocess(token);
                    }
                    return;
                case "tbody": case "tfoot": case "thead":
                    if (this.inTableScope(name) && this.endRow()) {
                        this.reprocess(token);
                    }
                    return;
                case "body": case "caption": case "col": case "colgroup": case "html": case "td": case "th":
                    return;
            }
        }

        this.inTable(token);
    }

    closeCell() {
        this.generateImpliedEndTags();

        const open = this.open;

        while (open.length) {
            const node = open.pop();

            if (isHTML(node, "td") || isHTML(node, "th")) {
                break;
            }
        }

        this.current = open.length ? open[open.length - 1] : null;
        this.clearFormattingToMarker();
        this.mode = IN_ROW;
    }

    inCell(token) {
        const name = token.name;

        if (token.type == END) {
            switch (name) {
                case "td": case "th":
                    if (this.inTableScope(name)) {
                        this.generateImpliedEndTags();
                        this.popUntil(name);
                        this.clearFormattingToMarker();
                        this.mode = IN_ROW;
                    }
                    return;
                case "body": case "caption": case "col": case "colgroup": case "html":
                    return;
                case "table": case "tbody": case "tfoot": case "thead": case "tr":
                    if (this.inTableScope(name)) {
                        this.closeCell();
                        this.reprocess(token);
                    }
                    return;
            }
        } else if (token.type == START && tableParts.has(name)) {
            if (this.inTableScope("td") || this.inTableScope("th")) {
                this.closeCell();
                this.reprocess(token);
            }

            return;
        }

        this.inBody(token);
    }
    /* }}} */

    /* {{{ Templates */
    inTemplate(token) {
        const name = token.name;

        switch (token.type) {
            case CHARS:
            case COMMENT:
            case DOCTYPE:
                this.inBody(token);
                return;
            case START: {
                if (inHeadStart.has(name)) {
                    this.inHead(token);
                    return;
                }

                let mode = IN_BODY;

                switch (name) {
                    case "caption": case "colgroup": case "tbody": case "tfoot": case "thead":
                        mode = IN_TABLE;
                        break;
                    case "col":
                        mode = IN_COLUMN_GROUP;
                        break;
                    case "tr":
                        mode = IN_TABLE_BODY;
                        break;
                    case "td": case "th":
                        mode = IN_ROW;
                        break;
                }

                this.templateModes[this.templateModes.length - 1] = mode;
                this.mode = mode;
                this.reprocess(token);

                return;
            }
            case END:
                if (name === "template") {
                    this.inHead(token);
                }
                return;
            case EOF:
                if (!this.hasTemplate()) {
                    this.stopped = true;
                    return;
                }

                this.popUntil("template");
                this.clearFormattingToMarker();
                this.templateModes.pop();
                this.framesetOk = this.templateFrameset.pop() === true;
                this.resetInsertionMode();
                this.reprocess(token);
                return;
        }
    }
    /* }}} */

    /* {{{ After the body */
    afterBody(token) {
        switch (token.type) {
            case CHARS:
                if (!this.splitSpaces(token, (spaces) => this.inBody({ type: CHARS, name: "", attrs: null,
                                                                        selfClosing: false, data: spaces }))) {
                    return;
                }
                break;
            case COMMENT:
                this.insertComment(token, this.open[0]);
                return;
            case DOCTYPE:
                return;
            case START:
                if (token.name === "html") {
                    this.inBody(token);
                    return;
                }
                break;
            case END:
                if (token.name === "html") {
                    if (this.context === null) {
                        this.mode = AFTER_AFTER_BODY;
                    }

                    return;
                }
                break;
            case EOF:
                this.stopped = true;
                return;
        }

        this.mode = IN_BODY;
        this.reprocess(token);
    }

    inFrameset(token) {
        switch (token.type) {
            case CHARS:
                this.splitAllSpaces(token);
                return;
            case COMMENT:
                this.insertComment(token);
                return;
            case START:
                switch (token.name) {
                    case "html":
                        this.inBody(token);
                        return;
                    case "frameset":
                        this.insertElement(token.name, token.attrs);
                        return;
                    case "frame":
                        this.insertElement(token.name, token.attrs);
                        this.pop();
                        return;
                    case "noframes":
                        this.inHead(token);
                        return;
                }
                return;
            case END:
                if (token.name === "frameset" && !(this.open.length == 1 && isHTML(this.current, "html"))) {
                    this.pop();

                    if (this.context === null && !isHTML(this.current, "frameset")) {
                        this.mode = AFTER_FRAMESET;
                    }
                }
                return;
            case EOF:
                this.stopped = true;
                return;
        }
    }

    /* Only the spaces of the text are kept */
    splitAllSpaces(token) {
        const spaces = token.data.replace(/[^\t\n\f\r ]+/g, "");

        if (spaces !== "") {
            this.insertText(spaces);
        }
    }

    afterFrameset(token) {
        switch (token.type) {
            case CHARS:
                this.splitAllSpaces(token);
                return;
            case COMMENT:
                this.insertComment(token);
                return;
            case START:
                if (token.name === "html") {
                    this.inBody(token);
                } else if (token.name === "noframes") {
                    this.inHead(token);
                }
                return;
            case END:
                if (token.name === "html") {
                    this.mode = AFTER_AFTER_FRAMESET;
                }
                return;
            case EOF:
                this.stopped = true;
                return;
        }
    }

    afterAfterBody(token) {
        switch (token.type) {
            case COMMENT:
                this.insertComment(token, this.root);
                return;
            case DOCTYPE:
                return;
            case CHARS:
                if (!this.splitSpaces(token, (spaces) => this.inBody({ type: CHARS, name: "", attrs: null,
                                                                        selfClosing: false, data: spaces }))) {
                    return;
                }
                break;
            case START:
                if (token.name === "html") {
                    this.inBody(token);
                    return;
                }
                break;
            case EOF:
                this.stopped = true;
                return;
        }

        this.mode = IN_BODY;
        this.reprocess(token);
    }

    afterAfterFrameset(token) {
        switch (token.type) {
            case COMMENT:
                this.insertComment(token, this.root);
                return;
            case CHARS: {
                const spaces = token.data.replace(/[^\t\n\f\r ]+/g, "");

                if (spaces !== "") {
                    this.inBody({ type: CHARS, name: "", attrs: null, selfClosing: false, data: spaces });
                }

                return;
            }
            case START:
                if (token.name === "html") {
                    this.inBody(token);
                } else if (token.name === "noframes") {
                    this.inHead(token);
                }
                return;
            case EOF:
                this.stopped = true;
                return;
        }
    }
    /* }}} */
}

function sameAttributes(a, b) {
    const count = a === null ? 0 : a.length;

    if (count != (b === null ? 0 : b.length)) {
        return false;
    }

    for (let i = 0; i < count; i++) {
        if (attributeOf(b, a[i].name) !== a[i].value) {
            return false;
        }
    }

    return true;
}

function cloneAttributes(attrs) {
    return attrs === null ? null : attrs.map((attr) => ({ name: attr.name, value: attr.value }));
}
/* }}} */

/* {{{ What the DOM calls */
/*
    Parses |markup| as the content of |context| (innerHTML) : returns a
    fragment of |doc| with the nodes
*/
function parseFragment(doc, context, markup, scripting = false) {
    const root = doc[s_CreateElement]("html", HTML_NS, null);
    const builder = new TreeBuilder(doc, root, context, scripting);
    const tokenizer = new Tokenizer(markup, builder);

    builder.tokenizer = tokenizer;
    builder.push(root);

    if (context[s_NS] === HTML_NS) {
        switch (context[s_Local]) {
            case "title": case "textarea":
                tokenizer.state = RCDATA;
                break;
            case "style": case "xmp": case "iframe": case "noembed": case "noframes":
                tokenizer.state = RAWTEXT;
                break;
            case "script":
                tokenizer.state = SCRIPT;
                break;
            case "noscript":
                if (scripting) {
                    tokenizer.state = RAWTEXT;
                }
                break;
            case "plaintext":
                tokenizer.state = PLAINTEXT;
                break;
            case "template":
                builder.templateModes.push(IN_TEMPLATE);
                break;
        }

        /* No end tag ends the text of such a context */
        tokenizer.endTag = "\0";
    }

    builder.resetInsertionMode();

    for (let node = context; node !== null; node = node[s_Parent]) {
        if (node[s_NodeType] === 1 && isHTML(node, "form")) {
            builder.form = node;
            break;
        }
    }

    tokenizer.run();

    const fragment = createFragment(doc);

    for (let child = root[s_First]; child !== null; child = root[s_First]) {
        insert(child, fragment, null);
    }

    return fragment;
}

/* Parses |markup| as a document, in |doc|, which is empty. Returns true for a document in quirks mode. */
function parseDocument(doc, markup, scripting = false) {
    const builder = new TreeBuilder(doc, doc, null, scripting);
    const tokenizer = new Tokenizer(markup, builder);

    builder.tokenizer = tokenizer;
    tokenizer.run();

    /* The end of the input, in any mode, still gives a document its <html>, <head> and <body> */
    return builder.quirks;
}

module.exports = { parseFragment, parseDocument };
