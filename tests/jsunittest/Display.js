/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// The display tree : nodes and styles (DisplayTree, DisplayNode, DisplayStyle) whose boxes nidium makes.
// What is checked is where the boxes are (getBounds()) and the pixels of the window.

(function() {

const WHITE = [255, 255, 255, 255], RED = [255, 0, 0, 255], GREEN = [0, 255, 0, 255], BLUE = [0, 0, 255, 255];

function assertColor(actual, expected, msg) {
    for (let i = 0; i < 4; i++) {
        Assert(Math.abs(actual[i] - expected[i]) <= 3, `${msg} : expected ${expected} but got ${actual}`);
    }
}

function near(actual, expected, msg, by = 0.51) {
    Assert(Math.abs(actual - expected) <= by, `${msg} : expected ${expected} but got ${actual}`);
}

function wait(ms) {
    return new Promise((resolve) => setTimeout(resolve, ms));
}

/* Two frames : the boxes are made and laid out by the first one */
function frames() {
    return new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(resolve, 0))));
}

async function readScreen() {
    document.getScreenData();
    await wait(150);

    const screen = document.getScreenData();
    const ratio = window.devicePixelRatio;

    return (x, y) => {
        const i = (Math.floor(y * ratio) * screen.width + Math.floor(x * ratio)) * 4;

        return Array.from(screen.data.slice(i, i + 4));
    };
}

/* A text whose letters are on their own color : where it is can be read */
const plain = new TextStyle({ size: 20, lineHeight: 24, color: "#000000" });
const marked = (color) => new TextStyle({ size: 20, lineHeight: 24, color, background: color });

/* A block : a child of a column that keeps its height */
function block(layout, box, more) {
    return new DisplayStyle(Object.assign({
        layout: Object.assign({ flexShrink: 0 }, layout), box: box ? new BoxStyle(box) : null, text: plain
    }, more));
}

function element(style, children = []) {
    const node = new DisplayNode();

    node.setStyle(style);

    for (const child of children) {
        node.appendChild(typeof child == "string" ? new DisplayNode(child) : child);
    }

    return node;
}

/* A test that is an async function, given a tree in a canvas of 400 by 300 at the top left of the window */
function test(name, fn, timeout = 8000) {
    Tests.registerAsync("Display " + name, (next) => {
        const current = Tests.currentTest;
        const canvas = new Canvas();

        canvas.setLayout({ position: "absolute", left: 0, top: 0, width: 400, height: 300 });
        document.canvas.add(canvas);

        const tree = new DisplayTree(canvas);
        const page = element(block({ width: 400, height: 300 }, { background: "#ffffff" }));

        tree.root.appendChild(page);

        fn({ tree, page, canvas }).then(() => {
            canvas.removeFromParent();

            if (Tests.currentTest === current && !current.finished) {
                next();
            }
        }, (error) => {
            canvas.removeFromParent();
            setTimeout(() => { throw error; }, 0);
        });
    }, timeout);
}

test("blocks and flex containers", async ({ tree, page }) => {
    const first = element(block({ height: 40, marginLeft: 10, marginTop: 10, width: 100 }, { background: "#ff0000" }));
    const second = element(block({ height: 30, paddingLeft: 20 }, { background: "#00ff00" }), [
        element(block({ height: 10, width: 10 }, { background: "#0000ff" }))
    ]);
    const item = (grow) => new DisplayStyle({ layout: { flexGrow: grow, flexBasis: 0, height: 20 },
                                              box: new BoxStyle({ background: grow == 1 ? "#ff0000" : "#0000ff" }) });
    const row = element(new DisplayStyle({ display: "flex", layout: { flexDirection: "row", flexShrink: 0, columnGap: 10 } }),
                        [element(item(1)), element(item(3))]);

    page.appendChild(first);
    page.appendChild(second);
    page.appendChild(row);

    const at = await readScreen();
    let bounds = first.getBounds();

    Assert.equal(first.hasCanvas, true, "a block has a canvas");
    near(bounds.left, 10, "the left of a block");
    near(bounds.top, 10, "its top");
    near(bounds.width, 100, "its width");
    near(second.getBounds().top, 50, "the next block is under it");
    near(second.getBounds().width, 400, "a block is as wide as what it's in");
    near(second.firstChild.getBounds().left, 20, "a block in a block, after its padding");

    bounds = row.firstChild.getBounds();
    near(bounds.top, 80, "a flex container under the blocks");
    near(bounds.width, 97.5, "an item with a share of the row", 1);
    near(row.lastChild.getBounds().left, 107.5, "the next item, after the gap", 1);
    near(row.lastChild.getBounds().width, 292.5, "three shares", 1);

    assertColor(at(60, 30), RED, "the first block");
    assertColor(at(150, 30), WHITE, "beside it");
    assertColor(at(200, 70), GREEN, "the second block");
    assertColor(at(25, 55), BLUE, "the block inside");
    assertColor(at(50, 90), RED, "the first item");
    assertColor(at(102, 90), WHITE, "the gap");
    assertColor(at(300, 90), BLUE, "the second item");

    Assert.equal(tree.nodeAt(60, 30), first, "the node at a point");
    Assert.equal(tree.nodeAt(25, 55), second.firstChild, "the one inside");
    Assert.equal(tree.nodeAt(200, 200), page, "the one that has them");
    Assert.equal(tree.nodeAt(500, 500), null, "none out of the tree");

    /* What lets the mouse through, and what it has, unless it says otherwise */
    const layout = { height: 40, paddingLeft: 20, paddingTop: 10 };
    const inner  = { layout: { height: 10, width: 10 }, box: new BoxStyle({ background: "#0000ff" }) };

    second.setStyle(new DisplayStyle({ layout, pointerEvents: "none" }));
    await readScreen();
    Assert.equal(tree.nodeAt(200, 70), page, "pointerEvents: none, what is under it");
    Assert.equal(tree.nodeAt(25, 65), page, "and for what it has");
    second.firstChild.setStyle(new DisplayStyle({ ...inner, pointerEvents: "auto" }));
    await readScreen();
    Assert.equal(tree.nodeAt(25, 65), second.firstChild, "auto, in it");
    second.setStyle(new DisplayStyle({ layout }));
    await readScreen();
    Assert.equal(tree.nodeAt(200, 70), second, "no more");
});

