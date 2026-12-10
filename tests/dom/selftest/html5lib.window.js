// META: title=The tree construction tests of html5lib (html/syntax/parsing/resources/*.dat), with DOMParser and innerHTML
// META: timeout=long
/*
    web-platform-tests runs these files in frames, with document.write() and
    data: URLs, which the runner doesn't have. The same data is parsed here
    with DOMParser (documents) and innerHTML (fragments), and the tree is
    written in the format of the files. A document of DOMParser has no
    scripting : the tests that need it ("#script-on") are left out.
*/
const FILES = `adoption01 adoption02 blocks comments01 doctype01 domjs-unsafe entities01 entities02 foreign-fragment
    html5test-com inbody01 isindex main-element math menuitem-element namespace-sensitivity noscript01
    pending-spec-changes-plain-text-unsafe pending-spec-changes plain-text-unsafe processing-instructions quirks01 ruby
    scriptdata01
    search-element svg tables01 template tests_innerHTML_1 tests1 tests2 tests3 tests4 tests5 tests6 tests7 tests8 tests9
    tests10 tests11 tests12 tests14 tests15 tests16 tests17 tests18 tests19 tests20 tests21 tests22 tests23 tests24
    tests25 tests26 tricky01 void-in-phrasing webkit01 webkit02`.trim().split(/\s+/);

const NAMESPACES = {
    "http://www.w3.org/2000/svg": "svg ", "http://www.w3.org/1998/Math/MathML": "math ",
    "http://www.w3.org/1999/xlink": "xlink ", "http://www.w3.org/XML/1998/namespace": "xml ",
    "http://www.w3.org/2000/xmlns/": "xmlns "
};

function parseTests(text) {
    const tests = [];
    let current = null, section = null;

    for (const line of text.split("\n")) {
        if (line == "#data") {
            if (current) {
                tests.push(current);
            }

            current = { data: [], document: [], fragment: null, scripting: null };
            section = "data";
        } else if (current === null) {
            continue;
        } else if (line == "#errors" || line == "#new-errors") {
            section = "errors";
        } else if (line == "#document-fragment") {
            section = "fragment";
        } else if (line == "#script-on" || line == "#script-off") {
            current.scripting = line == "#script-on";
        } else if (line == "#document") {
            section = "document";
        } else if (line == "#description") {
            section = "description";
        } else if (section == "data") {
            current.data.push(line);
        } else if (section == "fragment") {
            current.fragment = line;
        } else if (section == "document") {
            current.document.push(line);
        }
    }

    if (current) {
        tests.push(current);
    }

    for (const item of tests) {
        /* The empty line that separates two tests isn't a part of the tree */
        while (item.document.length && item.document[item.document.length - 1] === "") {
            item.document.pop();
        }

        item.data = item.data.join("\n");
        item.document = item.document.join("\n");
    }

    return tests;
}

function dump(node, indent, lines) {
    const pad = "| " + "  ".repeat(indent);

    switch (node.nodeType) {
        case Node.DOCUMENT_TYPE_NODE:
            lines.push(pad + "<!DOCTYPE " + node.name
                       + (node.publicId || node.systemId ? ` "${node.publicId}" "${node.systemId}"` : "") + ">");
            return;
        case Node.PROCESSING_INSTRUCTION_NODE:
            lines.push(pad + "<?" + node.target + " " + node.data + "?>");
            return;
        case Node.COMMENT_NODE:
            lines.push(pad + "<!-- " + node.data + " -->");
            return;
        case Node.TEXT_NODE:
            lines.push(pad + "\"" + node.data + "\"");
            return;
        case Node.ELEMENT_NODE: {
            lines.push(pad + "<" + (NAMESPACES[node.namespaceURI] || "") + node.localName + ">");

            const attributes = [];

            for (const attribute of node.attributes) {
                attributes.push([(NAMESPACES[attribute.namespaceURI] || "") + attribute.localName, attribute.value]);
            }

            attributes.sort((a, b) => (a[0] < b[0] ? -1 : (a[0] > b[0] ? 1 : 0)));

            for (const [name, value] of attributes) {
                lines.push(pad + "  " + name + "=\"" + value + "\"");
            }

            if (node.localName == "template" && node.namespaceURI == "http://www.w3.org/1999/xhtml") {
                lines.push(pad + "  content");
                dumpChildren(node.content, indent + 2, lines);
            }

            dumpChildren(node, indent + 1, lines);
            return;
        }
    }
}

function dumpChildren(node, indent, lines) {
    for (let child = node.firstChild; child; child = child.nextSibling) {
        dump(child, indent, lines);
    }
}

function runTest(item) {
    const lines = [];

    if (item.fragment === null) {
        dumpChildren(new DOMParser().parseFromString(item.data, "text/html"), 0, lines);
    } else {
        const doc = document.implementation.createHTMLDocument("");
        const [first, second] = item.fragment.split(" ");
        const context = second === undefined ? doc.createElement(first)
            : doc.createElementNS(first == "svg" ? "http://www.w3.org/2000/svg" : "http://www.w3.org/1998/Math/MathML",
                                  second);

        context.innerHTML = item.data;
        dumpChildren(context.localName == "template" && second === undefined ? context.content : context, 0, lines);
    }

    assert_equals(lines.join("\n"), item.document);
}

setup({ explicit_done: true });

(async () => {
    for (const file of FILES) {
        let tests;

        try {
            tests = parseTests(await (await fetch(`/html/syntax/parsing/resources/${file}.dat`)).text());
        } catch (e) {
            test(() => { throw e; }, `${file}: the file is read`);
            continue;
        }

        tests.forEach((item, index) => {
            if (item.scripting === true) {
                return;
            }

            test(() => runTest(item), `${file} #${index + 1}: ${JSON.stringify(item.data.substring(0, 60))}`
                                      + (item.fragment === null ? "" : ` in <${item.fragment}>`));
        });
    }

    done();
})();