test("text, spans and white space", async ({ tree, page }) => {
    const red = new DisplayStyle({ display: "inline", text: marked("#ff0000") });
    const paragraph = element(block({ paddingLeft: 10, paddingTop: 5 }, { background: "#00ff00" }), ["Some "]);
    const span = element(red, ["words"]);
    const inner = element(new DisplayStyle({ display: "inline", text: marked("#0000ff") }), ["in"]);

    span.appendChild(inner);
    paragraph.appendChild(span);
    paragraph.appendChild(new DisplayNode(" a text"));
    page.appendChild(paragraph);

    /* The same text, written with other white space */
    const spaced = element(block({ alignSelf: "flex-start" }), ["  two \n\t words  "]);
    const tight = element(block({ alignSelf: "flex-start" }), ["two words"]);
    const kept = element(block({ alignSelf: "flex-start" }, null, { collapse: false }), ["two  words"]);
    const lines = element(block({ alignSelf: "flex-start" }, null, { newlines: true }), ["two \n words"]);
    const upper = element(block({ alignSelf: "flex-start" }, null, { transform: "uppercase" }), ["two words"]);

    for (const node of [spaced, tight, kept, lines, upper]) {
        page.appendChild(node);
    }

    const at = await readScreen();
    const box = paragraph.getBounds(), place = span.getBounds(), deep = inner.getBounds();

    Assert.equal(paragraph.hasCanvas, true, "the box of a text has a canvas");
    Assert.equal(span.isSpan, true, "an inline element that is only text is a span");
    Assert.equal(span.hasCanvas, false, "without a canvas");
    Assert.equal(inner.isSpan, true, "and so is one inside it");
    near(box.height, 29, "a line and a padding");
    Assert(place.left > 40 && place.left < 80, "the span is after the first word : " + place.left);
    near(place.top, 5, "on the line", 1);
    Assert(deep.left > place.left + 30 && deep.left + deep.width <= place.left + place.width + 0.5,
           "a span in a span is a part of it");

    assertColor(at(5, 15), GREEN, "the padding of the box");
    assertColor(at(place.left + 3, 15), RED, "the text of the span");
    assertColor(at(deep.left + 3, 15), BLUE, "the text of the span inside");
    assertColor(at(box.left + box.width - 3, 15), GREEN, "the end of the line");

    Assert.equal(tree.nodeAt(place.left + 3, 15), span, "the span at a point");
    Assert.equal(tree.nodeAt(deep.left + 3, 15), inner, "the one inside");
    Assert.equal(tree.nodeAt(15, 15), paragraph, "the box, on its own text");

    near(spaced.getBounds().width, tight.getBounds().width, "white space collapses");
    Assert(kept.getBounds().width > tight.getBounds().width + 2, "unless the style keeps it");
    near(lines.getBounds().height, 48, "a new line that is kept");
    Assert(upper.getBounds().width > tight.getBounds().width + 5, "capitals are wider");
});

test("runs between blocks, line breaks and what is out of the flow", async ({ tree, page }) => {
    const middle = element(block({ height: 20 }, { background: "#0000ff" }));
    const holder = element(block({}), ["before", middle, "after"]);
    const breaker = new DisplayNode();

    breaker.setStyle(new DisplayStyle({ display: "inline" }));
    breaker.lineBreak = true;

    const broken = element(block({}), ["one", breaker, "two"]);
    const corner = element(new DisplayStyle({ outOfFlow: true, layout: { position: "absolute", right: 0, bottom: 0, width: 30, height: 30 },
                                              box: new BoxStyle({ background: "#ff0000" }) }));
    /* An inline element that has a block is one too */
    const wrapper = element(new DisplayStyle({ display: "inline" }), [element(block({ height: 10 }))]);

    page.appendChild(holder);
    page.appendChild(broken);
    page.appendChild(corner);
    page.appendChild(wrapper);

    const at = await readScreen();

    near(middle.getBounds().top, 24, "a block after a line of text");
    near(holder.getBounds().height, 68, "a text, a block, a text");
    Assert.equal(holder.hasCanvas, true, "a box with several runs");
    near(broken.getBounds().height, 48, "two lines");
    near(corner.getBounds().left, 370, "what is out of the flow is where its layout says");
    near(corner.getBounds().top, 270, "from the bottom");
    assertColor(at(385, 285), RED, "and painted");
    Assert.equal(wrapper.isSpan, false, "an inline element with a block inside isn't a span");
    Assert.equal(wrapper.hasCanvas, true, "it has a canvas");
});

test("atoms : boxes in a text", async ({ tree, page }) => {
    const atom = (width) => new DisplayStyle({ display: "inline-block", atom: { position: "absolute", width, height: 30 },
                                               box: new BoxStyle({ background: "#ff0000" }) });
    const badge = element(atom(40));
    const line = element(block({}), ["Text ", badge, " goes on"]);

    page.appendChild(line);

    let at = await readScreen();
    let bounds = badge.getBounds();
    const before = bounds.left;

    Assert.equal(badge.isSpan, false, "an atom isn't a span");
    Assert(bounds.left > 30 && bounds.left < 70, "the atom is after the first word : " + bounds.left);
    near(bounds.width, 40, "it has its width");
    near(line.getBounds().height, 30, "the line is as high as its atom", 8);
    assertColor(at(bounds.left + 20, bounds.top + 15), RED, "it's painted there");
    assertColor(at(bounds.left - 4, bounds.top + 15), WHITE, "not before");

    /* A wider atom : the text after it moves */
    badge.setStyle(atom(80));
    await frames();
    await frames();
    near(badge.getBounds().width, 80, "another size");
    near(badge.getBounds().left, before, "at the same place");

    /* A text before it : the atom moves */
    line.insertBefore(new DisplayNode("More "), line.firstChild);
    await frames();
    await frames();
    Assert(badge.getBounds().left > before + 30, "the atom follows its text : " + badge.getBounds().left);
});

test("changes of the tree", async ({ tree, page }) => {
    const row = (label, color) => element(block({ height: 24 }, { background: color }), [label]);
    const a = row("a", "#ff0000"), b = row("b", "#00ff00"), c = row("c", "#0000ff");

    page.appendChild(a);
    page.appendChild(b);
    page.appendChild(c);
    await frames();

    const built = tree.paragraphsBuilt;

    near(c.getBounds().top, 48, "three rows");

    /* A text that changes is the only paragraph made again */
    b.firstChild.text = "another";
    Assert.equal(b.firstChild.text, "another", "the text of a node");
    await frames();
    Assert.equal(tree.paragraphsBuilt, built + 1, "one paragraph for one text");

    /* The same text again : nothing */
    b.firstChild.text = "another";
    a.setStyle(a.firstChild.parent === a ? block({ height: 24 }, { background: "#ff00ff" }) : null);
    await frames();
    Assert.equal(tree.paragraphsBuilt, built + 1, "none for a box that is only painted another way");

    /* Moved : c before a */
    page.insertBefore(c, a);
    await frames();
    near(c.getBounds().top, 0, "a row that is moved");
    near(a.getBounds().top, 24, "the others follow");
    Assert.equal(page.firstChild, c, "the order of the nodes");
    Assert.equal(c.nextSibling, a, "its next sibling");
    Assert.equal(a.previousSibling, c, "and the previous one");
    Assert.equal(tree.paragraphsBuilt, built + 1, "moving a row makes no paragraph");

    /* Removed */
    a.remove();
    await frames();
    Assert.equal(a.parent, null, "a node that is removed");
    Assert.equal(a.getBounds(), null, "isn't displayed");
    near(b.getBounds().top, 24, "the next one takes its place");

    /* Not displayed, then displayed again */
    const style = block({ height: 24 }, { background: "#00ff00" });

    b.setStyle(null);
    await frames();
    Assert.equal(b.getBounds(), null, "an element without a style isn't displayed");
    Assert.equal(b.hasCanvas, false, "it has no canvas");

    b.setStyle(style);

    const at = await readScreen();

    near(b.getBounds().top, 24, "displayed again");
    assertColor(at(200, 36), GREEN, "and painted");
    assertColor(at(200, 12), BLUE, "over the one before it");

    /* A span that becomes a block, and a span again */
    const inline = new DisplayStyle({ display: "inline", text: marked("#ff0000") });
    const word = element(inline, ["word"]);

    c.appendChild(word);
    await frames();
    Assert.equal(word.isSpan, true, "a span");
    word.setStyle(block({ height: 10 }));
    await frames();
    Assert.equal(word.isSpan, false, "that is a block now");
    Assert.equal(word.hasCanvas, true, "with a canvas");
    near(c.getBounds().height, 24, "the height its layout says");
    word.setStyle(inline);
    await frames();
    Assert.equal(word.isSpan, true, "and a span again");
    Assert.equal(word.hasCanvas, false, "without one");
});

/* A tree that computes the styles of its elements from stylesheets */
test("names, roots and texts of a styled tree", async ({ tree, page }) => {
    page.remove();
    tree.addSheet(`
        Card, panel { display: block; width: 40px; height: 20px; background: rgb(0, 255, 0) }
        :root.tall { height: 30px }
        label { color: red; font: 20px/24px Helvetica Neue }
        SECTION { display: block; width: 50px }
    `, false);

    const card = tree.createElement("Card"), lower = tree.createElement("card"), panel = tree.createElement("panel");
    const html = tree.createElement("section", null, "http://www.w3.org/1999/xhtml"), plain = tree.createElement("section");
    const label = tree.createElement("label");

    /* Every element of the root is styled, not only the first */
    for (const node of [card, lower, panel, html, plain, label]) {
        tree.root.appendChild(node);
    }

    panel.className = "tall";
    label.appendChild(tree.createText("Text"));
    await readScreen();

    Assert.equal(card.computed("width"), "40px", "a name keeps its case");
    Assert.equal(lower.computed("width"), "auto", "and is another one in lower case");
    Assert.equal(panel.computed("height"), "30px", "each element of the root is a root");
    near(panel.getBounds().top, 20, "after the one before");
    Assert.equal(html.computed("width"), "50px", "an element of HTML is matched whatever the case of the selector");
    Assert.equal(plain.computed("width"), "auto", "which is what its namespace says");
    /* An inline element and its text, in the root itself */
    Assert.equal(label.computed("color"), "rgb(255, 0, 0)", "an inline element of the root");
    near(label.getBounds().height, 24, "its text is displayed");

    for (const node of [card, lower, panel, html, plain, label]) {
        node.remove();
    }
});

test("selectors asked to a styled tree", async ({ tree, page }) => {
    page.remove();

    const el = (name, className, children = []) => {
        const node = tree.createElement(name);

        node.className = className;

        for (const child of children) {
            node.appendChild(child);
        }

        return node;
    };
    const link = el("a", "");
    const first = el("item", "row"), second = el("item", "row on", [link]);
    const list = el("list", "", [first, second]);
    const alone = el("item", "row");
    const text = new DisplayNode("a text");

    tree.root.appendChild(list);

    Assert.equal(second.matches("list > .row.on:last-child"), true, "an element matches a selector");
    Assert.equal(first.matches(".on"), false, "or not");
    Assert.equal(first.matches("item:has(+ .on)"), true, "what follows it");
    Assert.equal(link.closest(".row"), second, "the closest parent");
    Assert.equal(link.closest("a"), link, "itself first");
    Assert.equal(link.closest("table"), null, "none");
    Assert.equal(tree.root.querySelector(".row"), first, "the first in the tree");
    Assert.equal(tree.root.querySelectorAll(".row").join(), [first, second].join(), "all of them");
    Assert.equal(tree.root.querySelectorAll(".row").length, 2, "only what is in the tree");
    Assert.equal(list.querySelectorAll("item a, .on")[1], link, "in the order of the tree");
    Assert.equal(list.querySelector(":scope > .on"), second, "from the element");
    Assert.equal(second.querySelectorAll("item").length, 0, "under the element, not the element");
    Assert.equal(alone.matches("item.row"), true, "an element that is nowhere");
    Assert.equal(alone.matches("list item"), false);

    /* What a selector reads is what the element was told last */
    first.className = "row on";
    link.setAttribute("href", "there");
    second.setState("hover", true);
    Assert.equal(tree.root.querySelectorAll(".on").length, 2, "a class that came");
    Assert.equal(tree.root.querySelector("[href^=the]"), link, "an attribute");
    Assert.equal(tree.root.querySelector(":hover"), second, "a state");
    list.remove();
    Assert.equal(tree.root.querySelector(".row"), null, "what was removed isn't found");

    Assert.throws(() => first.matches("item >"), "what isn't a selector throws");
    Assert.throws(() => tree.root.querySelectorAll("a:nope("));
    Assert.equal(text.matches("item"), false, "a node no tree styles matches nothing");
    Assert.equal(text.querySelectorAll("item").length, 0);
});

test("styles from stylesheets", async ({ tree, page }) => {
    page.remove();

    tree.addSheet(`
        main, section, p, h1 { display: block }
        main { width: 400px; height: 300px; background: white; font: 20px/24px Helvetica Neue; color: black }
        section { margin: 10px; padding: 5px 10px; background: rgb(0, 255, 0); border-left: 4px solid blue }
        section.wide { margin-left: 100px }
        section:empty { height: 20px; background: red }
        b { background: red; color: red }
        p { margin: 0 }
        p:hover { background: blue }
        #last { position: absolute; right: 0; bottom: 0; width: 30px; height: 30px; background: blue }
        [data-kind=row] { display: flex; gap: 10px }
        [data-kind=row] > * { flex: 1; height: 10px; background: red }
    `, false);

    const el = (name, children = []) => {
        const node = tree.createElement(name);

        for (const child of children) {
            node.appendChild(typeof child == "string" ? tree.createText(child) : child);
        }

        return node;
    };
    const bold = el("b", ["bold"]);
    const text = el("p", ["Some ", bold, " text"]);
    const section = el("section", [text]);
    const empty = el("section");
    const last = el("div");
    const row = el("div", [el("i"), el("i")]);
    const main = el("main", [section, empty, row, last]);

    last.id = "last";
    row.setAttribute("data-kind", "row");
    tree.root.appendChild(main);

    let at = await readScreen();
    let bounds = section.getBounds();

    Assert.equal(main.isStyled, true, "an element the tree styles");
    Assert.equal(main.computed("width"), "400px", "a computed value");
    Assert.equal(bold.computed("font-size"), "20px", "one that is inherited");
    near(bounds.left, 10, "the margin of a rule");
    near(bounds.height, 34, "a line and its paddings");
    Assert.equal(bold.isSpan, true, "an inline element is a span");
    assertColor(at(12, 20), [0, 0, 255, 255], "the border");
    assertColor(at(18, 20), GREEN, "the padding");
    assertColor(at(bold.getBounds().left + 3, 25), RED, "the text of the span");
    near(empty.getBounds().height, 30, ":empty, a height and its paddings");
    assertColor(at(200, 65), RED, "its background");
    near(last.getBounds().left, 370, "a rule by id");
    near(row.firstChild.getBounds().width, 195, "a rule by attribute, and flex");

    /* What the selectors read changes */
    section.className = "wide";
    empty.appendChild(tree.createText("not empty anymore"));
    text.setState("hover", true);
    last.styleText = "width: 60px; background: lime";
    await frames();
    at = await readScreen();

    near(section.getBounds().left, 100, "a class");
    near(empty.getBounds().height, 34, "not :empty anymore");
    assertColor(at(200, 65), GREEN, "its other background");
    assertColor(at(350, 20), BLUE, "a state");
    near(last.getBounds().width, 60, "the style of the element itself");
    assertColor(at(350, 285), GREEN, "painted");

    text.setState("hover", false);
    section.className = "";
    last.styleText = null;
    row.setAttribute("data-kind", null);
    await frames();
    at = await readScreen();
    near(section.getBounds().left, 10, "no class anymore");
    assertColor(at(350, 20), GREEN, "no state anymore");
    near(last.getBounds().width, 30, "no style of its own anymore");
    Assert.equal(row.firstChild.isSpan, true, "an attribute that is gone");

    /* A style that only moves, fades or paints its element another way leaves its text as it is */
    await frames();

    const built = tree.paragraphsBuilt;

    for (let i = 1; i <= 5; i++) {
        section.styleText = `margin-left: ${i * 20}px; opacity: ${1 - i / 10}; background: rgb(0, 0, ${i * 50})`;
        await frames();
    }

    at = await readScreen();
    near(section.getBounds().left, 100, "a length that changes at each frame");
    assertColor(at(350, 20), [127, 127, 252, 255], "with its color and its opacity");
    Assert.equal(tree.paragraphsBuilt, built, "no paragraph is made again for it");
    Assert.equal(bold.isSpan, true, "and its spans are still spans");

    /* The style of its text is another one : this one is */
    section.styleText = "font-size: 30px";
    await frames();
    Assert.equal(tree.paragraphsBuilt, built + 1, "a paragraph for a text that is styled another way");
    section.styleText = null;
    await frames();

    /* Sheets that change */
    tree.addSheet("section { background: blue }", false);
    at = await readScreen();
    assertColor(at(18, 20), BLUE, "another sheet");
    tree.clearSheets();
    tree.addSheet("main { display: block; width: 100px; height: 100px; background: red } section { display: none }", false);
    at = await readScreen();
    near(main.getBounds().width, 100, "other sheets");
    Assert.equal(section.getBounds(), null, "display: none");
    assertColor(at(50, 50), RED, "painted");
});

test("sheets by their number, what they import, and what CSS says", async ({ tree, page }) => {
    page.remove();

    const box = tree.createElement("box");

    box.className = "a";
    tree.root.appendChild(box);

    const base = tree.addSheet("box { display: block; width: 50px; height: 50px; color: rgb(1, 1, 1) }");
    const second = tree.addSheet(".a { color: rgb(2, 2, 2) }", { url: "file:///app/second.css" });

    Assert.equal(typeof base, "number", "a sheet has a number");
    Assert.notEqual(base, second);
    await frames();
    Assert.equal(box.computed("color"), "rgb(2, 2, 2)", "the later sheet wins");

    /* Before the second one : it loses to it, and its other declarations apply */
    const third = tree.addSheet(".a { color: rgb(3, 3, 3); opacity: 0.5 }", { before: second });

    await frames();
    Assert.equal(`${box.computed("color")} ${box.computed("opacity")}`, "rgb(2, 2, 2) 0.5", "a sheet put before another");
    tree.removeSheet(second);
    await frames();
    Assert.equal(box.computed("color"), "rgb(3, 3, 3)", "a sheet that is removed");
    tree.removeSheet(third);
    tree.removeSheet(123456);
    await frames();
    Assert.equal(`${box.computed("color")} ${box.computed("opacity")}`, "rgb(1, 1, 1) 1", "and another");

    /* For other media */
    tree.addSheet(".a { color: rgb(4, 4, 4) }", { media: "(max-width: 1px)" });
    tree.addSheet(".a { height: 60px }", { media: "(min-width: 1px)" });
    await frames();
    Assert.equal(`${box.computed("color")} ${box.computed("height")}`, "rgb(1, 1, 1) 60px", "the media a sheet is for");

    /* What a sheet imports is asked, with its URL, which is relative to the one of the sheet */
    const asked = [];

    tree.addSheet(`@import "parts/one.css"; @import url(missing.css); @import "two.css" layer(low);
                   @layer low { .a { min-width: 70px } }`, {
        url: "file:///app/css/main.css",
        importer(url) {
            asked.push(url);

            switch (url) {
                case "file:///app/css/parts/one.css": return "@import '../deep.css'; .a { color: rgb(5, 5, 5) }";
                case "file:///app/css/deep.css": return ".a { opacity: 0.25 }";
                /* In the layer its rule names : the rule of that layer that comes after it wins */
                case "file:///app/css/two.css": return ".a { min-width: 80px }";
                default: return null;
            }
        }
    });
    await frames();
    Assert.equal(asked.join(" "), "file:///app/css/parts/one.css file:///app/css/deep.css file:///app/css/missing.css file:///app/css/two.css",
                 "each sheet that is imported is asked once, in order");
    Assert.equal(`${box.computed("color")} ${box.computed("opacity")} ${box.computed("min-width")}`, "rgb(5, 5, 5) 0.25 70px",
                 "what they say applies, in the layer their rule gives");

    /* In a function of its own : the runner takes an exception that gets to the first frame for a failure, caught or not */
    const thrown = (() => {
        try {
            tree.addSheet("@import 'x.css';", { url: "file:///app/a.css", importer() { throw new RangeError("no"); } });
        } catch (e) {
            return e;
        }

        return null;
    })();

    Assert.equal(thrown instanceof RangeError, true, "what the importer throws is thrown by addSheet()");
    /* Without an importer, nothing is read */
    tree.addSheet("@import 'x.css'; .a { height: 61px }", { url: "file:///app/a.css" });
    await frames();
    Assert.equal(box.computed("height"), "61px");

    /* Colors as who paints reads them */
    box.styleText = "background-color: oklch(0.627955 0.257683 29.2339); border-top-color: color(display-p3 0 1 0 / 0.5)";
    await frames();
    Assert.equal(box.computed("background-color"), "oklch(0.627955 0.257683 29.2339)", "the computed value");
    Assert.equal(box.computed("background-color", null, true), "rgb(255, 0, 0)", "and the color that is displayed");
    Assert.equal(/^rgba\(0, 255, 0, 0\.5\d*\)$/.test(box.computed("border-top-color", null, true)), true,
                 box.computed("border-top-color", null, true));

    /* Media queries, about the window */
    Assert.equal(tree.matchMedia(`(min-width: ${window.innerWidth}px)`), true);
    Assert.equal(tree.matchMedia(`(min-width: ${window.innerWidth + 1}px)`), false);
    Assert.equal(tree.matchMedia("screen and (min-height: 10px), print"), true);
    Assert.equal(tree.matchMedia("print"), false);
    Assert.equal(tree.matchMedia("(nothing: 1)"), false, "a feature that doesn't exist");

    /* What needs no tree */
    Assert.equal(DisplayTree.supports("(display: flex) and (not (display: nothing))"), true);
    Assert.equal(DisplayTree.supports("display: flex"), true, "a declaration alone");
    Assert.equal(DisplayTree.supports("(display: nothing)"), false);
    Assert.equal(DisplayTree.supports("selector(a:has(> b))"), true);
    Assert.equal(DisplayTree.supports("not a condition"), false);

    Assert.equal(DisplayTree.declared("margin: 1px 2px 3px 4px", "margin-left"), "4px", "a longhand of a shorthand");
    Assert.equal(DisplayTree.declared("margin-top: 1px; margin-right: 1px; margin-bottom: 1px; margin-left: 1px", "margin"), "1px",
                 "a shorthand of its longhands");
    Assert.equal(DisplayTree.declared("margin-top: 1px", "margin"), "", "which aren't all there");
    Assert.equal(DisplayTree.declared("font: italic bold 12px/20px 'Helvetica Neue', serif", "font-family"), "Helvetica Neue, serif");
    Assert.equal(DisplayTree.declared("font: italic bold 12px/20px serif", "font-weight"), "bold");
    Assert.equal(DisplayTree.declared("font: not a font", "font-size"), "", "what isn't a value");
    Assert.equal(DisplayTree.declared("--x:  a b ", "--x"), "a b");
    Assert.equal(DisplayTree.declared("color: red", "nothing"), "");

    const longhands = DisplayTree.longhands();

    Assert.equal(longhands.length > 200 && longhands.includes("margin-top") && !longhands.includes("margin"), true,
                 "the longhands of CSS");
});

Tests.register("Window.saveFileDialog (what it refuses)", () => {
    const throws = (message, ...args) => {
        let error = null;

        try {
            window.saveFileDialog(...args);
        } catch (e) {
            error = e;
        }

        Assert(error !== null, "should have thrown : " + message);
        Assert(error.message.includes(message), error.message);
    };
    const fn = () => Assert(false, "called");

    throws("options must be an object", 5, fn);
    throws("options.name must be a string", { name: 5 }, fn);
    throws("options.directory must be a string", { directory: {} }, fn);
    throws("options.types must be an array", { types: "sick" }, fn);
    throws("options.types must be an array", { types: ["sick", ""] }, fn);
    throws("callback must be a function", null, null);
    throws("mine", { get types() { throw new Error("mine"); } }, fn);
});

/* Shows a dialog otherwise */
if (process.env.NIDIUM_HIDDEN_WINDOW) {
    Tests.registerAsync("Window.saveFileDialog (nobody to answer)", (next) => {
        let returned = false;

        window.saveFileDialog({ name: "Été.sick", types: ["sick"] }, (path) => {
            Assert.strictEqual(path, null);
            Assert(returned, "called before saveFileDialog() returned");
            next();
        });
        returned = true;
    }, 2000);
}

Tests.register("Window.openFileDialog (what it refuses)", () => {
    const throws = (message, ...args) => {
        let error = null;

        try {
            window.openFileDialog(...args);
        } catch (e) {
            error = e;
        }

        Assert(error !== null, "should have thrown : " + message);
        Assert(error.message.includes(message), error.message);
    };
    const fn = () => Assert(false, "called");

    throws("must be an array or null", "png", fn);
    throws("must be an array or null", { 0: "png", length: 1 }, fn);
    throws("callback must be a function", null, null);
    throws("callback must be a function", ["png"], 5);

    let error = null;

    try {
        window.openDirDialog(5);
    } catch (e) {
        error = e;
    }

    Assert(error !== null, "openDirDialog should have thrown");
    Assert(error.message.includes("callback must be a function"), error.message);
});

/* Shows a dialog otherwise */
if (process.env.NIDIUM_HIDDEN_WINDOW) {
    Tests.registerAsync("Window.openFileDialog (nobody to answer)", (next) => {
        let returned = false;

        /*
            An array that is empty asks for every file, as null does : it is a list of no
            extension, not a filter that lets nothing through
        */
        window.openFileDialog([], (files) => {
            Assert.equal(Array.isArray(files), true, "an array of files");
            Assert.equal(files.length, 0);
            /* At the next turn of the loop, as saveFileDialog() has always answered */
            Assert(returned, "called before openFileDialog() returned");

            window.openFileDialog(["png", "jpg"], (some) => {
                Assert.equal(some.length, 0);

                /* null is every type, and it was an empty handle that ended the process */
                window.openFileDialog(null, (every) => {
                    Assert.equal(every.length, 0);

                    let came = false;

                    window.openDirDialog((dirs) => {
                        Assert.equal(Array.isArray(dirs), true, "an array of directories");
                        Assert.equal(dirs.length, 0);
                        Assert(came, "called before openDirDialog() returned");
                        next();
                    });
                    came = true;
                });
            });
        });
        returned = true;
    }, 2000);
}

/*
    Files dropped on the window. window.dropFiles() is what the system reports, for tests : a drag
    of the file manager can't be made from a script. Only macOS followed a real drag until
    2026-12-31, so none of this was ever covered.
*/
Tests.register("Window.dropFiles", () => {
    const calls = [];
    const paths = ["/tmp/nidium-dropped.png", "/tmp/nidium-dropped two.txt"];
    const clear = () => {
        delete window._onFileDragEnter;
        delete window._onFileDrag;
        delete window._onFileDrop;
        delete window._onFileDragLeave;
        calls.length = 0;
    };

    /* Nobody listens : the files are refused, and nothing is reported as taken */
    clear();
    Assert.strictEqual(window.dropFiles(paths, 10, 20), false, "refused with no callback");

    /* The application says no as they enter : nothing after it is asked */
    clear();
    window._onFileDragEnter = () => { calls.push("enter"); return false; };
    window._onFileDrag = () => { calls.push("drag"); return true; };
    window._onFileDrop = () => { calls.push("drop"); return true; };

    Assert.strictEqual(window.dropFiles(paths, 10, 20), false, "refused as they enter");
    Assert.equal(calls.join(" "), "enter", "nothing is asked after a no");

    /* Taken : the three steps happen in that order, and the last one gets the files */
    clear();

    let dropped = null;

    window._onFileDragEnter = (e) => { calls.push("enter"); return true; };
    window._onFileDrag = (e) => { calls.push("drag"); return true; };
    window._onFileDrop = (e) => { calls.push("drop"); dropped = e; return true; };

    Assert.strictEqual(window.dropFiles(paths, 30, 40), true, "taken");
    Assert.equal(calls.join(" "), "enter drag drop");
    Assert(dropped !== null, "the drop was reported");
    Assert.equal(dropped.x, 30);
    Assert.equal(dropped.y, 40);
    Assert.equal(dropped.clientX, 30);
    Assert.equal(dropped.clientY, 40);
    Assert.equal(Array.isArray(dropped.files), true, "an array of files");
    Assert.equal(dropped.files.length, paths.length);
    Assert.equal(dropped.files.map((f) => f.filename).join("|"), paths.join("|"));

    /* The drag is over : another drop is a drag of its own, and asks again */
    clear();
    window._onFileDragEnter = () => { calls.push("enter"); return true; };
    window._onFileDrag = () => { calls.push("drag"); return true; };
    window._onFileDrop = () => { calls.push("drop"); return true; };

    Assert.strictEqual(window.dropFiles(paths, 1, 2), true, "a second drop");
    Assert.equal(calls.join(" "), "enter drag drop");

    /* An empty drop is no drop at all */
    clear();
    window._onFileDragEnter = () => { calls.push("enter"); return true; };
    Assert.strictEqual(window.dropFiles([], 0, 0), false, "no file");
    Assert.equal(calls.join(" "), "", "nothing is asked for no file");

    clear();

    const throws = (message, ...args) => {
        let error = null;

        try {
            window.dropFiles(...args);
        } catch (e) {
            error = e;
        }

        Assert(error !== null, "should have thrown : " + message);
        Assert(error.message.includes(message), error.message);
    };

    throws("must be an array of paths", "/tmp/a", 0, 0);
    throws("must be an array of paths", [5], 0, 0);
    throws("must be an array of paths", { 0: "/tmp/a", length: 1 }, 0, 0);
});

/* What the system covers at the edges : nothing on a desktop, the same values as env() in CSS */
Tests.register("Window.safeAreaInsets", () => {
    const area = window.safeAreaInsets;

    Assert.equal(Object.keys(area).join(" "), "top right bottom left");
    if (navigator.maxTouchPoints == 0) {
        // A window of a desktop : nothing covers it
        Assert.equal(JSON.stringify(area), JSON.stringify({ top: 0, right: 0, bottom: 0, left: 0 }));
    } else {
        // A phone : what the system covers at its edges (the status bar, the home indicator...)
        Assert(Object.values(area).every((inset) => inset >= 0), JSON.stringify(area));
    }
    Assert(window.safeAreaInsets !== area, "a copy each time");
});

Tests.register("Display arguments", () => {
    const throws = (fn, msg) => {
        let thrown = false;

        try {
            fn();
        } catch (e) {
            thrown = true;
        }

        Assert(thrown, msg);
    };

    const canvas = new Canvas(10, 10), drawn = new Canvas(10, 10);
    const tree = new DisplayTree(canvas);
    const node = new DisplayNode(), text = new DisplayNode("text", { some: "data" });

    /* A canvas that draws has its tree over what it draws */
    drawn.getContext("2d");
    new DisplayTree(drawn);

    throws(() => new DisplayTree(canvas), "a canvas has one tree");
    throws(() => new DisplayTree({}), "what isn't a canvas");
    throws(() => node.appendChild({}), "what isn't a node");
    throws(() => node.appendChild(node), "a node in itself");
    throws(() => text.appendChild(node), "a node in a text");
    throws(() => node.appendChild(tree.root), "the root of a tree in a node");
    throws(() => node.setStyle({}), "what isn't a style");

    Assert.equal(canvas.displayTree, tree, "the canvas has its tree");
    Assert.equal(text.isText, true, "a text");
    Assert.equal(node.isText, false, "an element");
    Assert.equal(text.data.some, "data", "what a node stands for");
    Assert.equal(node.text, null, "an element has no text");

    node.appendChild(text);
    tree.root.appendChild(node);
    throws(() => text.parent.insertBefore(new DisplayNode(), tree.root), "before a node that isn't a child");
    Assert.equal(tree.root.firstChild, node, "in the tree");
    Assert.equal(tree.flush(), true, "something to look at");
    Assert.equal(tree.flush(), false, "then nothing");

    node.setStyle(new DisplayStyle());
    node.setStyle(new DisplayStyle({ display: "nothing", layout: 3, box: {}, text: {}, align: 4 }));
    node.setStyle(null);
    tree.flush();
});

/* What a box scrolls, without the DOM : its position, its limits, its bar */
test("scrolls", async ({ tree, page }) => {
    const row = () => element(block({ height: 40 }, { background: "#ff0000" }));
    const list = element(new DisplayStyle({ layout: { width: 100, height: 100, overflow: "scroll" }, scrollY: true }),
                         [row(), row(), row(), row(), row()]);

    tree.takeScrolled();
    page.appendChild(list);
    await frames();

    const { left, top } = list.getBounds();
    const inBar = left + 95;

    Assert.equal(`${list.scrollTop} ${list.scrollHeight} ${list.clientHeight} ${list.clientWidth}`, "0 200 100 100", "at rest");
    Assert.equal(tree.scrollBarOf(list), null, "no bar yet");
    Assert.equal(`${page.scrollTop} ${page.firstChild === null}`, "0 false", "a box that doesn't scroll");

    list.scrollTop = 30;
    await frames();
    Assert.equal(tree.takeScrolled().map((node) => node === list).join(), "true", "told once");
    Assert.equal(tree.takeScrolled().length, 0, "then not");
    Assert.equal(tree.scrollBarOf(list).opacity, 1, "its bar");

    list.appendChild(row());
    list.scrollTo(undefined, 1000);
    await frames();
    Assert.equal(list.scrollTop, 140, "in its limits, with what was just added");

    Assert.equal(list.firstChild.scrollIntoView("start"), true, "it has a place");
    Assert.equal(list.scrollTop, 0, "scrolled to its first row");
    await frames();
    list.lastChild.scrollIntoView();
    await frames();
    Assert.equal(list.scrollTop, 140, "just enough for the last one");
    Assert.equal(element(block({})).scrollIntoView(), false, "what isn't displayed has none");

    let refused = false;

    try {
        list.firstChild.scrollIntoView("middle");
    } catch (e) {
        refused = true;
    }

    Assert.equal(refused, true, "not a place");

    /* The mouse */
    Assert.equal(tree.scrollBarEvent("mousemove", left + 20, top + 20), null, "out of the bar");
    Assert.equal(tree.scrollBarEvent("mousemove", inBar, top + 20), list, "over it");
    Assert.equal(tree.scrollBarOf(list).wide, true, "wider");
    Assert.equal(tree.scrollBarEvent("mousedown", inBar, top + 5, 0), list, "above its thumb");
    tree.scrollBarEvent("mouseup", inBar, top + 5, 0);
    Assert.equal(list.scrollTop, 50, "a page");
    tree.scrollBarEvent("mouseleave");
    Assert.equal(tree.scrollBarOf(list).wide, false, "the mouse left");

    /* A press that isn't on a bar, then the mouse over one : something else is dragged */
    tree.scrollBarEvent("mousedown", left + 20, top + 20, 0);
    Assert.equal(tree.scrollBarEvent("mousemove", inBar, top + 20), null, "a drag that isn't its");
    tree.scrollBarEvent("mouseup", inBar, top + 20, 0);
    Assert.equal(tree.scrollBarEvent("mousemove", inBar, top + 20), list, "released");

    /* Removed while the mouse has its bar */
    tree.scrollBarEvent("mousedown", inBar, tree.scrollBarOf(list).top + top + 3, 0);
    list.remove();
    Assert.equal(tree.scrollBarEvent("mousemove", inBar, top + 60), null, "nothing is dragged anymore");
    tree.scrollBarEvent("mouseup", inBar, top + 60, 0);
    page.appendChild(list);
    await frames();
    Assert.equal(list.scrollTop, 50, "where it was");

    /* The wheel */
    window.scrollWheel(left + 20, top + 20, 0, 20);
    await frames();
    Assert.equal(list.scrollTop, 70, "the wheel");
    list.setStyle(block({ height: 100 }));
    await frames();
    Assert.equal(`${list.scrollTop} ${tree.scrollBarOf(list)}`, "0 null", "it doesn't scroll anymore");
});

/* The rows of a long list that are far from what is seen have a box, and nothing in it until they come near */
test("long list", async ({ tree, page }) => {
    const height = (i) => 20 + (i * 7) % 5 * 10;
    const inner = (i) => element(block({ height: height(i) }, { background: i % 2 ? "#ff0000" : "#0000ff" }));
    /* Of the height of what it has, and of its own */
    const row = (i, own) => element(block(own ? { height: 40, flexShrink: 0 } : { flexShrink: 0 }), [inner(i)]);

    for (const own of [true, false]) {
        for (const direct of [true, false]) {
            const what = `${own ? "heights" : "guesses"}, ${direct ? "in what scrolls" : "in a box"}: `;
            const rows = Array.from({ length: 400 }, (_, i) => row(i, own));
            const style = { width: 100, height: 100, overflow: "scroll" };
            const list = element(new DisplayStyle({ layout: style, scrollY: true }), direct ? rows : [element(block({}), rows)]);

            page.appendChild(list);
            await frames();

            const top = list.getBounds().top;
            const tops = (from) => rows.slice(from, from + 5).map((r) => r.getBounds().top - top);

            Assert.equal(rows[0].firstChild.hasCanvas, true, what + "the first row");
            Assert.equal(rows[300].firstChild.hasCanvas, false, what + "a row that is far");
            /* A script that reads one has it made, and what it reads is right at once */
            Assert.equal(rows[200].firstChild.clientHeight, height(200), what + "the size of what a far row has");
            Assert.equal(rows[200].firstChild.hasCanvas, true, what + "which is made");
            Assert.equal(rows[201].firstChild.hasCanvas, false, what + "alone");
            if (own) {
                Assert.equal(list.scrollHeight, 16000, what + "all of them");
            }

            /* Shown where it's asked, with what is around it made, one under another */
            rows[300].firstChild.scrollIntoView("start");
            await frames();
            await frames();
            const at = tops(300);

            Assert.equal(rows[300].firstChild.hasCanvas, true, what + "made once it's near");
            for (let i = 0; i < 4; i++) {
                Assert.equal(at[i + 1] - at[i], own ? 40 : height(300 + i), what + `the height of row ${300 + i}`);
            }

            /* Rows above are made while it goes up : it goes up by what is asked, nothing jumps */
            for (let i = 0; i < 40; i++) {
                const seen = rows.find((r) => r.getBounds().top >= top), was = seen.getBounds().top;

                list.scrollTop -= 15;
                await frames();
                Assert.equal(Math.abs(seen.getBounds().top - was - 15) <= 1, true, what + `up by 15 (${i})`);
            }

            /* A row that is changed while it's far, one that goes */
            rows[5].appendChild(inner(0));
            rows[6].remove();
            list.scrollTop = 0;
            await frames();
            await frames();
            Assert.equal(rows[7].getBounds().top - rows[5].getBounds().top, own ? 40 : height(5) + height(0), what + "changed while it was far");

            /* One that measures them has them all */
            for (let i = 0; i < 400; i++) {
                if (i !== 5 && i !== 6) {
                    const bounds = rows[i].firstChild.getBounds();

                    if (bounds.height !== height(i)) {
                        Assert.equal(bounds.height, height(i), what + `measured, row ${i}`);
                    }
                }
            }
            Assert.equal(rows[399].firstChild.hasCanvas, true, what + "all of them, once measured");
            list.setStyle(block({ width: 100 }));
            await frames();
            await frames();
            Assert.equal(rows[399].firstChild.hasCanvas, true, what + "all of them, in what doesn't scroll");
            list.remove();
        }
    }
}, 60000);

/* The rows that weren't made are taken for the ones that look like them, with their text */
test("long list guesses", async ({ page }) => {
    const text = (i) => element(block({}), [new DisplayNode("word ".repeat(1 + (i * 37) % 90))]);
    const headStyle = block({ paddingTop: 30 }), rowStyle = block({ paddingTop: 4 }), plain = block({ height: 10 });
    const rows = Array.from({ length: 600 }, (_, i) =>
        element(i % 5 ? rowStyle : headStyle, [i % 5 ? text(i) : element(plain)]));
    const list = element(new DisplayStyle({ layout: { width: 200, height: 200, overflow: "scroll" }, scrollY: true }), rows);

    page.appendChild(list);
    await frames();
    /* As many rows whatever the font : a few of them don't say what the others are */
    for (let i = 0; i < 200 && !rows[40].firstChild.hasCanvas; i++) {
        list.scrollTop += 180;
        await frames();
    }

    const guessed = list.scrollHeight;

    Assert.equal(rows[500].firstChild.hasCanvas, false, "a far row waits");
    list.setStyle(new DisplayStyle({ layout: { width: 200, height: 200, overflow: "scroll" }, scrollY: true, whole: true }));
    await frames();
    await frames();
    Assert.equal(rows[500].firstChild.hasCanvas, true, "all of them");
    Assert.equal(Math.abs(guessed / list.scrollHeight - 1) < 0.03, true, `${guessed} for ${list.scrollHeight}`);
}, 30000);

/* What is seen stays where it is when something above it changes, and what is read of a scroll is what was just made */
test("scroll anchor", async ({ page }) => {
    const row = () => element(block({ height: 40, flexShrink: 0 }));

    for (const scrollAnchor of [true, false]) {
        const rows = Array.from({ length: 30 }, row);
        const list = element(new DisplayStyle({ layout: { width: 100, height: 100, overflow: "scroll" }, scrollY: true, scrollAnchor }), rows);

        page.appendChild(list);
        Assert.equal(list.scrollHeight, 1200, "before any frame");
        await frames();

        list.scrollTop = 210;
        await frames();
        list.insertBefore(row(), list.firstChild);
        list.insertBefore(row(), list.firstChild);
        rows[0].remove();
        Assert.equal(list.scrollTop, scrollAnchor ? 250 : 210, "at once");
        Assert.equal(list.scrollHeight, 1240, "its height at once");
        await frames();
        Assert.equal(list.scrollTop, scrollAnchor ? 250 : 210, "once drawn");
        list.scrollTop = 0;
        await frames();
        list.insertBefore(row(), list.firstChild);
        await frames();
        Assert.equal(list.scrollTop, 0, "what comes at the start is seen");
        list.remove();
    }
}, 30000);

/* Trees and nodes without a reference are collected, whatever goes first */
test("collected", async ({ tree, page }) => {
    const style = block({ height: 2 }, { background: "#ff0000" });
    const inline = new DisplayStyle({ display: "inline" });
    /* A box in a text : the tree keeps the texts that have one */
    const atom = new DisplayStyle({ display: "inline-block", layout: { width: 5, height: 5 } });

    for (let round = 0; round < 20; round++) {
        const canvas = new Canvas(50, 50);
        const other = new DisplayTree(canvas);

        for (let i = 0; i < 100; i++) {
            other.root.appendChild(element(style, ["text ", element(inline, ["span"]), element(style)]));
            other.root.appendChild(element(style, [element(style, ["a box ", element(atom), " in a text"])]));
        }

        if (round % 2) {
            page.appendChild(element(style, ["kept for a while"]));
            document.canvas.add(canvas);
            await frames();
            canvas.removeFromParent();
            page.lastChild.remove();
        } else {
            other.flush();
        }
    }

    const last = element(block({ height: 20 }, { background: "#0000ff" }), ["still there"]);

    page.appendChild(last);

    const at = await readScreen();

    assertColor(at(390, 10), BLUE, "the tree that stays");
    /* Slow with a collector that is made to run all the time (JS_GC_ZEAL) */
}, 120000);

/* The JS object of a node is small, what it has isn't : V8 is told, or it keeps the ones that were dropped */
test("dropped nodes are collected for what they weigh", async ({ tree, page }) => {
    const style = block({ height: 10 }), made = [];

    for (let round = 0; round < 100; round++) {
        const holder = element(style);

        for (let i = 0; i < 200; i++) {
            holder.appendChild(element(style, ["some text"]));
        }

        page.appendChild(holder);
        made.push(new WeakRef(holder));
        await frames();
        holder.remove();
    }

    const left = made.filter((ref) => ref.deref() !== undefined).length;

    Assert.equal(left < 80, true, `${left} of 100 are still there`);
}, 60000);


/* getBounds(true) and getOffset() : with what changed since the last frame */
test("where a node is, at once", async ({ page }) => {
    const box = element(block({ height: 30 })), inner = element(block({ height: 10 }));

    box.appendChild(inner);
    page.appendChild(box);
    near(box.getBounds(true).height, 30, "before any frame");

    for (let i = 1; i <= 20; i++) {
        box.setStyle(block({ height: 30 + i }));
        near(box.getBounds(true).height, 30 + i, `changed ${i} times`);
    }

    const next = element(block({ height: 10 }));

    page.appendChild(next);
    near(next.getOffset().top, 50, "under the other one");
    near(inner.getOffset(box).top, 0, "in the one around");
    near(next.getOffset(null).width, 400, "null is for no node");

    next.remove();
    Assert.equal(next.getBounds(true), null, "removed: no bounds");
    Assert.equal(next.getOffset(), null, "removed: no offset");
});


/* With --gc-interval=61 : a collection while a tree is made. Each canvas has a property of its own, or nothing is allocated then */
test("the root of a tree that was just made", async () => {
    for (let i = 0; i < 300; i++) {
        const canvas = new Canvas(10, 10);

        canvas[`own${i}`] = i;
        Assert.equal(new DisplayTree(canvas).root instanceof DisplayNode, true, `tree ${i}`);
    }
}, 60000);

})();
