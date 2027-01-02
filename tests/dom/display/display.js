/*
    What the display of a document has to do : the boxes of the elements are
    where the styles put them, painted as the styles say, follow the
    changes of the document, and the mouse events of their canvases become
    the ones of the DOM. Prints "DISPLAY <passed>/<checks>".

    Nidium displays the document (a DisplayTree, styled by Stylo) : what is asked of the boxes goes
    through place(), texts() and spanPlace(), which ask the node nidium has for an element.
*/
const symbolOf = (node, name) => {
    const symbol = Object.getOwnPropertySymbols(node).find((symbol) => symbol.description == name);

    return symbol === undefined ? undefined : node[symbol];
};
/* The box display.js has for an element a script draws : a field, an image, a <canvas>, a box that scrolls */
const boxOf = (node) => symbolOf(node, "box");
/* The node nidium displays a node of the document with */
const nodeOf = (node) => symbolOf(node, "display node");
/* The bar of a box that scrolls, as nidium shows it : null when it never had one */
const barOf = (node) => viewport.displayTree.scrollBarOf(nodeOf(node));
/* The canvas of the window : what gets the events of the mouse */
let viewport = null;
let screen = null;

/* Where the box of an element is in the window, as getDimensions() tells : null when it has none of its own */
function place(node) {
    const at = nodeOf(node);
    const bounds = at === undefined || !at.hasCanvas ? null : at.getBounds();

    return bounds === null ? null : { aleft: bounds.left, atop: bounds.top, width: bounds.width, height: bounds.height };
}

/*
    The texts of the box of an element (what it has of text and inline boxes between two blocks) :
    where the canvas of each is, where its text starts, its lines, the places of its atoms
    (left, top, width, height...), and the canvas an event of the mouse on it has as its target
*/
function texts(node) {
    return nodeOf(node).getRuns().map((run) => ({
        place: { aleft: run.left, atop: run.top, width: run.width, height: run.height },
        left: run.textLeft, top: run.textTop, lineCount: run.lineCount, height: run.textHeight,
        truncated: run.truncated, placeholders: run.placeholders, target: viewport
    }));
}

/* Where the text of an inline element is in the window : a part of the first text of |holder| */
function spanPlace(holder, node) {
    return nodeOf(node).getBounds();
}

/* The canvas an event of the mouse over an element is on : the one of the window, nidium finds the element from the place */
function target(node) {
    return viewport;
}

/* The cursor that is shown : the one of the window */
function cursorOn(canvas) {
    return viewport.cursor;
}

let passed = 0, checks = 0;

function frames(count) {
    return new Promise((done) => {
        const step = () => (--count <= 0 ? done() : requestAnimationFrame(step));

        requestAnimationFrame(step);
    });
}

async function draw() {
    await frames(4);
    screen = document.getScreenData();
}

function pixel(x, y) {
    const ratio = screen.width / innerWidth;
    const i = (Math.round(y * ratio) * screen.width + Math.round(x * ratio)) * 4;

    return `${screen.data[i]},${screen.data[i + 1]},${screen.data[i + 2]}`;
}

function rect(node) {
    const d = place(node);

    return d === null ? "no box" : `${d.aleft},${d.atop} ${d.width}x${d.height}`;
}

function check(what, value, expected) {
    checks++;

    if (value === expected) {
        passed++;
    } else {
        console.log(`  FAIL ${what}: ${value}, expected ${expected}`);
    }
}

window.addEventListener("load", async () => {
    try {
        const card = document.getElementById("card"), button = document.getElementById("btn");
        const long = document.getElementById("long"), checkbox = document.getElementById("cb");

        viewport = boxOf(document).canvas;

        await draw();
        check("flex container", pixel(5, 5), "30,60,200");
        check("flex item", pixel(50, 25), "255,255,255");
        check("flex item with its class", pixel(200, 25), "255,200,0");
        check("border", pixel(22, 72), "200,0,0");
        check("background", pixel(30, 80), "0,160,0");
        check("absolute box", pixel(380, 640), "128,0,128");
        check("background of the body", pixel(395, 150), "240,240,240");
        check("block with margin, border and padding", rect(card), "20,70 360x47");
        check("inline-block keeps the width of its content", place(button).width < 100, true);

        /* Text : a box that only has text is the canvas of its paragraph */
        const text = texts(long)[0];

        check("text on several lines", text.lineCount > 2, true);
        check("its box is as high", rect(long).endsWith(`x${Math.ceil(text.height)}`), true);
        check("an inline box is a part of the text", place(document.getElementById("bold")), null);

        const inl = document.getElementById("inl"), bold = document.getElementById("bold");
        const atom = document.getElementById("atom"), big = document.getElementById("big");
        /* The text of the box, as it is now */
        const run = () => texts(inl)[0];
        let leaf = run().place;
        /* Where the text of a span is, in the window */
        const span = (node) => {
            leaf = run().place;

            return spanPlace(inl, node);
        };
        const mark = span(document.getElementById("mark"));
        const kept = run().placeholders;
        const a = place(atom);
        const g = place(big);

        check("background of a span", pixel(mark.left + 1, mark.top + 2), "255,255,0");
        check("text is painted", pixel(g.aleft + 12, g.atop + 20), "0,0,255");
        check("an inline-block is in the line", a.aleft > mark.left && a.aleft - run().left == Math.round(kept[0])
                                                 && a.atop - run().top == Math.round(kept[1]), true);
        check("which has its size", `${kept[2]}x${kept[3]}`, `${a.width}x${a.height}`);
        check("the line is as high", leaf.height >= a.height, true);
        check("text that is cut", texts(document.getElementById("cut"))[0].truncated, true);

        /* The document changes */
        const extra = document.createElement("div");

        document.querySelector(".sel").classList.remove("sel");
        card.style.background = "rgb(0, 0, 255)";
        document.querySelector(".hidden").classList.remove("hidden");
        extra.style.cssText = "height: 20px; background: rgb(1, 2, 3)";
        document.body.insertBefore(extra, document.body.firstChild);
        await draw();
        check("inserted first", pixel(5, 5), "1,2,3");
        check("class removed", pixel(200, 45), "255,255,255");
        check("style attribute", pixel(30, 100), "0,0,255");
        check("display: none removed", rect(card), "20,90 360x65");
        extra.remove();
        await draw();
        check("removed", pixel(5, 5), "30,60,200");

        /* The mouse : what the canvases get from nidium */
        const mouse = (type, node, x, y) => viewport.fireEvent(type, { x, y, target: target(node), which: 1 });
        const b = place(button);
        const log = [];

        for (const type of ["pointerdown", "mousedown", "mouseup", "click", "mouseover", "mouseenter", "mouseout",
                            "mouseleave"]) {
            document.addEventListener(type, (ev) => log.push(`${type}:${ev.target.id || ev.target.localName}`), true);
        }

        button.addEventListener("click", () => {
            button.textContent = "Clicked";
        });

        mouse("mousemove", button, b.aleft + 5, b.atop + 5);
        await draw();
        check(":hover", pixel(b.aleft + 2, b.atop + 2), "200,0,0");
        check(":hover of the ancestors", document.body.matches(":hover"), true);
        mouse("mousedown", button, b.aleft + 5, b.atop + 5);
        await draw();
        check(":active", pixel(b.aleft + 2, b.atop + 2), "0,0,200");
        mouse("mouseup", button, b.aleft + 5, b.atop + 5);
        await draw();
        check("click listener", button.textContent, "Clicked");
        check("events", log.join(" "), "mouseover:btn mouseenter:html mouseenter:body mouseenter:btn pointerdown:btn "
                                       + "mousedown:btn mouseup:btn click:btn");

        const c = place(checkbox);

        mouse("mousemove", checkbox, c.aleft + 5, c.atop + 5);
        mouse("mousedown", checkbox, c.aleft + 5, c.atop + 5);
        mouse("mouseup", checkbox, c.aleft + 5, c.atop + 5);
        await draw();
        check("a click checks the box", checkbox.checked, true);
        check("which is painted", pixel(c.aleft + 6, c.atop + 6), "0,0,0");

        /* The mouse in the text : the span that is there */
        const at = span(bold);

        viewport.fireEvent("mousemove", { x: at.left + at.width / 2, y: at.top + at.height / 2, target: run().target, which: 0 });
        check("a span under the mouse", bold.matches(":hover") && inl.matches(":hover"), true);
        viewport.fireEvent("mousemove", { x: leaf.aleft + 2, y: at.top + at.height / 2, target: run().target, which: 0 });
        check("the text around it", !bold.matches(":hover") && inl.matches(":hover"), true);

        /* The cursor : the one of the element under the mouse, given to the canvas that is there */
        const entry = document.getElementById("field");
        const e = place(entry);

        bold.style.cursor = "pointer";
        viewport.fireEvent("mousemove", { x: at.left + at.width / 2, y: at.top + at.height / 2, target: run().target, which: 0 });
        await draw();
        check("the cursor of a span", cursorOn(run().target), "pointer");
        viewport.fireEvent("mousemove", { x: leaf.aleft + 2, y: at.top + at.height / 2, target: run().target, which: 0 });
        await draw();
        check("not the one of the text around it", cursorOn(run().target), "default");
        mouse("mousemove", entry, e.aleft + 5, e.atop + 5);
        await draw();
        check("the cursor of a text field", cursorOn(target(entry)), "text");
        mouse("mousemove", button, b.aleft + 5, b.atop + 5);
        await draw();
        check("the one of a button, and the field has no cursor anymore",
              `${cursorOn(target(button))} ${cursorOn(target(entry))}`, "default default");
        button.style.cursor = "grab";
        await draw();
        check("a cursor that changes under the mouse", cursorOn(target(button)), "grab");
        button.removeAttribute("style");
        bold.removeAttribute("style");
        viewport.fireEvent("mousemove", { x: leaf.aleft + 2, y: at.top + at.height / 2, target: run().target, which: 0 });
        await draw();

        /* The text changes : the atom follows, the box of a line that breaks is higher */
        bold.textContent = "a much bolder text";
        await draw();
        check("an atom follows its text", place(atom).aleft > a.aleft, true);
        inl.style.width = "120px";
        await draw();
        check("lines break around an atom", run().lineCount > 2 && place(inl).height == Math.ceil(run().height), true);
        bold.style.display = "block";
        await draw();
        check("an inline box that becomes a block", texts(inl).length == 2 && place(bold) !== null
                                                    && place(bold).width == 120, true);
        bold.style.display = "";
        await draw();
        check("and a part of the text again", texts(inl).length == 1 && place(bold) === null, true);

        /* {{{ The focus and the text fields : what nidium gets from the keyboard */
        const field = document.getElementById("field"), area = document.getElementById("area");
        const link = document.getElementById("link"), send = document.getElementById("send");
        const key = (keyCode, mods = {}) => {
            window.fireEvent("keydown", Object.assign({ keyCode }, mods));
            window.fireEvent("keyup", Object.assign({ keyCode }, mods));
        };
        const type = (char) => window.fireEvent("keypress", { char });
        /* The keys of the system : cmd for the commands and alt for the words on macOS, ctrl for both elsewhere */
        const mac = navigator.platform.toLowerCase().startsWith("mac");
        const COMMAND = mac ? { metaKey: true } : { ctrlKey: true }, WORD = mac ? { altKey: true } : { ctrlKey: true };
        const state = (control) => `${control.value}|${control.selectionStart},${control.selectionEnd}`;
        const seen = [];
        let clipboard = "";

        /* Not the clipboard of who runs the tests */
        document.setPasteBuffer = (text) => { clipboard = text; };
        document.getPasteBuffer = () => clipboard;

        for (const name of ["focusin", "focusout", "input", "change", "submit", "compositionend"]) {
            document.addEventListener(name, (ev) => {
                seen.push(`${name} ${ev.target.id}${ev.inputType ? " " + ev.inputType : ""}`);

                if (name == "submit") {
                    ev.preventDefault();
                }
            });
        }

        field.focus();
        check("focus()", document.activeElement === field && field.matches(":focus") && field.matches(":focus-visible")
                         && document.getElementById("form").matches(":focus-within"), true);
        check("the caret is after the value", state(field), "abc|3,3");

        type("d");
        type("👨‍👩‍👧");
        check("typed text", state(field), "abcd👨‍👩‍👧|12,12");
        key(8);
        check("backspace deletes a whole emoji", state(field), "abcd|4,4");
        key(37);
        key(37, { shiftKey: true });
        check("the arrows move the caret and select", state(field) + field.selectionDirection, "abcd|2,3backward");
        type("X");
        check("what is typed replaces the selection", state(field), "abXd|3,3");
        key(90, COMMAND);
        check("undo", state(field), "abcd|2,3");
        key(65, COMMAND);
        key(88, COMMAND);
        check("select all and cut", state(field) + clipboard, "|0,0abcd");
        key(86, COMMAND);
        key(86, COMMAND);
        check("paste", state(field), "abcdabcd|8,8");
        key(8, WORD);
        type("é");
        check("a word is deleted", state(field), "é|1,1");
        window._ontextedit({ val: "´", start: 1, length: 0 });
        check("a text that is composed", state(field), "é´|2,2");
        window._ontextedit({ val: "", start: 0, length: 0 });
        type("ê");
        check("and what it gives", state(field), "éê|2,2");
        check("the events of a field", seen.join(", "),
              "focusout cb, focusin field, input field insertText, input field insertText, input field deleteContentBackward, "
              + "input field insertText, input field historyUndo, input field deleteByCut, input field insertFromPaste, "
              + "input field insertFromPaste, input field deleteWordBackward, input field insertText, "
              + "input field insertCompositionText, input field insertCompositionText, compositionend field, "
              + "input field insertText");
        seen.length = 0;

        /* What is drawn : the selection behind the text, the caret after it */
        const shown = boxOf(field);
        /* Its text is after its border and its padding (1 and 2 pixels), in the middle of its height */
        const origin = () => {
            const at = shown.canvas.getDimensions(), paragraph = shown.field.paragraph;

            return { left: at.aleft + 3 - shown.field.x, top: at.atop + (at.height - paragraph.height) / 2, paragraph };
        };

        field.select();
        await draw();

        let from = origin();
        let glyphs = from.paragraph.rects(0, 2);
        let color = pixel(from.left + glyphs[0] + 1, from.top + glyphs[1] + 1).split(",").map(Number);

        check("the selection is drawn", color[0] < 200 && color[2] > 240, true);
        key(36);
        key(39);
        key(39);
        await draw();
        from = origin();

        const caret = from.paragraph.caret(2);

        check("the caret is drawn", pixel(from.left + caret[0], from.top + caret[1] + caret[2] / 2), "0,0,0");
        field.value = "a value that is much longer than its field";
        key(35);
        await draw();
        check("a field scrolls to its caret", shown.field.x > 100, true);
        field.value = "abc";
        type("!");
        seen.length = 0;

        /* Tab : the next element that takes the focus */
        key(9);
        check("the Tab key", document.activeElement === area && area.matches(":focus-visible"), true);
        check("a field that was left", seen.join(", "), "change field, focusout field, focusin area");
        mac ? key(38, COMMAND) : key(36, COMMAND);
        key(40);
        type("2");
        check("the caret goes down a line", state(area), "one\n2two|5,5");
        key(35);
        key(13);
        type("3");
        check("a line break", state(area), "one\n2two\n3|10,10");
        key(9);
        await draw();

        const ring = place(link);

        check("the outline of what has the focus", document.activeElement === link
              && pixel(ring.aleft - 2, ring.atop + ring.height / 2) == "255,0,255", true);
        key(9, { shiftKey: true });
        check("Tab with shift goes back", document.activeElement, area);

        /* The mouse : the focus, the caret, a word */
        const press = (node, x, y, type = "mousedown") => {
            const at = place(node);

            viewport.fireEvent(type, { x: at.aleft + x, y: at.atop + y, target: target(node), which: 1 });
        };

        press(field, 4, 10);
        press(field, 4, 10, "mouseup");
        check("a click gives the focus and puts the caret", document.activeElement === field && state(field) == "abc!|0,0", true);
        press(field, 6, 10);
        press(field, 6, 10, "mouseup");
        check("a second click selects the word", state(field), "abc!|0,3");
        /* At its right end : after its text */
        press(field, place(field).width - 4, 10);
        press(field, place(field).width - 4, 10, "mouseup");
        check("a press further isn't a third click : the caret goes there", state(field), "abc!|4,4");
        press(field, 4, 10);
        press(field, 4, 10, "mouseup");
        press(area, 4, 4);
        press(area, 140, 4, "mousemove");
        press(area, 140, 4, "mouseup");
        check("the mouse selects", state(area), "one\n2two\n3|0,3");
        press(inl, 2, 2);
        press(inl, 2, 2, "mouseup");
        check("a click elsewhere takes the focus away", document.activeElement, document.body);

        /* Keys that are clicks */
        seen.length = 0;
        field.focus();
        key(13);
        send.focus();
        key(32);
        check("Enter in a field and the space bar on a button submit", seen.filter((name) => name.startsWith("submit")).length, 2);
        /* }}} */

        /* {{{ What a box paints : gradients, shadows, images */
        const placeOf = (id) => place(document.getElementById(id));
        const rgb = (x, y) => pixel(x, y).split(",").map(Number);
        const img = document.getElementById("img");
        let where = placeOf("grad");

        await draw();

        const start = rgb(where.aleft + 2, where.atop + 10), end = rgb(where.aleft + 37, where.atop + 10);

        check("a gradient", start[0] > 220 && start[2] < 35 && end[0] < 35 && end[2] > 220, true);
        where = placeOf("shadow");
        check("a shadow around its box", pixel(where.aleft + 43, where.atop + 23), "0,255,0");
        check("not under it", pixel(where.aleft + 20, where.atop + 12), "255,255,255");
        check("a shadow inside", pixel(where.aleft + 20, where.atop + 2), "255,0,255");
        where = placeOf("bg");
        check("a background image, at the size it's given", pixel(where.aleft + 5, where.atop + 10) + " " + pixel(where.aleft + 35, where.atop + 10),
              "255,0,0 0,0,255");
        where = placeOf("img");
        check("an image keeps its proportions", `${where.width}x${where.height} ${img.naturalWidth}x${img.naturalHeight} ${img.complete}`,
              "40x20 4x2 true");
        check("and is drawn", pixel(where.aleft + 5, where.atop + 10) + " " + pixel(where.aleft + 35, where.atop + 10), "255,0,0 0,0,255");
        where = placeOf("round");
        check("an image that paints nothing else has its round corners", pixel(where.aleft + 5, where.atop + 10) + " " + pixel(where.aleft + 1, where.atop + 1),
              "255,0,0 240,240,240");
        where = placeOf("unseen");
        check("an image that is hidden isn't drawn", pixel(where.aleft + 5, where.atop + 10), "240,240,240");

        where = placeOf("sides");
        check("borders that differ", pixel(where.aleft + 6, where.atop + 10) + " " + pixel(where.aleft + 20, where.atop + 2)
              + " " + pixel(where.aleft + 38, where.atop + 10), "0,0,255 255,0,0 255,0,0");
        check("follow the round corners", pixel(where.aleft + 1, where.atop + 1) === pixel(where.aleft + 6, where.atop + 10), false);

        /* What a button has is in its middle */
        const tall = document.getElementById("tall");
        const label = texts(tall)[0].place;

        where = place(tall);
        check("the label of a button is in its middle", Math.abs((label.atop - where.atop) - (where.height - label.height) / 2) <= 1
              && label.height < 30 && where.height === 60, true);

        /* A box that scrolls what it has */
        const scroller = document.getElementById("scroller");
        const sizes = () => `${scroller.scrollTop} ${scroller.scrollHeight} ${scroller.clientHeight} ${scroller.clientWidth}`;
        let scrolls = 0;

        scroller.addEventListener("scroll", () => scrolls++);
        where = place(scroller);
        check("what a box scrolls", sizes(), "0 86 46 86");
        check("its top", pixel(where.aleft + 20, where.atop + 10), "0,255,255");
        scroller.scrollTop = 30;
        await draw();
        check("scrolled", sizes() + " " + pixel(where.aleft + 20, where.atop + 10), "30 86 46 86 255,255,0");
        check("it's clipped", pixel(where.aleft + 20, where.atop - 3) === "255,255,0", false);
        scroller.scrollTo({ top: 1000 });
        await draw();
        await draw();
        check("not further than its end", `${scroller.scrollTop} ${scrolls > 0}`, "40 true");
        /* Its bar is over what it scrolls, not a part of it : what the wheel can reach is what scrollTop can */
        check("its bar isn't what it scrolls",
              `${barOf(scroller) !== null} ${scroller.scrollHeight - scroller.clientHeight} ${boxOf(scroller) === undefined}`,
              "true 40 true");
        /* What it has out of the flow is placed in it, and scrolled with the rest */
        check("a box out of the flow in it", `${rect(document.getElementById("pin"))}`,
              `${where.aleft + 2 + 60},${where.atop + 2 + 10 - 40} 10x10`);
        document.getElementById("below").style.height = "20px";
        await draw();
        await draw();
        check("nor when what it has gets smaller", scroller.scrollTop, 10);
        /* All of it is seen : the bar it had, which isn't shown anymore, leaves nothing to scroll */
        document.getElementById("below").style.height = "5px";
        await draw();
        await draw();
        check("nothing to scroll once it's all seen",
              `${scroller.scrollTop} ${scroller.scrollHeight <= scroller.clientHeight}`, "0 true");
        document.getElementById("below").style.height = "20px";
        await draw();

        /* The bar and the mouse : it comes under it, its thumb is dragged, a press beside it is a page */
        const below = document.getElementById("below");
        const barWide = () => barOf(scroller).wide;
        const taken = [];
        const take = (ev) => taken.push(ev.type);

        below.style.height = "150px";
        scroller.scrollTop = 0;
        await draw();
        where = place(scroller);

        const onBar = (type, y) => viewport.fireEvent(type, {
            x: where.aleft + where.width - 5, y: where.atop + y, target: viewport, which: 1
        });

        for (const type of ["mousedown", "mouseup", "click"]) {
            scroller.addEventListener(type, take);
        }

        onBar("mousemove", 10);
        await draw();
        check("the bar comes under the mouse, wider",
              `${barOf(scroller).opacity} ${barWide()} ${barOf(scroller).top} ${barOf(scroller).size} ${viewport.cursor}`,
              "1 true 2 28 default");
        check("which is over the box", scroller.matches(":hover"), true);
        onBar("mousedown", 10);
        onBar("mousemove", 19);
        await draw();
        check("its thumb is dragged : half of its way", `${scroller.scrollTop} of ${scroller.scrollHeight - scroller.clientHeight}`,
              "70 of 140");
        onBar("mousemove", 300);
        await draw();
        check("not further than the end", scroller.scrollTop, 140);
        onBar("mouseup", 300);
        await draw();
        check("released out of it : it's not kept anymore", barWide(), false);
        onBar("mousemove", 5);
        onBar("mousedown", 5);
        onBar("mouseup", 5);
        await draw();
        check("a press above its thumb goes back by what is seen", scroller.scrollTop, 140 - Math.round(where.height * 0.9));
        check("the document got none of these", taken.join(","), "");
        globalThis._onmouseleave();
        await draw();
        check("the mouse out of the window is over nothing", `${barWide()} ${scroller.matches(":hover")}`, "false false");

        for (const type of ["mousedown", "mouseup", "click"]) {
            scroller.removeEventListener(type, take);
        }

        /* The box is resized while its bar is shown : the bar stays along its right edge, inside its border */
        scroller.scrollTop = 20;
        scroller.style.width = "120px";
        await draw();
        check("a box made wider keeps its bar on its right edge",
              `${barOf(scroller).left + barOf(scroller).width} ${barOf(scroller).offset} ${barOf(scroller).height}`,
              `${place(scroller).width - 2} 2 ${place(scroller).height - 4}`);
        scroller.style.width = "80px";

        below.style.height = "20px";
        await draw();
        scroller.scrollTop = 0;

        /*
            A box a script draws, that only moves : it isn't drawn again, but it is when its size, or
            how it shows its text, is another one
        */
        {
            const field = document.createElement("input"), shade = document.createElement("video");

            field.style.cssText = "position: absolute; left: 280px; top: 580px; width: 40px; height: 40px";
            shade.style.cssText = "position: absolute; left: 280px; top: 640px; width: 40px; height: 20px; background-image: linear-gradient(to right, rgb(255, 0, 0), rgb(255, 0, 0) 50%, rgb(0, 0, 255) 50%), url(missing.png)";
            document.body.append(field, shade);
            await frames(10);

            let drawn = 0;

            for (const node of [field, shade]) {
                boxOf(node).canvas.addEventListener("paint", () => drawn++);
            }

            field.style.left = shade.style.left = "300px";
            field.style.marginTop = "5px";
            await draw();
            check("a box that only moves isn't drawn again", drawn, 0);
            check("and is where it was moved", `${place(field).aleft} ${pixel(303, 650)} ${pixel(337, 650)}`, "300 255,0,0 0,0,255");
            check("what its style says is the new one", `${getComputedStyle(field).left} ${getComputedStyle(field).marginTop}`, "300px 5px");

            shade.style.width = "80px";
            await draw();
            check("one of another size is", `${drawn > 0} ${pixel(337, 650)} ${pixel(377, 650)}`, "true 255,0,0 0,0,255");

            drawn = 0;
            field.style.caretColor = "red";
            await draw();
            check("and one that shows its text another way", drawn > 0, true);
            field.remove();
            shade.remove();
        }

        /* Selectors, where nothing is displayed : what changes there is known at once */
        {
            const other = document.implementation.createHTMLDocument("other"), fragment = document.createDocumentFragment();
            const loose = document.createElement("div");
            const names = (list) => [...list].map((node) => node.className).join(",");

            for (const root of [fragment, loose, other.body]) {
                const kind = root === fragment ? "a fragment" : root === loose ? "an element out of the document" : "another document";
                const doc = root.ownerDocument;
                const one = doc.createElement("p"), two = doc.createElement("p"), field = doc.createElement("input");

                one.className = "one";
                two.className = "two";
                check(`nothing is in ${kind} yet`, root.querySelector("p"), null);
                root.append(one, two);
                two.append(field);
                check(`the selectors of ${kind}`, names(root.querySelectorAll("p, .one + p")), "one,two");
                check(`:has() in ${kind}`, names(root.querySelectorAll("p:has(input:enabled)")), "two");
                field.disabled = true;
                root.insertBefore(two, one);
                check(`a change in ${kind}`, names(root.querySelectorAll("p")) + field.matches(".two:first-child > :disabled"), "two,onetrue");
                one.remove();
                check(`a removal in ${kind}`, names(root.querySelectorAll("p")) + one.matches("p:not(div p)"), "twotrue");
                check(`closest() in ${kind}`, field.closest("p") === two && field.closest("section") === null, true);

                if (root === loose) {
                    document.body.append(root);
                } else {
                    loose.append(two);
                }

                check(`moved from ${kind}`, root === loose ? field.matches("body > div input") : root.querySelector("p") === null && two.matches("div > p"), true);
                loose.remove();
                loose.textContent = "";
            }

            const deep = document.createElement("div");

            deep.innerHTML = '<ul><li><b class="x">a</b></li></ul>';

            const copy = deep.cloneNode(true).firstChild.firstChild.firstChild;

            copy.append(document.createElement("i"));
            check("a cloned tree, from the inside", copy.matches("div > ul b:has(i)") && copy.firstElementChild.closest("ul") !== null, true);
            check("the style attribute, before a frame", (copy.style.top = "1px", copy.matches("[style*='top']")), true);
            check("a selector that isn't one", (() => { try { copy.matches("::"); } catch (e) { return e.name; } })(), "SyntaxError");
        }

        /* The label of a button is in its middle, the text of a <select> at its start ; a padding in percents is one of its layout */
        {
            const holder = document.createElement("div");

            holder.style.cssText = "position: absolute; left: 0; top: 0; width: 200px; height: 200px; background: rgb(255, 255, 255)";
            holder.innerHTML = '<input type="button" value="MM"/><select><option>MM</option></select><input value="MM"/>';
            document.body.append(holder);

            /* The first and the last columns of a control that have something of its text */
            const inked = (node) => {
                const at = place(node), columns = [];

                for (let x = 3; x < at.width - 3; x++) {
                    for (let y = 6; y < at.height - 6; y += 0.5) {
                        if (rgb(at.aleft + x, at.atop + y)[0] < 128) {
                            columns.push(x);
                            break;
                        }
                    }
                }

                return [columns[0], at.width - 1 - columns[columns.length - 1]];
            };

            for (const [i, node] of [...holder.childNodes].entries()) {
                node.style.cssText = `position: absolute; left: 0; top: ${i * 50}px; width: 160px; height: 40px; color: black; background: white; border: 0`
                                     + (i === 2 ? "; padding: 0 0 0 25%" : "; padding: 0 10px");
            }

            await draw();

            const [button, select, field] = [...holder.childNodes].map(inked);

            check("the label of a button is in its middle", Math.abs(button[0] - button[1]) <= 2 && button[0] > 40, true);
            check("the text of a <select> is at its start", select[0] >= 10 && select[0] <= 13, true);
            check("a padding in percents of a field", field[0] >= 50 && field[0] <= 53, true);
            holder.remove();
            await draw();
        }

        /*
            What nidium paints itself (gradients, images), next to the same thing in the canvas of a script (the one of a
            <video> : node.paintBox()). A picture that doesn't exist, under the others, shows nothing.
        */
        {
            const gradients = [
                "background-image: linear-gradient(red, blue)",
                "background-image: linear-gradient(30deg, red, lime 20%, blue 70px); border-radius: 12px",
                "background-image: linear-gradient(to top right, red, rgba(0, 0, 255, 0.3)); border: 3px solid black",
                "background-image: linear-gradient(to left, red 0 30%, blue 30% 60%, lime 0); background-origin: border-box; border: 4px solid rgba(0, 0, 0, 0.2)",
                "background-image: linear-gradient(red, blue); background-size: 15px 10px; border-radius: 50%",
                "background-image: linear-gradient(red, blue); background-size: 50% 12px; background-repeat: no-repeat; background-position: right 5px bottom 3px",
                "background-image: linear-gradient(red, blue); background-clip: content-box; padding: 6px 4px; border: 2px solid black; border-radius: 10px",
                "background-image: linear-gradient(90deg, red, transparent), linear-gradient(blue, lime); background-size: 20px auto, auto; background-repeat: repeat-y, repeat",
                "background-image: conic-gradient(from 30deg at 30% 60%, red -10%, lime, blue 400deg); border-radius: 12px",
                "background-image: radial-gradient(circle at 20% 30%, red, lime 30px, blue)",
                "background-image: radial-gradient(closest-side at 30px 20px, red, blue)",
                "background-image: radial-gradient(circle closest-corner at 30px 20px, red, blue)",
                "background-image: radial-gradient(20px 10px at right 20px top 15px, red, blue 90%, lime)",
                "background-image: linear-gradient(currentcolor, oklch(0.7 0.1 200)); color: rgb(10, 200, 30); box-shadow: inset 0 0 6px black",
                "background-color: yellow; background-image: linear-gradient(rgba(255, 0, 0, 0.5), transparent); outline: 2px solid black",
                "background-image: linear-gradient(red, blue); visibility: hidden",
                "background-image: repeating-linear-gradient(45deg, red 0 10px, blue 10px 20px); border-radius: 12px",
                "background-image: repeating-radial-gradient(circle at 20px 20px, red 5px, blue 15px)"
            ];
            const pictures = [
                "", "object-fit: contain", "object-fit: cover; object-position: 20% 80%", "object-fit: none; object-position: right 3px bottom 4px",
                "object-fit: scale-down; padding: 4px 8px; border: 2px solid black", "border-radius: 14px; border: 2px solid red",
                "border-radius: 50%; background-color: lime; object-fit: contain", "visibility: hidden"
            ];
            const make = (style, name, left, top, more) => {
                const node = document.createElement(name);

                if (name === "img") {
                    node.src = "pixels.png";
                }

                node.style.cssText = `position: absolute; left: ${left}px; top: ${top}px; width: 80px; height: 50px; box-sizing: border-box; ${style}`;

                if (more) {
                    const image = node.style.backgroundImage;

                    node.style.backgroundImage = `${image && image !== "none" ? `${image}, ` : ""}url(missing.png)`;
                }

                sheet.append(node);

                return node;
            };
            /*
                Whether the 90x60 pixels around two boxes are the same, but for some pixels along round corners :
                one shape or a clip don't smooth them the same way
            */
            const differ = (left, top, other) => {
                const ratio = screen.width / innerWidth;
                let most = 0, count = 0;

                for (let y = 0; y < 60 * ratio; y++) {
                    for (let x = 0; x < 90 * ratio; x++) {
                        const line = (Math.round((top - 5) * ratio) + y) * screen.width;
                        const one = (line + Math.round((left - 5) * ratio) + x) * 4, two = (line + Math.round((other - 5) * ratio) + x) * 4;

                        let own = 0;

                        for (let i = 0; i < 3; i++) {
                            own = Math.max(own, Math.abs(screen.data[one + i] - screen.data[two + i]));
                        }

                        most = Math.max(most, own);
                        count += own > 3 ? 1 : 0;
                    }
                }

                return most <= 3 || (most <= 80 && count <= 160 * ratio) ? "same" : `${count} pixels, up to ${most}`;
            };
            const sheet = document.createElement("div");

            sheet.style.cssText = "position: absolute; left: 0; top: 0; width: 400px; height: 700px; background-color: white";
            document.body.append(sheet);

            for (const [name, list] of [["div", gradients], ["img", pictures]]) {
                const made = list.map((style, i) => {
                    const left = 10 + (i % 2) * 200, top = 10 + (i >> 1) * 70;

                    return { style, left, top, own: make(style, name, left, top, false),
                             other: make(style, name === "div" ? "video" : name, left + 95, top, true) };
                });

                await frames(10);
                await draw();

                for (const { style, left, top, own, other } of made) {
                    const drawn = [own, other].map((node) => boxOf(node) !== undefined).join(" ");
                    const most = differ(left, top, left + 95);

                    check(`${name} drawn the same: ${style}`, `${drawn} ${most}`, `false ${name === "div"} same`);
                    check(`and something is: ${style}`, pixel(left + 40, top + 25) !== "255,255,255", !/hidden|no-repeat|right 3px/.test(style));
                }

                sheet.textContent = "";
            }

            /* What the two do the same way, and is right : colors premultiplied, a part of a picture that is shrunk, a blur that is */
            const lines = document.createElement("canvas"), ctx = lines.getContext("2d");

            lines.width = lines.height = 400;
            ctx.fillStyle = "#fff";
            ctx.fillRect(0, 0, 400, 400);
            ctx.fillStyle = "#000";

            for (let x = 0; x < 400; x += 7) {
                ctx.fillRect(x, 0, 3, 400);
            }

            sheet.innerHTML = `
                <div style="position: absolute; left: 0; top: 0; width: 100px; height: 20px; background-image: linear-gradient(90deg, red, transparent)"></div>
                <img src="${lines.toDataURL()}" style="position: absolute; left: 0; top: 30px; width: 40px; height: 30px; object-fit: cover"/>
                <div style="position: absolute; left: 0; top: 100px; width: 100px; height: 100px; background: black"></div>
                <div style="position: absolute; left: 0; top: 100px; width: 800px; height: 400px; transform-origin: 0 0; transform: scale(0.25); backdrop-filter: blur(16px)"></div>`;
            await frames(10);
            await draw();

            const close = (x, y, color) => pixel(x, y).split(",").every((value, c) => Math.abs(value - color[c]) <= 4);

            check("from red to transparent", close(50, 10, [255, 128, 128]), true);

            const across = Array.from({ length: 30 }, (_, i) => +pixel(5 + i, 45).split(",")[0]);

            check("a part of a picture, 10 times smaller", Math.max(...across) - Math.min(...across) < 200, true);
            check("a blur in what is shrunk", `${close(85, 150, [0, 0, 0])} ${close(100, 150, [0, 0, 0])} ${close(100, 150, [255, 255, 255])} ${close(115, 150, [255, 255, 255])}`,
                  "true false false true");
            sheet.textContent = "";

            /* Another image, another place for it, then none */
            const image = make("object-fit: contain", "img", 10, 10, false);

            await frames(10);
            await draw();

            /* 4x2 pixels in a box of 80x50 : 5 points are left over it and under it */
            const before = pixel(20, 12), inside = pixel(35, 25);

            image.style.objectFit = "fill";
            await draw();
            check("an image shown another way is drawn again", `${before} ${pixel(20, 12) !== before} ${inside !== "255,255,255"}`, "255,255,255 true true");
            image.removeAttribute("src");
            await draw();
            check("an image without src shows nothing", pixel(35, 25), "255,255,255");

            /* Pictures in a background : 4x2 pixels, red then blue */
            const shown = async (style, ...at) => {
                const node = make(`background-image: url(pixels.png); ${style}`, "div", 10, 10, false);

                await frames(10);
                await draw();

                const names = { "255,0,0": "red", "0,0,255": "blue", "255,255,255": "white", "0,255,0": "lime" };
                const seen = at.map(([x, y]) => names[pixel(10 + x, 10 + y)] || pixel(10 + x, 10 + y)).join(" ");

                node.remove();

                return seen;
            };

            check("a picture stretched", await shown("background-size: 100% 100%", [10, 5], [25, 45], [55, 5], [70, 45]), "red red blue blue");
            check("contain, not repeated : 80x40 at the top",
                  await shown("background-size: contain; background-repeat: no-repeat", [10, 30], [70, 30], [10, 47], [70, 47]), "red blue white white");
            check("cover, on the right : 100x50, its left is cut",
                  await shown("background-size: cover; background-position: right", [3, 25], [12, 25], [48, 25], [70, 45]), "red red blue blue");
            check("one side given : 40x20, in the middle",
                  await shown("background-size: 40px; background-repeat: no-repeat; background-position: center", [10, 25], [30, 25], [50, 25], [30, 10], [70, 25]),
                  "white red blue white white");
            check("the other one : 20x10, repeated in a line",
                  await shown("background-size: auto 10px; background-repeat: repeat-x", [5, 5], [15, 5], [25, 5], [35, 5], [5, 20]), "red blue red blue white");
            check("inside the borders and the paddings, in round corners",
                  await shown("background-size: 100% 100%; background-repeat: no-repeat; background-origin: content-box; background-clip: content-box;"
                              + "padding: 10px; border-radius: 4px", [5, 25], [20, 25], [60, 25]), "white red blue");
            check("over the color, under a gradient",
                  await shown("background-image: linear-gradient(red, red), url(pixels.png); background-repeat: no-repeat; background-color: lime;"
                              + "background-size: 10px 10px, 40px 20px", [5, 5], [12, 5], [30, 5], [60, 40]), "red red blue lime");
            check("hidden, nothing", await shown("background-size: 100% 100%; visibility: hidden", [10, 5]), "white");

            /* Two boxes, one picture : and the one of the window */
            const twice = [0, 1].map((i) => make("background: url(pixels.png) 0 0 / 100% 100%", "div", 10 + i * 100, 10, false));

            await frames(10);
            await draw();
            check("one picture in two boxes", twice.map((node, i) => pixel(20 + i * 100, 20)).join(" "), "255,0,0 255,0,0");
            sheet.remove();

            const own = document.body.style.cssText;

            document.body.style.background = "url(pixels.png) 0 0 / 100% 100% no-repeat";
            await frames(10);
            await draw();
            check("the one of the body is the one of the window", `${pixel(3, innerHeight - 60)} ${pixel(innerWidth - 3, innerHeight - 60)}`,
                  "255,0,0 0,0,255");
            document.body.style.cssText = own;
            await draw();
            check("then not anymore", pixel(innerWidth - 3, innerHeight - 60) !== "0,0,255", true);
        }

        /* A box that scrolls and isn't in the document anymore : nothing keeps it, and it's followed again if it comes back */
        {
            const panel = document.createElement("div"), inside = document.createElement("div");

            panel.style.cssText = "position: absolute; left: 280px; top: 580px; width: 60px; height: 50px; overflow: auto";
            inside.style.height = "200px";
            panel.append(inside);
            document.body.append(panel);
            await draw();
            panel.scrollTop = 100;
            await draw();
            check("a box that scrolls", `${panel.scrollTop} ${barOf(panel).opacity}`, "100 1");

            const gone = [];

            for (let i = 0; i < 20; i++) {
                const other = document.createElement("div");

                other.style.cssText = "width: 10px; height: 10px; overflow: auto";
                document.body.append(other);
                gone.push(other);
            }

            await draw();
            gone.forEach((other) => other.remove());

            const refs = gone.map((other) => new WeakRef(other));

            gone.length = 0;
            panel.remove();
            await draw();

            /* Garbage until major collections come by themselves : the last one made can be kept by the stack */
            let left = 20;

            for (let i = 0, hold = []; i < 400 && left > 2; i++) {
                hold.push(Array.from({ length: 20000 }, (unused, j) => ({ j, list: [j] })));

                if (hold.length > 20) {
                    hold.shift();
                }

                if (i % 10 === 9) {
                    await frames(1);
                    left = refs.filter((ref) => ref.deref() !== undefined).length;
                }
            }

            check("is forgotten once removed", left <= 2, true);
            document.body.append(panel);
            await draw();
            panel.scrollTop = 1000;
            await draw();
            check("put back, it's kept in its limits", panel.scrollTop, 150);
            inside.style.height = "90px";
            await draw();
            check("which follow what it has", panel.scrollTop, 40);

            /* What was just added counts, and what nothing moved isn't told */
            const added = document.createElement("div");
            let told = 0;

            added.style.height = "100px";
            panel.append(added);
            panel.scrollTop = 1000;
            await draw();
            check("to the end of what was just added", panel.scrollTop, 140);
            panel.addEventListener("scroll", () => told++);
            panel.scrollTop = 140;
            await draw();
            check("a place it's already at isn't an event", told, 0);
            panel.scrollTop = 139;
            await draw();
            check("another one is", told, 1);

            /* Its canvas goes and comes : it's another one, scrolled the same */
            panel.style.display = "none";
            await draw();
            check("hidden, it scrolls nothing", `${panel.scrollTop} ${panel.scrollHeight} ${barOf(panel)}`, "0 0 null");
            panel.style.display = "";
            await draw();
            check("shown again, it's where it was", `${panel.scrollTop} ${told}`, "139 1");
            panel.style.backgroundImage = "url(missing.png)";
            await draw();
            check("a picture in its background changes nothing", panel.scrollTop, 139);
            panel.scrollTop = 100;
            await draw();
            check("and it has its bar", `${panel.scrollTop} ${barOf(panel).opacity} ${told}`, "100 1 2");
            panel.style.backgroundImage = "";
            await draw();
            check("nor without it", panel.scrollTop, 100);
            /* What comes after what it has goes under its bar */
            panel.scrollTop = 20;
            await draw();

            const bar = pixel(280 + 54, 580 + 12), last = document.createElement("div");

            last.style.cssText = "position: absolute; left: 0; top: 0; width: 60px; height: 190px; background: rgb(255, 0, 0)";
            panel.append(last);
            await draw();
            check("under its bar", `${bar !== "255,255,255"} ${pixel(290, 595)} ${pixel(280 + 54, 580 + 12)}`, "true 255,0,0 140,0,0");
            last.remove();
            panel.style.overflow = "hidden";
            await draw();
            check("it doesn't scroll anymore", `${panel.scrollTop} ${barOf(panel)}`, "0 null");
            panel.remove();
        }

        /*
            A list that scrolls : the frame doesn't go through the rows that are out of what it shows, which are
            still where they should be for who asks, drawn when they come, and found under the mouse
        */
        {
            const list = document.createElement("div");
            const squares = [];

            list.style.cssText = "position: absolute; left: 280px; top: 580px; width: 100px; height: 60px; overflow: auto; background: rgb(255, 255, 255)";

            for (let i = 0; i < 12; i++) {
                const row = document.createElement("div"), square = document.createElement("div");

                row.style.cssText = "height: 30px";
                /* A shadow : something of it is drawn out of its box */
                square.style.cssText = `width: 20px; height: 20px; margin: 5px; background: rgb(${i * 20}, 0, 200); box-shadow: 0 0 2px rgb(${i * 20}, 0, 200)`;
                row.appendChild(square);
                list.appendChild(row);
                squares.push(square);
            }

            document.body.appendChild(list);
            await draw();
            where = place(list);

            const top = (node) => Math.round(place(node).atop - where.atop);
            let clicked = null;

            list.addEventListener("click", (event) => { clicked = squares.indexOf(event.target); });

            check("a row in sight", `${pixel(where.aleft + 15, where.atop + 15)} ${top(squares[0])}`, "0,0,200 5");
            check("rows that were never in sight are where they should be", `${top(squares[10])} ${top(squares[11])} ${list.scrollHeight}`, "305 335 360");

            list.scrollTop = 240;
            await draw();
            check("rows scrolled to are drawn", `${pixel(where.aleft + 15, where.atop + 15)} ${pixel(where.aleft + 15, where.atop + 45)}`, "160,0,200 180,0,200");
            check("the ones scrolled out are where they should be", `${top(squares[0])} ${top(squares[7])} ${top(squares[8])}`, "-235 -25 5");

            viewport.fireEvent("mousedown", { x: where.aleft + 15, y: where.atop + 15, target: viewport, which: 1 });
            viewport.fireEvent("mouseup", { x: where.aleft + 15, y: where.atop + 15, target: viewport, which: 1 });
            check("what is under the mouse is the row that is drawn there", clicked, 8);

            /* Something of a row that is out of sight comes into what is shown */
            squares[0].style.position = "relative";
            squares[0].style.top = "250px";
            squares[0].style.left = "50px";
            await draw();
            check("an element moved into what is shown, its row out of it", `${pixel(where.aleft + 65, where.atop + 25)} ${top(squares[0])}`, "0,0,200 15");

            squares[0].style.top = "0px";
            squares[0].style.left = "0px";
            list.appendChild(document.createElement("div")).style.cssText = "height: 30px";
            await draw();
            check("moved back, and a row more to scroll", `${pixel(where.aleft + 65, where.atop + 25)} ${list.scrollHeight}`, "255,255,255 390");

            list.scrollTop = 0;
            await draw();
            check("scrolled back", `${pixel(where.aleft + 15, where.atop + 15)} ${top(squares[0])} ${top(squares[11])}`, "0,0,200 5 335");
            list.remove();
            await draw();
        }

        /*
            The rounded corners of a <canvas> cut what it shows, however it's drawn : a surface, a record, WebGL, on the
            window, in a transform, translucent, or in the texture of what moves
        */
        {
            const holder = document.createElement("div");

            holder.style.cssText = "position: absolute; left: 10px; top: 400px; width: 380px; height: 100px; background: rgb(255, 255, 255)";
            document.body.appendChild(holder);

            const at = (node) => {
                const box = node.getBoundingClientRect(), white = (x, y) => (pixel(box.left + x, box.top + y) === "255,255,255" ? "." : "#");

                return `${white(2, 2)}${white(37, 2)}${white(2, 37)}${white(37, 37)}${white(20, 2)}${white(2, 20)}${white(20, 20)}`;
            };
            const results = [], both = [];

            const kinds = [["2d", {}], ["2d", { record: true }]];

            /* (without ANGLE, WebGL is drawn on the window by a program of OpenGL, which isn't clipped) */
            if (document.createElement("canvas").getContext("webgl2") !== null) {
                kinds.push(["webgl", {}]);
            }

            for (const [kind, options] of kinds) {
                for (const style of ["", "opacity: 0.6", "transform: translateX(0.5px) scale(1.001)", "border-radius: 50%", "border-radius: 0",
                                     "border: 4px solid rgb(0, 0, 255)", "width: 30px; height: 30px; padding: 5px"]) {
                    const canvas = document.createElement("canvas");

                    canvas.width = canvas.height = 80;
                    canvas.style.cssText = `position: absolute; left: 20px; top: 20px; width: 40px; height: 40px; box-sizing: ${style.includes("border:") ? "border-box" : "content-box"}; border-radius: 14px; ${style}`;
                    holder.appendChild(canvas);

                    const ctx = canvas.getContext(kind, options);

                    if (kind === "2d") {
                        ctx.fillStyle = "rgb(200, 0, 0)";
                        ctx.fillRect(0, 0, 80, 80);
                    } else {
                        ctx.clearColor(0.8, 0, 0, 1);
                        ctx.clear(ctx.COLOR_BUFFER_BIT);
                    }

                    await draw();
                    results.push(at(canvas));

                    if (style === "") {
                        /* Its radius alone changes */
                        canvas.style.borderRadius = "0";
                        await draw();
                        both.push(at(canvas));
                        canvas.style.borderRadius = "14px";
                        await draw();
                        both.push(at(canvas));

                        /* What moves as a whole */
                        const moves = holder.animate([{ transform: "translateY(0px)" }, { transform: "translateY(0.01px)" }], { duration: 5000 });

                        await frames(12);
                        await draw();
                        both.push(at(canvas));
                        moves.cancel();
                    }

                    canvas.remove();
                }
            }

            const cut = "....###", whole = "#######";

            check("the corners of a <canvas> are cut", results.join(" "),
                  Array(kinds.length).fill([cut, cut, cut, cut, whole, cut, "......#"].join(" ")).join(" "));
            check("... again when they change, and in what moves", both.join(" "), Array(kinds.length).fill(`${whole} ${cut} ${cut}`).join(" "));
            holder.remove();
        }

        /* An <svg> : drawn from its markup at the size of its box, again when what it has changes */
        {
            const holder = document.createElement("div");

            holder.style.cssText = "position: absolute; left: 270px; top: 580px; width: 125px; height: 60px; display: flex; flex-direction: row; align-items: flex-start; background: rgb(255, 255, 255); color: rgb(0, 0, 255)";
            holder.innerHTML = '<svg id="vec" viewBox="0 0 10 10" width="40" height="40"><rect id="vecrect" width="10" height="10" fill="rgb(255, 0, 0)"/><circle cx="5" cy="5" r="2" fill="currentColor"/></svg>'
                               + '<svg id="vecwide" viewBox="0 0 20 10" style="width: 60px; margin-left: 5px"><rect width="20" height="10" fill="rgb(0, 128, 0)"/></svg>';
            document.body.appendChild(holder);
            await draw();
            where = place(holder);

            const vec = document.getElementById("vec"), inside = document.getElementById("vecrect"), wide = document.getElementById("vecwide");
            const size = (node) => `${place(node).width}x${place(node).height}`;

            check("an <svg> draws its markup, with the color of the element for currentColor",
                  `${pixel(where.aleft + 5, where.atop + 5)} ${pixel(where.aleft + 20, where.atop + 20)}`, "255,0,0 0,0,255");
            check("its size is its attributes, or the proportions of its viewBox", `${size(vec)} ${size(wide)}`, "40x40 60x30");
            check("sharp at any size : the edge of what is drawn", `${pixel(where.aleft + 46, where.atop + 15)} ${pixel(where.aleft + 104, where.atop + 15)}`,
                  "0,128,0 0,128,0");
            check("what it has is in the document, and has no box of its own",
                  `${vec.namespaceURI} ${inside.namespaceURI === vec.namespaceURI} ${boxOf(vec) === undefined} ${!nodeOf(inside).hasCanvas}`,
                  "http://www.w3.org/2000/svg true true true");

            inside.setAttribute("fill", "rgb(0, 255, 0)");
            holder.style.color = "rgb(255, 0, 255)";
            await draw();
            check("drawn again when what it has changes, or its color", `${pixel(where.aleft + 5, where.atop + 5)} ${pixel(where.aleft + 20, where.atop + 20)}`,
                  "0,255,0 255,0,255");

            const dot = document.createElementNS("http://www.w3.org/2000/svg", "rect");

            dot.setAttribute("width", "3");
            dot.setAttribute("height", "3");
            dot.setAttribute("fill", "rgb(0, 0, 0)");
            vec.appendChild(dot);
            await draw();
            check("and when something is added to it", pixel(where.aleft + 5, where.atop + 5), "0,0,0");
            dot.remove();
            await draw();
            check("or removed", pixel(where.aleft + 5, where.atop + 5), "0,255,0");

            /* A translucent color, however it's written : over the red of the first shape */
            {
                const half = [];

                inside.setAttribute("fill", "rgb(255, 0, 0)");

                for (const color of ["rgba(0, 0, 255, 0.6)", "rgb(0 0 255 / 60%)", "color(srgb 0 0 1 / 0.6)"]) {
                    holder.style.color = color;
                    await draw();
                    half.push(pixel(where.aleft + 20, where.atop + 20));
                }

                check("currentColor with an alpha", half.join(" "), "102,0,153 102,0,153 102,0,153");
            }

            /* A file of SVG is an image as another */
            const picture = document.createElement("img");

            picture.style.cssText = "width: 20px; height: 20px";
            picture.src = "data:image/svg+xml," + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 4 4"><rect width="4" height="4" fill="rgb(0, 0, 128)"/></svg>');
            holder.textContent = "";
            holder.appendChild(picture);
            await new Promise((done) => picture.addEventListener("load", done));
            await draw();
            check("an <img> of SVG", `${picture.naturalWidth}x${picture.naturalHeight} ${pixel(where.aleft + 10, where.atop + 10)}`, "4x4 0,0,128");
            holder.remove();
            await draw();
        }

        /* Children added to a box whose rules look at their place : they are all looked at again, once */
        const rows = document.getElementById("rows");

        await draw();

        for (let i = 0; i < 50; i++) {
            rows.appendChild(document.createElement("div"));
        }

        rows.insertBefore(document.createElement("div"), rows.firstChild);
        await draw();
        check("each has the style of its place", rect(rows).split(" ")[1],
              `${rect(rows).split(" ")[1].split("x")[0]}x${5 + 50 * 2}`);
        rows.textContent = "";

        /*
            An element whose style attribute changes at each frame : its style is the one it had with the
            new values, and its canvas is only told what changed
        */
        const mover = document.createElement("div");
        const moved = "position: absolute; left: 300px; top: 500px; width: 20px; height: 10px; "
                      + "background-color: rgb(1, 2, 3); opacity: 1";

        mover.setAttribute("style", moved);
        document.body.appendChild(mover);
        await draw();

        /* What is under where it goes, and a color over it */
        const under = pixel(215, 515), underBorder = pixel(202, 515);
        const blended = (color, alpha, over = under) => color.map((c, i) => c * alpha + over.split(",")[i] * (1 - alpha));
        const close = (color, expected) => color.split(",").every((c, i) => Math.abs(c - expected[i]) <= 2);

        mover.style.left = "310px";
        mover.style.top = "510px";
        await draw();
        check("moved by its style attribute", `${rect(mover)} ${pixel(320, 515)}`, "310,510 20x10 1,2,3");
        check("which is its computed style", `${getComputedStyle(mover).left} ${getComputedStyle(mover).width}`, "310px 20px");
        mover.style.width = "30px";
        mover.style.height = "2em";
        await draw();
        check("resized, and painted as big", `${rect(mover)} ${pixel(337, 510 + parseFloat(getComputedStyle(mover).fontSize) * 2 - 3)}`,
              `310,510 30x${parseFloat(getComputedStyle(mover).fontSize) * 2} 1,2,3`);
        mover.style.left = "50%";
        mover.style.height = "10px";
        mover.style.backgroundColor = "rgb(9, 8, 7)";
        await draw();
        check("a percentage, another color", `${rect(mover)} ${pixel(215, 515)}`, "200,510 30x10 9,8,7");
        mover.style.opacity = "0.5";
        await draw();
        check("translucent", close(pixel(215, 515), blended([9, 8, 7], 0.5)), true);
        /* What a translucent box draws over itself is translucent as a whole : its background isn't seen through its border */
        mover.style.border = "4px solid rgb(0, 0, 200)";
        mover.style.backgroundColor = "rgb(200, 0, 0)";
        await draw();
        check("translucent as a whole", `${close(pixel(202, 515), blended([0, 0, 200], 0.5, underBorder))} ${close(pixel(215, 515), blended([200, 0, 0], 0.5))}`,
              "true true");
        mover.style.opacity = "1";
        /* What can't be told from the values alone is computed as before */
        mover.setAttribute("style", moved + "; --wide: 44px");
        await draw();
        mover.style.width = "var(--wide)";
        await draw();
        check("a variable", rect(mover), "300,500 44x10");
        mover.setAttribute("style", moved + "; background: rgb(0, 9, 0)");
        await draw();
        mover.setAttribute("style", moved.replace("1, 2, 3", "200, 0, 0") + "; background: rgb(0, 9, 0)");
        await draw();
        check("a declaration that another one wins over", pixel(310, 505), "0,9,0");
        mover.setAttribute("style", moved);
        mover.className = "stuck";
        await draw();
        mover.style.left = "320px";
        await draw();
        check("a rule that is important", rect(mover), "350,500 20x10");
        mover.className = "";
        await draw();
        check("without it", rect(mover), "320,500 20x10");
        mover.style.position = "static";
        await draw();
        before = rect(mover);
        mover.style.left = "10px";
        await draw();
        check("nothing for a box that is static", rect(mover), before);
        mover.remove();

        /* Parts of a field that have a look of their own */
        area.value = "one two";
        area.textFormats = [{ start: 0, end: 3, background: "rgb(0, 255, 0)", bold: true }, { start: 4, end: 2 },
                            { start: 4, end: 99, color: "red", size: 20 }];
        await draw();
        where = place(area);

        let green = false;

        for (let x = 0; x < 30 && !green; x++) {
            green = pixel(where.aleft + x, where.atop + 12) === "0,255,0";
        }

        check("the formats of a field", `${area.textFormats.length} ${area.textFormats[0].bold} ${area.textFormats[1].size} ${green}`,
              "2 true 20 true");
        area.textFormats = null;
        await draw();
        green = false;

        for (let x = 0; x < 30 && !green; x++) {
            green = pixel(where.aleft + x, where.atop + 12) === "0,255,0";
        }

        check("and without them", `${area.textFormats.length} ${green}`, "0 false");

        /* {{{ <canvas> */
        const make = (attributes, style) => {
            const element = document.createElement("canvas");

            for (const name in attributes) {
                element.setAttribute(name, attributes[name]);
            }

            element.style.cssText = `position: absolute; left: 300px; ${style}`;
            document.body.appendChild(element);

            return element;
        };
        const alpha = (ctx, x, y) => Array.from(ctx.getImageData(x, y, 1, 1).data).join(",");

        /* A bitmap of 20 by 10 pixels in a box of 100 by 50 */
        const bitmap = make({ width: 20, height: 10 }, "top: 300px; width: 100px; height: 50px; border: 2px solid rgb(0, 0, 0); "
                                                      + "padding: 3px; background: rgb(255, 255, 255)");
        const natural = make({ width: 40, height: 30 }, "top: 0");
        const unsized = make({}, "top: 0");
        const ratio = make({ width: 40, height: 30 }, "top: 0; width: 80px");

        await draw();
        check("a <canvas> has the size of its bitmap", `${rect(natural)} | ${rect(unsized)} | ${rect(ratio)}`,
              "300,0 40x30 | 300,0 300x150 | 300,0 80x60");
        natural.remove();
        unsized.remove();
        ratio.remove();

        /* In the flow, in a box that isn't positioned : its bitmap is in it all the same */
        const flowed = document.createElement("canvas");

        flowed.width = 30;
        flowed.height = 20;
        flowed.style.cssText = "display: block; margin-left: 40px; width: 60px; border: 2px solid rgb(0, 0, 0); padding: 1px 3px";
        flowed.getContext("2d");
        card.appendChild(flowed);
        await draw();
        where = place(flowed);

        const inside = boxOf(flowed).surface.getDimensions();

        check("the bitmap of a <canvas> in the flow", `${where.width}x${where.height} ${inside.aleft - where.aleft},${inside.atop - where.atop} `
                                                     + `${inside.width}x${inside.height}`, "70x46 5,3 60x40");
        flowed.remove();

        /* As a picture : toDataURL() gives a PNG, which an <img> loads from its URL */
        const drawn = document.createElement("canvas"), reloaded = document.createElement("img");

        drawn.width = 8;
        drawn.height = 4;
        check("a <canvas> nothing was drawn in, as a picture", `${drawn.toDataURL().slice(0, 22)} ${document.createElement("canvas").toDataURL().length > 30}`,
              "data:image/png;base64, true");
        drawn.getContext("2d").fillStyle = "rgb(0, 128, 255)";
        drawn.getContext("2d").fillRect(0, 0, 4, 4);
        await new Promise((resolve) => {
            reloaded.onload = reloaded.onerror = resolve;
            reloaded.src = drawn.toDataURL("image/png");
        });

        const pasted = document.createElement("canvas").getContext("2d");

        pasted.drawImage(reloaded, 0, 0);
        check("toDataURL() and an <img> of a data: URL", `${reloaded.naturalWidth}x${reloaded.naturalHeight} ${alpha(pasted, 1, 1)} ${alpha(pasted, 6, 1)}`,
              "8x4 0,128,255,255 0,0,0,0");

        /* An element as an image, that nothing of the window changes : out of it, scaled, in a long list far from what is seen */
        {
            const picture = async (options, element) => {
                const image = element.toImage(options), shown = document.createElement("img"), at = document.createElement("canvas");

                await new Promise((resolve) => {
                    shown.onload = shown.onerror = resolve;
                    shown.src = `data:${image.type};base64,${btoa(Array.from(new Uint8Array(image.data), (byte) => String.fromCharCode(byte)).join(""))}`;
                });
                at.width = image.width;
                at.height = image.height;

                const ctx = at.getContext("2d");

                ctx.drawImage(shown, 0, 0);

                return { size: `${image.width}x${image.height}`, at: (x, y) => alpha(ctx, x, y),
                         all: () => ctx.getImageData(0, 0, image.width, image.height).data };
            };
            const away = document.createElement("div");

            away.style.cssText = "position: absolute; left: -5000px; top: 0; transform: scale(0.1)";
            away.innerHTML = '<div style="width: 40px; height: 100px; overflow: hidden; position: relative">'
                             + '<div style="width: 60px; height: 20px; background: rgb(255, 0, 0)"></div>'
                             + '<div style="width: 20px; height: 20px; opacity: 0.5; background: rgb(0, 0, 255)"></div>'
                             + '<div style="height: 60px; overflow: auto"></div></div>';

            const shot = away.firstChild, rows = shot.lastChild;

            for (let i = 0; i < 100; i++) {
                const row = document.createElement("div");

                row.style.cssText = `height: 10px; background: rgb(0, ${i == 5 ? 200 : 100}, 0)`;
                rows.appendChild(row);
            }

            document.body.appendChild(away);

            const once = await picture({ scale: 1 }, shot), larger = await picture({ scale: 3 }, shot);

            check("toImage() : the size of the element, not of the window", `${once.size} ${larger.size}`, "40x100 120x300");
            check("toImage() : what it has, at each scale", `${once.at(39, 10)} ${larger.at(117, 30)} ${once.at(5, 45)} ${once.at(5, 95)}`,
                  "255,0,0,255 255,0,0,255 0,100,0,255 0,200,0,255");
            check("toImage() : nothing under it, or a color", `${once.at(30, 30)} ${(await picture({ scale: 1, background: "rgb(1, 2, 3)" }, shot)).at(30, 30)}`,
                  "0,0,0,0 1,2,3,255");
            shot.firstChild.style.background = "rgb(255, 255, 0)";
            check("toImage() : what changed since the last frame", (await picture({ scale: 1 }, shot)).at(5, 5), "255,255,0,255");

            const jpeg = shot.toImage({ type: "image/jpeg", quality: 0.5, scale: 1 });

            check("toImage() : a JPEG", `${jpeg.type} ${Array.from(new Uint8Array(jpeg.data, 0, 2)).join()}`, "image/jpeg 255,216");
            shot.style.transform = "scale(0)";
            check("toImage() : its own transform doesn't matter", (await picture({ scale: 1 }, shot)).at(5, 5), "255,255,0,255");
            away.remove();
            check("toImage() : what isn't displayed", shot.toImage(), null);

            {
                const canvas = document.createElement("canvas");

                canvas.width = canvas.height = 40;
                canvas.style.cssText = "position: absolute; left: 20px; top: 420px; border-radius: 12px";
                canvas.getContext("2d").fillRect(0, 0, 40, 40);
                document.body.appendChild(canvas);
                await draw();

                const cut = await picture({ scale: 1 }, canvas);

                check("toImage() : the corners of a <canvas>", `${cut.at(1, 1)} ${cut.at(38, 38)} ${cut.at(20, 1)} ${cut.at(20, 20)}`,
                      "0,0,0,0 0,0,0,0 0,0,0,255 0,0,0,255");
                canvas.remove();
            }

            /*
                The window and toImage() have their own walk (CanvasHandler::layerize() with Context::frame(), and drawTo()) :
                each of these has to give the same pixels with both. What changes how a box is drawn gets a line here.
            */
            const box = (style, inside = "") => `<div style="${style}">${inside}</div>`;
            const lines = "background: linear-gradient(90deg, #f00, #00f)";
            const same = {
                "a box and its text": box("margin: 10px; padding: 8px; border: 3px solid #084; border-radius: 9px; background: #fd8", "Some text"),
                "a shadow": box("margin: 25px; height: 40px; background: #fff; box-shadow: 4px 6px 10px rgba(0, 0, 0, 0.6)"),
                "opacity, with what it has": box("opacity: 0.5; margin: 10px; height: 60px; background: #f00",
                                                 box("width: 50px; height: 80px; background: #00f")),
                "opacity in opacity": box("opacity: 0.6; height: 80px; background: #0a0",
                                          box("opacity: 0.5; height: 40px; background: #00f", box("width: 40px; height: 20px; background: #ff0"))),
                "a transform": box("margin: 30px; width: 70px; height: 40px; transform: rotate(30deg) scale(1.2); background: #06c",
                                   box("width: 30px; height: 30px; transform: translate(10px, 5px); background: #fc0")),
                "a transform of 0": box("height: 40px; transform: scale(0); background: #000"),
                "what is clipped": box("margin: 10px; width: 60px; height: 40px; overflow: hidden; background: #ccc",
                                       box("width: 200px; height: 20px; margin-top: 30px; background: #c0c")),
                "what is clipped, turned": box("margin: 30px; width: 60px; height: 40px; overflow: hidden; transform: rotate(20deg); background: #ccc",
                                               box("width: 200px; height: 20px; margin-top: 10px; background: #c0c")),
                "what scrolled": box("height: 90px; overflow: hidden", box("height: 70px; background: #a00") + box("height: 70px; background: #0a0")
                                                                       + box("height: 70px; background: #00a")),
                "what is hidden": box("visibility: hidden; height: 40px; background: #000", box("visibility: visible; width: 40px; height: 20px; background: #0cc")),
                "what is fixed": box("transform: translate(5px, 5px); height: 80px", box("position: fixed; left: 20px; top: 10px; width: 30px; height: 30px; background: #808")),
                "a backdrop": box(`height: 100px; ${lines}`, box("margin-left: 40px; width: 60px; height: 60px; border-radius: 10px; backdrop-filter: blur(6px) invert(1); background: rgba(255, 255, 255, 0.2)")),
                "a glass": box(`height: 100px; ${lines}`, box("margin-left: 40px; width: 90px; height: 60px; border-radius: 30px; backdrop-filter: blur(1px) liquid-glass(depth 30px, bevel 20px)")),
                "a backdrop, turned": box(`height: 120px; ${lines}`, box("margin-left: 50px; width: 60px; height: 60px; transform: rotate(25deg); backdrop-filter: invert(1)")),
                "a backdrop, translucent": box(`height: 100px; ${lines}`, box("opacity: 0.5; margin-left: 40px; width: 60px; height: 60px; backdrop-filter: invert(1); background: rgba(0, 255, 0, 0.3)")),
                "a backdrop in what is translucent": box(`height: 100px; ${lines}`,
                    box("opacity: 0.8; margin-left: 30px; width: 90px; height: 90px; background: #0f0", box("width: 50px; height: 50px; backdrop-filter: invert(1)"))),
                "a <canvas>": '<canvas width="20" height="10" style="display: block; margin: 10px; width: 100px; height: 60px; border: 2px solid #000"></canvas>',
                "a <canvas>, translucent and turned": '<canvas width="80" height="40" style="display: block; margin: 40px; opacity: 0.5; transform: rotate(15deg)"></canvas>'
            };
            const scene = document.createElement("div");

            scene.style.cssText = "position: absolute; left: 0; top: 0; width: 180px; height: 160px; overflow: hidden; z-index: 1000; background: #eef";
            document.body.appendChild(scene);

            for (const [what, markup] of Object.entries(same)) {
                scene.style.background = "#eee";
                scene.innerHTML = markup;

                const bitmap = scene.querySelector("canvas");

                if (bitmap !== null) {
                    const ctx = bitmap.getContext("2d");

                    ctx.fillStyle = "#e40";
                    ctx.fillRect(0, 0, bitmap.width, bitmap.height);
                    ctx.fillStyle = "#04e";
                    ctx.fillRect(0, 0, bitmap.width / 2, bitmap.height / 2);
                }

                await frames(2);

                if (what === "what scrolled") {
                    scene.firstChild.scrollTop = 45;
                }

                /* Drawn again : the window only knows at the second frame that a record doesn't have to be clipped (drawsInside()) */
                scene.style.background = "#eef";
                await draw();

                const ratio = screen.width / innerWidth, taken = await picture({ scale: ratio }, scene);
                const pixels = taken.all(), width = 180 * ratio, height = 160 * ratio;
                let other = 0, most = 0, blank = true;

                for (let y = 0; y < height; y++) {
                    for (let x = 0; x < width; x++) {
                        const a = (y * width + x) * 4, b = (y * screen.width + x) * 4;
                        const apart = Math.max(...[0, 1, 2].map((i) => Math.abs(pixels[a + i] - screen.data[b + i])));

                        most = Math.max(most, apart);
                        other += apart > 6 ? 1 : 0;
                        blank = blank && pixels[a] === pixels[0] && pixels[a + 1] === pixels[1] && pixels[a + 2] === pixels[2];
                    }
                }

                check(`toImage() : as in the window, ${what}`, `${taken.size} ${blank} ${other > 0 ? `${other} pixels, by ${most} at most` : "same"}`,
                      `${width}x${height} ${what === "a transform of 0"} same`);
            }

            scene.remove();
        }

        /* In a text (inline, as a <canvas> and an <img> are by default) : the sizes of CSS are the ones of its box */
        const line = document.createElement("p"), inText = document.createElement("canvas"), sized = document.createElement("canvas");

        inText.width = 30;
        inText.height = 20;
        inText.style.cssText = "width: 60px; height: 10px";
        sized.width = 30;
        sized.height = 20;
        line.append("a ", inText, " b ", sized);
        card.appendChild(line);
        await draw();
        sized.style.width = "15px";
        await draw();
        where = place(inText);
        check("a <canvas> in a text has the size CSS gives it", `${where.width}x${where.height} ${inText.clientWidth}x${inText.clientHeight} `
                                                                + `${sized.clientWidth}x${sized.clientHeight}`, "60x10 60x10 15x10");
        line.remove();
        await draw();

        const ctx = bitmap.getContext("2d");

        check("its context", `${ctx.canvas === bitmap} ${bitmap.getContext("2d") === ctx} ${bitmap.getContext("webgl")} `
                             + `${bitmap.getContext("bitmaprenderer")}`, "true true null null");
        ctx.fillStyle = "rgb(255, 0, 0)";
        ctx.fillRect(0, 0, 10, 10);
        ctx.fillStyle = "rgb(0, 0, 255)";
        ctx.fillRect(10, 0, 10, 10);
        await draw();
        check("the box of a <canvas>", rect(bitmap), "300,300 110x60");
        check("its bitmap is stretched to what is inside its box",
              `${pixel(330, 330)} | ${pixel(380, 330)} | ${pixel(403, 353)} | ${pixel(303, 330)} | ${pixel(301, 330)}`,
              "255,0,0 | 0,0,255 | 0,0,255 | 255,255,255 | 0,0,0");
        check("a unit is a pixel of the bitmap", `${alpha(ctx, 9, 9)} | ${alpha(ctx, 19, 9)}`, "255,0,0,255 | 0,0,255,255");

        /* The mouse on it is on the element */
        let got = null;

        bitmap.addEventListener("mousedown", (ev) => {
            got = `${ev.target === bitmap} ${ev.offsetX},${ev.offsetY}`;
        });
        viewport.fireEvent("mousedown", { x: 352, y: 322, target: boxOf(bitmap).surface, which: 1 });
        viewport.fireEvent("mouseup", { x: 352, y: 322, target: boxOf(bitmap).surface, which: 1 });
        check("the mouse on its bitmap", got, "true 50,20");

        /* Another size : another bitmap, in the same box */
        bitmap.width = 40;
        check("a new bitmap is empty", `${bitmap.width} ${alpha(ctx, 5, 5)}`, "40 0,0,0,0");
        ctx.fillStyle = "rgb(0, 255, 0)";
        ctx.fillRect(20, 0, 20, 10);
        await draw();
        check("and has its own pixels", `${rect(bitmap)} ${pixel(330, 330)} | ${pixel(380, 330)}`,
              "300,300 110x60 255,255,255 | 0,255,0");

        /* What isn't displayed is drawn all the same, and is a source for the others */
        const hidden = document.createElement("canvas");

        hidden.width = 4;
        hidden.height = 4;

        const hiddenCtx = hidden.getContext("2d");

        hiddenCtx.fillStyle = "rgb(255, 0, 255)";
        hiddenCtx.fillRect(0, 0, 4, 4);
        ctx.drawImage(hidden, 0, 0);
        ctx.drawImage(document.createElement("canvas"), 8, 0);
        ctx.drawImage(img, 0, 6, 4, 4);
        check("a <canvas> and an <img> drawn on a <canvas>",
              `${alpha(hiddenCtx, 3, 3)} | ${alpha(ctx, 3, 3)} | ${alpha(ctx, 9, 1)} | ${alpha(ctx, 2, 8).endsWith(",255")}`,
              "255,0,255,255 | 255,0,255,255 | 0,0,0,0 | true");

        /* What the context of HTML has */
        const pad = document.createElement("canvas");

        pad.width = 40;
        pad.height = 20;

        const padCtx = pad.getContext("2d");
        const ink = (x, y) => padCtx.getImageData(x, y, 1, 1).data[3] > 128;
        const wipe = () => {
            padCtx.resetTransform();
            padCtx.clearRect(0, 0, 40, 20);
            padCtx.beginPath();
        };

        got = [padCtx.font];
        padCtx.font = "bold 20px Menlo";
        got.push(padCtx.font, Math.round(padCtx.measureText("mmmm").width));
        padCtx.font = "not a font";
        padCtx.save();
        padCtx.font = "italic 10px 'Helvetica Neue', sans-serif";
        got.push(padCtx.font, padCtx.measureText("mmmm").width < 40);
        padCtx.restore();
        got.push(padCtx.font);
        padCtx.textAlign = "center";
        padCtx.textBaseline = "middle";
        got.push(padCtx.textAlign, padCtx.textBaseline);
        check("the font of a context", got.join(" | "),
              "10px sans-serif | bold 20px Menlo | 48 | italic 10px 'Helvetica Neue', sans-serif | true | bold 20px Menlo | center | middle");

        padCtx.lineWidth = 2;
        padCtx.setLineDash([4, 4]);
        padCtx.moveTo(0, 5);
        padCtx.lineTo(40, 5);
        padCtx.stroke();
        got = [padCtx.getLineDash().join(","), ink(1, 5), ink(5, 5), ink(9, 5), ink(13, 5)];
        padCtx.save();
        padCtx.setLineDash([3]);
        padCtx.setLineDash([2, -1]);
        padCtx.lineDashOffset = 4;
        got.push(padCtx.getLineDash().join(","), padCtx.lineDashOffset);
        wipe();
        padCtx.moveTo(0, 5);
        padCtx.lineTo(40, 5);
        padCtx.stroke();
        got.push(ink(1, 5), ink(4, 5));
        padCtx.restore();
        padCtx.setLineDash([]);
        got.push(padCtx.getLineDash().length, padCtx.lineDashOffset);
        check("dashes", got.join(" "), "4,4 true false true false 3,3 4 false true 0 0");

        /* The width of a stroke is the one of the time it's drawn */
        wipe();
        padCtx.scale(2, 2);
        padCtx.moveTo(0, 5);
        padCtx.lineTo(20, 5);
        padCtx.stroke();
        check("a stroke has the scale of the context", `${ink(10, 6)} ${ink(10, 8)} ${ink(10, 11)} ${ink(10, 13)}`,
              "false true true false");

        wipe();
        padCtx.ellipse(20, 10, 15, 5, 0, 0, Math.PI * 2);
        padCtx.fill();
        check("an ellipse", `${ink(33, 10)} ${ink(20, 6)} ${ink(20, 3)} ${ink(5, 5)}`, "true true false false");

        bitmap.style.display = "none";
        await draw();
        got = pixel(380, 330);
        bitmap.style.display = "";
        await draw();
        check("its bitmap is kept while it's not displayed", `${got !== "0,255,0"} ${pixel(380, 330)}`, "true 0,255,0");

        /* autoSize : the bitmap is the box, a unit is a point */
        const fitted = make({ autosize: "", width: 50, height: 20 }, "top: 380px");
        const fittedCtx = fitted.getContext("2d");
        let resized = 0;

        fitted.addEventListener("resize", () => resized++);
        fittedCtx.fillStyle = "rgb(255, 0, 0)";
        fittedCtx.fillRect(0, 0, 25, 20);
        await draw();
        check("a <canvas> that follows its box", `${fitted.autoSize} ${rect(fitted)} ${pixel(312, 390)} ${pixel(337, 390) !== "255,0,0"}`,
              "true 300,380 50x20 255,0,0 true");
        fitted.style.width = "100px";
        fitted.style.height = "40px";
        await draw();
        fittedCtx.fillStyle = "rgb(0, 0, 255)";
        fittedCtx.fillRect(50, 0, 50, 40);
        await draw();
        check("gets its size", `${resized > 0} ${rect(fitted)} ${pixel(390, 410)}`, "true 300,380 100x40 0,0,255");

        /* WebGL */
        const scene = make({ width: 8, height: 8 }, "top: 440px; width: 40px; height: 40px");
        const gl = scene.getContext("webgl");

        // A build option (NIDIUM_WEBGL)
        if (gl) {
            gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
            gl.clearColor(0, 0, 1, 1);
            gl.clear(gl.COLOR_BUFFER_BIT);
            await draw();
            check("a WebGL <canvas>", `${gl.canvas === scene} ${gl.drawingBufferWidth}x${gl.drawingBufferHeight} `
                                      + `${Array.from(gl.getParameter(gl.VIEWPORT)).join(",")} ${pixel(305, 445)} ${pixel(335, 475)}`,
                  "true 8x8 0,0,8,8 0,0,255 0,0,255");
            // Another size is another drawing buffer : the state of the context stays, its viewport too
            scene.width = 16;
            gl.clearColor(0, 1, 0, 1);
            gl.clear(gl.COLOR_BUFFER_BIT);
            await draw();
            check("with another size", `${gl.drawingBufferWidth} ${Array.from(gl.getParameter(gl.VIEWPORT)).join(",")} ${pixel(335, 475)}`,
                  "16 0,0,8,8 0,255,0");

            // A context that is lost : the element gets the events of WebGL (not with the OpenGL of the system)
            const loser = gl.getExtension("WEBGL_lose_context");

            if (loser) {
                const seen = [];
                const restored = new Promise((resolve) => {
                    scene.addEventListener("webglcontextlost", (event) => {
                        seen.push(`${event.type} ${event instanceof WebGLContextEvent} ${event.cancelable} ${gl.isContextLost()}`);
                        event.preventDefault();
                        setTimeout(() => loser.restoreContext(), 0);
                    });
                    scene.addEventListener("webglcontextrestored", (event) => {
                        seen.push(`${event.type} ${gl.isContextLost()}`);
                        resolve();
                    });
                });

                loser.loseContext();
                await restored;
                gl.clearColor(1, 0, 0, 1);
                gl.clear(gl.COLOR_BUFFER_BIT);
                await draw();
                check("a context that is lost and restored", `${seen.join(", ")} ${pixel(335, 475)}`,
                      "webglcontextlost true true true, webglcontextrestored false 255,0,0");
            }
        }

        bitmap.remove();
        fitted.remove();
        scene.remove();
        await draw();

        /* WebGPU, when nidium has it */
        if (navigator.gpu) {
            const adapter = await navigator.gpu.requestAdapter();
            const device = await adapter.requestDevice();
            const problems = [];

            device.addEventListener("uncapturederror", (ev) => {
                problems.push(ev.error.message);
                ev.preventDefault();
            });

            /* Over white */
            const surface = make({ width: 8, height: 8 }, "top: 440px; width: 40px; height: 40px; background: #fff");
            const context = surface.getContext("webgpu");
            const format = navigator.gpu.getPreferredCanvasFormat();
            /* Clears the current texture of the canvas */
            const clear = (color) => {
                const encoder = device.createCommandEncoder();
                const texture = context.getCurrentTexture();

                encoder.beginRenderPass({
                    colorAttachments: [{ view: texture.createView(), clearValue: color, loadOp: "clear", storeOp: "store" }]
                }).end();
                device.queue.submit([encoder.finish()]);

                return texture;
            };

            check("a WebGPU <canvas>", `${context instanceof GPUCanvasContext} ${context.canvas === surface} `
                                       + `${surface.getContext("webgpu") === context} ${surface.getContext("2d")}`,
                  "true true true null");

            context.configure({ device, format });

            const first = clear([0, 0, 1, 1]);

            await draw();
            check("shows what was drawn in its texture", `${first.width}x${first.height} ${pixel(305, 445)} ${pixel(335, 475)}`,
                  "8x8 0,0,255 0,0,255");
            check("which is another one for the next image", context.getCurrentTexture() !== first, true);

            /* Opaque by default : its alpha isn't one */
            clear([0, 128 / 255, 0, 0.5]);
            await draw();
            check("its alpha is ignored", pixel(320, 460), "0,128,0");

            context.configure({ device, format, alphaMode: "premultiplied" });
            clear([0, 128 / 255, 0, 0.5]);
            await draw();
            /* Half of it over white, rounded as the GPU does */
            check("unless it's asked for",
                  pixel(320, 460).split(",").map((value, i) => Math.abs(value - [128, 255, 128][i]) <= 2).join(), "true,true,true");

            surface.width = 16;

            const wider = clear([1, 0, 0, 1]);

            await draw();
            check("with another size", `${wider.width}x${wider.height} ${rect(surface)} ${pixel(335, 475)}`,
                  "16x8 300,440 40x40 255,0,0");

            context.unconfigure();
            await draw();
            check("and nothing once it isn't configured", pixel(320, 460), "255,255,255");

            /* Elements as the pictures of a texture : pixels.png is red then blue */
            const drawn = document.createElement("canvas");

            drawn.width = 2;
            drawn.height = 1;

            const drawnCtx = drawn.getContext("2d");

            drawnCtx.fillStyle = "rgb(0, 255, 0)";
            drawnCtx.fillRect(0, 0, 1, 1);

            const loaded = document.createElement("img");

            loaded.src = "pixels.png";
            await loaded.decode();

            const pictures = device.createTexture({
                size: [2, 2],
                format: "rgba8unorm",
                usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
            });
            const copy = device.createBuffer({ size: 512, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST });
            const encoder = device.createCommandEncoder();

            device.queue.copyExternalImageToTexture({ source: drawn }, { texture: pictures }, [2, 1]);
            device.queue.copyExternalImageToTexture({ source: loaded, origin: [loaded.naturalWidth - 2, 0] },
                                                    { texture: pictures, origin: [0, 1] }, [2, 1]);
            encoder.copyTextureToBuffer({ texture: pictures }, { buffer: copy, bytesPerRow: 256 }, [2, 2]);
            device.queue.submit([encoder.finish()]);
            await copy.mapAsync(GPUMapMode.READ);

            const bytes = new Uint8Array(copy.getMappedRange());

            check("a <canvas> is the picture of a texture", `${bytes.slice(0, 4)} | ${bytes.slice(4, 8)}`,
                  "0,255,0,255 | 0,0,0,0");
            check("and so is an <img>", `${bytes.slice(260, 264)}`, "0,0,255,255");
            copy.unmap();

            let refused = "";

            try {
                device.queue.copyExternalImageToTexture({ source: document.createElement("img") }, { texture: pictures }, [1, 1]);
            } catch (e) {
                refused = e.name;
            }

            check("but not one that has no image", refused, "InvalidStateError");
            check("without an error of the device", problems.join(" | "), "");

            surface.remove();
            device.destroy();
            await draw();
        }
        /* }}} */

        /* {{{ <video> and <audio> */
        /* colors.mp4 : 2 seconds of 320 by 240, without sound; its quarters are red, green, blue and gray */
        const fired = [];
        /* An event that doesn't come fails the run instead of stopping it */
        const once = (target, name) => new Promise((done, failed) => {
            const timer = setTimeout(() => failed(new Error(`no "${name}" event after 5 seconds (${fired.join(",")})`)), 5000);

            target.addEventListener(name, () => {
                clearTimeout(timer);
                done();
            }, { once: true });
        });
        const wait = (ms) => new Promise((done) => setTimeout(done, ms));

        // A build option (NIDIUM_AUDIO)
        if (typeof Audio.getContext == "function") {
            /* The colors of a video are near what was encoded */
            const near = (x, y, expected) => {
                const color = pixel(x, y).split(",").map(Number);

                return color.every((value, i) => Math.abs(value - expected[i]) <= 8) ? "near" : color.join(",");
            };
            const video = document.createElement("video");

            for (const name of ["loadstart", "durationchange", "resize", "loadedmetadata", "loadeddata", "canplay", "canplaythrough",
                                "play", "playing", "waiting", "pause", "ended", "seeking", "seeked", "error", "emptied", "abort",
                                "volumechange"]) {
                video.addEventListener(name, () => fired.push(name));
            }

            let updates = 0;

            video.addEventListener("timeupdate", () => updates++);
            video.style.cssText = "position: absolute; left: 190px; top: 300px; background: rgb(255, 255, 255)";
            document.body.appendChild(video);
            await draw();
            check("a <video> without anything", `${rect(video)} ${video.readyState} ${video.networkState} ${video.paused} ${video.duration} `
                                                + `${video.videoWidth}x${video.videoHeight} ${video.currentSrc === ""} ${video.error}`,
                  "190,300 300x150 0 0 true NaN 0x0 true null");
            check("the types it may play", `${video.canPlayType("video/mp4; codecs=avc1")}|${video.canPlayType("text/plain")}`, "maybe|");

            video.muted = true;
            video.src = "colors.mp4";
            check("a source is loaded once the script is done", `${video.networkState} ${video.readyState} ${fired.join(",")}`, "2 0 ");
            await once(video, "canplaythrough");
            check("the events of a <video> that is loaded", fired.join(","),
                  "volumechange,loadstart,durationchange,resize,loadedmetadata,loadeddata,canplay,canplaythrough");
            check("what is known of it", `${video.readyState} ${video.networkState} ${video.paused} ${video.duration} `
                                         + `${video.videoWidth}x${video.videoHeight} ${video.currentSrc.endsWith("/display/colors.mp4")} `
                                         + `${video.currentTime} ${video.seekable.length} ${video.seekable.end(0)}`,
                  "4 1 true 2 320x240 true 0 1 2");
            await draw();
            check("a <video> has the size of its video", rect(video), "190,300 320x240");
            video.style.width = "160px";
            await draw();
            check("and its proportions", rect(video), "190,300 160x120");
            check("its first picture is shown", `${near(230, 330, [255, 0, 0])} ${near(310, 330, [0, 255, 0])} ${near(230, 390, [0, 0, 255])} `
                                                + `${near(310, 390, [128, 128, 128])}`, "near near near near");

            /* In a box that hasn't its proportions : 160 by 120 in 200 by 80 */
            video.style.width = "200px";
            video.style.height = "80px";
            await draw();
            check("a <video> is whole in its box", `${pixel(200, 340)} ${near(250, 310, [255, 0, 0])} ${near(330, 370, [128, 128, 128])} `
                                                   + `${pixel(380, 340)}`, "255,255,255 near near 255,255,255");
            video.style.objectFit = "cover";
            await draw();
            check("object-fit: cover", `${near(195, 310, [255, 0, 0])} ${near(385, 310, [0, 255, 0])}`, "near near");
            video.style.objectFit = "fill";
            await draw();
            check("object-fit: fill", `${near(195, 305, [255, 0, 0])} ${near(385, 375, [128, 128, 128])}`, "near near");
            video.style.objectFit = "";
            video.style.width = "160px";
            video.style.height = "";

            /* As a source of a 2D context */
            const copy = document.createElement("canvas");

            copy.width = 32;
            copy.height = 24;
            copy.getContext("2d").drawImage(video, 0, 0, 32, 24);

            const copied = (x, y, expected) => {
                const color = Array.from(copy.getContext("2d").getImageData(x, y, 1, 1).data);

                return expected.every((value, i) => Math.abs(color[i] - value) <= 8) ? "near" : color.join(",");
            };

            check("a <video> is drawn by drawImage()", `${copied(8, 6, [255, 0, 0])} ${copied(24, 18, [128, 128, 128])}`, "near near");

            /* And as the picture of a texture of WebGPU */
            if (navigator.gpu) {
                const device = await (await navigator.gpu.requestAdapter()).requestDevice();
                const frame = device.createTexture({
                    size: [320, 240],
                    format: "rgba8unorm",
                    usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC
                });
                const read = device.createBuffer({ size: 1280 * 240, usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST });
                const encoder = device.createCommandEncoder();
                let refused = "";

                try {
                    device.queue.copyExternalImageToTexture({ source: video }, { texture: frame }, [video.videoWidth, video.videoHeight]);
                } catch (e) {
                    refused = String(e);
                }

                encoder.copyTextureToBuffer({ texture: frame }, { buffer: read, bytesPerRow: 1280 }, [320, 240]);
                device.queue.submit([encoder.finish()]);
                await read.mapAsync(GPUMapMode.READ);

                const bytes = new Uint8Array(read.getMappedRange());
                const texel = (x, y, expected) => {
                    const color = Array.from(bytes.slice(y * 1280 + x * 4, y * 1280 + x * 4 + 4));

                    return expected.every((value, i) => Math.abs(color[i] - value) <= 8) ? "near" : color.join(",");
                };

                check("a <video> is the picture of a texture", `${refused} ${texel(80, 60, [255, 0, 0, 255])} ${texel(240, 60, [0, 255, 0, 255])} `
                                                               + `${texel(240, 180, [128, 128, 128, 255])}`, " near near near");
                read.unmap();
                device.destroy();
            }

            /* Playing */
            fired.length = 0;

            const played = video.play();

            check("play() before anything else runs", `${video.paused} ${fired.join(",")}`, "false ");
            check("the promise of play()", await played, undefined);
            check("the events of play()", fired.join(","), "play,playing");
            await wait(600);
            check("it plays", `${video.currentTime > 0.2 && video.currentTime < 1.2} ${updates > 0} ${video.ended} ${video.played.length}`,
                  "true true false 1");
            fired.length = 0;
            video.pause();
            check("pause()", `${video.paused} ${fired.join(",")}`, "true ");
            await once(video, "pause");

            const paused = video.currentTime;

            await wait(300);
            check("a paused <video> stays where it is", `${video.currentTime === paused} ${fired.join(",")}`, "true pause");

            /* Seeking. (The video of nidium shows a picture that is up to a few of them before the time asked.) */
            fired.length = 0;
            video.currentTime = 1.5;
            check("a time that is set", `${video.seeking} ${video.currentTime}`, "true 1.5");
            await once(video, "seeked");
            check("the events of a seek", `${fired.join(",")} ${video.seeking} ${video.currentTime}`,
                  "seeking,seeked false 1.5");
            /* Several in a row : the last one is where it ends */
            video.currentTime = 0.2;
            video.currentTime = 0.4;
            video.currentTime = 1;
            await once(video, "seeked");
            await draw();
            check("seeks in a row", `${video.seeking} ${video.currentTime} ${near(230, 330, [255, 0, 0])}`, "false 1 near");
            video.currentTime = 5;
            await once(video, "seeked");
            check("a time after the end is the end", `${video.currentTime} ${video.ended}`, "2 false");
            video.currentTime = 1;
            await once(video, "seeked");

            /* The end */
            fired.length = 0;
            video.play();
            await once(video, "ended");
            check("the end of a <video>", `${video.ended} ${video.paused} ${video.currentTime} ${fired.join(",")}`,
                  "true true 2 play,playing,pause,ended");
            fired.length = 0;
            await video.play();
            check("play() after the end starts again", `${video.ended} ${video.currentTime < 1} ${fired.slice(0, 3).join(",")}`,
                  "false true seeking,play,playing");

            /* In a loop : more than its 2 seconds */
            video.loop = true;
            video.currentTime = 1.4;
            fired.length = 0;
            await wait(1500);
            check("a <video> that loops", `${video.ended} ${video.paused} ${video.currentTime < 1.4} ${fired.includes("ended")}`,
                  "false false true false");
            video.loop = false;

            /* Out of the document : it stops */
            video.remove();
            await once(video, "pause");
            check("a <video> that is removed is paused", `${video.paused}`, "true");
            document.body.appendChild(video);

            /* A poster is what is shown until it's played */
            fired.length = 0;
            video.poster = "pixels.png";
            video.load();
            check("load()", `${video.readyState} ${video.networkState} ${video.videoWidth}`, "0 2 0");
            await once(video, "canplaythrough");
            await draw();
            check("the events of load()", fired.slice(0, 3).join(","), "abort,emptied,loadstart");
            /* pixels.png is red then blue : where the video is green */
            check("the poster of a <video>", pixel(310, 330), "0,0,255");
            video.currentTime = 0.5;
            await once(video, "seeked");
            await draw();
            check("is replaced by the video", near(310, 330, [0, 255, 0]), "near");

            /* What can't be played */
            fired.length = 0;
            video.src = "missing.mp4";
            await once(video, "error");
            check("a file that doesn't exist", `${video.error.code} ${video.error instanceof MediaError} ${video.networkState} `
                                               + `${video.readyState} ${fired.join(",")}`, "4 true 3 0 abort,emptied,loadstart,error");
            check("can't be played", await video.play().then(() => "played", (e) => e.name), "NotSupportedError");
            video.remove();

            /* Sound : sine.flac is 1.2 seconds. (Nothing is heard : muted, and NIDIUM_MUTE is set by run.sh.) */
            const audio = new Audio("sine.flac");
            const heard = [];

            for (const name of ["loadedmetadata", "canplaythrough", "play", "playing", "pause", "ended", "volumechange", "error"]) {
                audio.addEventListener(name, () => heard.push(name));
            }

            audio.muted = true;
            audio.volume = 0.5;
            check("new Audio()", `${audio instanceof HTMLAudioElement} ${audio.localName} ${audio.volume} ${audio.muted} `
                                 + `${typeof Audio.getContext}`, "true audio 0.5 true function");

            let thrown = "";

            try {
                audio.volume = 2;
            } catch (e) {
                thrown = e.name;
            }

            check("a volume that isn't one", thrown, "IndexSizeError");
            await audio.play();
            check("an <audio> plays", `${audio.paused} ${audio.readyState} ${Math.abs(audio.duration - 1.2) < 0.05}`, "false 4 true");
            await once(audio, "ended");
            check("to its end", `${audio.ended} ${audio.paused} ${Math.abs(audio.currentTime - 1.2) < 0.05} ${heard.join(",")}`,
                  "true true true volumechange,volumechange,play,loadedmetadata,canplaythrough,playing,pause,ended");

            const silent = document.createElement("audio");

            document.body.appendChild(silent);
            await draw();
            check("an <audio> isn't displayed", getComputedStyle(silent).display, "none");
            silent.remove();
        }
        /* }}} */

        const loaded = new Promise((done) => img.addEventListener("error", () => done("error")));

        img.src = "missing.png";
        check("an image that doesn't exist", await loaded, "error");
        /* }}} */

        /* {{{ The window resized */
        {
            const begin = Paragraph.prototype.begin;
            const size = [innerWidth, innerHeight];
            let built = 0;

            Paragraph.prototype.begin = function (...args) {
                built++;

                return begin.apply(this, args);
            };

            window.setSize(size[0] + 40, size[1]);
            await draw();
            check("a resized window, nothing depends on its size : no text is made again", `${innerWidth} ${built}`, `${size[0] + 40} 0`);

            const sized = document.createElement("style");
            const wide = document.createElement("div");

            /* A media query alone first : a length in vw would make every style computed again anyway */
            sized.textContent = `#wide { width: 100px; height: 10px } @media (min-width: ${size[0] + 20}px) { #wide { height: 20px } }`;
            wide.id = "wide";
            document.body.append(sized, wide);
            await draw();

            const sizeOf = () => {
                const d = place(wide);

                return `${d.width}x${d.height}`;
            };

            check("a media query", sizeOf(), "100x20");
            window.setSize(size[0], size[1]);
            await draw();
            check("is evaluated again when the window is resized", sizeOf(), "100x10");
            sized.textContent = "#wide { width: 25vw; height: 10px }";
            await draw();
            check("a length in vw", sizeOf(), `${size[0] / 4}x10`);
            window.setSize(size[0] + 40, size[1]);
            await draw();
            check("follows the width of the window", sizeOf(), `${(size[0] + 40) / 4}x10`);
            window.setSize(size[0], size[1]);
            await draw();
            Paragraph.prototype.begin = begin;
            sized.remove();
            wide.remove();
        }
        /* }}} */

        /* {{{ Nodes that are moved : what a list that is sorted again does (insertBefore() of a node that is there) */
        {
            const row = document.createElement("div");
            const colors = { A: "250,10,10", B: "10,150,10", C: "10,10,250", D: "250,150,10", E: "150,10,150", F: "10,150,150" };

            row.style.cssText = "display: flex; position: absolute; left: 0; top: 0; width: 240px; height: 20px";

            for (const name of "ABCDEF") {
                const item = document.createElement("div");

                item.id = `moved-${name}`;
                item.style.cssText = `width: 40px; height: 20px; background: rgb(${colors[name]})`;
                row.appendChild(item);
            }

            document.body.appendChild(row);

            /* The names of the boxes from left to right, as the window shows them */
            const shown = () => [0, 1, 2, 3, 4, 5].map((n) => Object.keys(colors).find((name) => colors[name] == pixel(n * 40 + 20, 10)) || "?").join("");
            const item = (name) => document.getElementById(`moved-${name}`);

            await draw();
            check("a row of boxes", shown(), "ABCDEF");
            row.insertBefore(item("C"), item("A"));
            await draw();
            check("one of them moved first", shown(), "CABDEF");
            row.insertBefore(item("F"), item("A"));
            await draw();
            check("the last one moved in the middle", shown(), "CFABDE");
            row.appendChild(item("C"));
            await draw();
            check("the first one moved last", shown(), "FABDEC");

            for (const name of "ABCDEF") {
                row.appendChild(item(name));
            }

            await draw();
            check("all of them moved", shown(), "ABCDEF");
            row.remove();
        }
        /* }}} */

        /* {{{ Long lists : what is in a row that is far isn't made until it's near, or until a script asks */
        {
            const host = document.createElement("div"), style = document.createElement("style");
            const made = (row) => row[Object.getOwnPropertySymbols(row).find((s) => row[s] instanceof DisplayNode)].firstChild.hasCanvas;
            const fill = (css) => {
                style.textContent = `#long { height: 100px; width: 200px; overflow-y: auto } .r { padding: 5px } .i { height: 20px } ${css}`;
                host.innerHTML = `<div id="long">${Array.from({ length: 300 }, (_, i) =>
                    `<div class="r"><div class="i">${i === 150 ? "<input style='display: block; height: 15px' />" : i}</div></div>`).join("")}</div>`;
                return [...host.firstChild.children];
            };

            document.head.appendChild(style);
            document.body.insertBefore(host, document.body.firstChild);

            let rows = fill("");
            await draw();
            check("a long list: the first row and a far one", `${made(rows[0])} ${made(rows[200])}`, "true false");
            check("the size of what a far row has", `${rows[200].firstChild.clientHeight} ${made(rows[200])} ${made(rows[210])}`, "20 true false");
            const field = host.querySelector("input");
            field.focus();
            check("a field in a far row has the focus", document.activeElement === field, true);
            await draw();
            check("and is shown", host.firstChild.scrollTop > 0 && made(rows[150]), true);
            field.blur();

            rows = fill("#long { content-visibility: visible }");
            await draw();
            check("content-visibility: visible, on the list", rows.every(made), true);
            rows = fill("#k { content-visibility: visible }");
            rows[250].id = "k";
            await draw();
            check("on a row", `${made(rows[250])} ${made(rows[251])}`, "true false");
            rows[200].style.contentVisibility = "visible";
            await draw();
            check("on a row that is far already", `${made(rows[200])} ${made(rows[201])}`, "true false");
            host.firstChild.style.contentVisibility = "visible";
            await draw();
            check("on the list, later", rows.every(made), true);
            rows = fill("");
            await draw();
            host.firstChild.style.overflow = "visible";
            await draw();
            check("a list that doesn't scroll anymore: what the window shows", `${rows.slice(0, 12).every(made)} ${made(rows[299])}`, "true false");

            /* A chat : messages of any height, that come at the end, or before the others */
            style.textContent = `#long { height: 200px; width: 200px; overflow-y: auto } .r { padding: 5px } .hid { display: none }`;
            let count = 0;
            const message = () => {
                const row = document.createElement("div"), text = document.createElement("div");
                row.className = "r";
                text.textContent = "some words ".repeat(1 + (count++ * 37) % 40);
                row.appendChild(text);
                return row;
            };
            const add = (n, before = null) => {
                const some = document.createDocumentFragment();
                for (let i = 0; i < n; i++) some.appendChild(message());
                list.insertBefore(some, before);
            };
            const place = (node) => {
                const of = (e) => e[Object.getOwnPropertySymbols(e).find((s) => e[s] instanceof DisplayNode)].getBounds().top;
                return Math.round(of(node) - of(list));
            };
            const gap = () => Math.round(list.scrollHeight - list.clientHeight - list.scrollTop);
            const near = (value) => Math.abs(value) <= 1;
            host.innerHTML = `<div id="long"></div>`;
            const list = host.firstChild;
            await draw();

            add(400);
            list.scrollTop = list.scrollHeight;
            await draw();
            await draw();
            check("a chat that opens at its end", gap(), 0);
            add(30);
            list.scrollTop = list.scrollHeight;
            await draw();
            check("30 messages come: still at its end", gap(), 0);
            const last = list.lastChild.firstChild;
            for (let i = 0; i < 10; i++) {
                last.textContent += " a reply that is written ".repeat(4);
                list.scrollTop = list.scrollHeight;
                await draw();
            }
            check("one that grows", gap(), 0);

            list.scrollTop = 0;
            await draw();
            const first = list.firstChild;
            add(80, first);
            first.scrollIntoView();
            await draw();
            check("older ones before it: the one that was read stays", near(place(first)), true);
            await draw();
            check("and later", near(place(first)), true);

            const missed = [];
            for (const block of ["start", "end"]) {
                for (const i of [300, 40, 450, 120, 380, 200, 500, 90, 260, 420]) {
                    const row = list.children[i];
                    row.scrollIntoView({ block });
                    await draw();
                    const at = block === "start" ? place(row) : place(row) + row.clientHeight - list.clientHeight;
                    if (!near(at)) missed.push(`${block} ${i}: ${at}`);
                }
            }
            check("jumps to messages that are far", missed.join(), "");
            check("which don't make them all", [...list.children].filter(made).length < 100, true);

            /* What is read stays where it is when something above it comes, goes or changes : long lists and short ones */
            for (const n of [20, 400]) {
                const stays = async (what, from, change, by = 0) => {
                    list.scrollTop = from;
                    await draw();
                    const read = [...list.children].find((row) => place(row) >= 0), was = place(read);
                    change(read);
                    await draw();
                    const at = place(read);
                    await draw();
                    check(`${n} messages, ${what}`, `${at - was} ${place(read) - was}`, `${by} ${by}`);
                };
                const older = () => {
                    const height = list.scrollHeight, top = list.scrollTop;
                    add(30, list.firstChild);
                    list.scrollTop = top + list.scrollHeight - height;
                };
                list.replaceChildren();
                add(n);
                await draw();
                await stays("older ones at the top, by the height they add", 0, older);
                await stays("the same, further", 350, older);
                await stays("some are added above", 350, () => add(10, list.firstChild));
                await stays("one goes above", 700, () => list.firstChild.remove());
                await stays("one above gets longer", 700, () => { list.firstChild.firstChild.textContent = "longer ".repeat(90); });
                await stays("one below goes", 350, () => list.lastChild.remove());
                const height = 40;
                await stays("overflow-anchor: none", 350, () => {
                    const row = document.createElement("div");
                    list.style.overflowAnchor = "none";
                    row.style.height = `${height}px`;
                    list.insertBefore(row, list.firstChild);
                }, height);
                list.style.overflowAnchor = "";
                const come = message();
                list.appendChild(come);
                come.scrollIntoView({ block: "end" });
                await draw();
                check(`${n} messages, one that comes and is brought into view, in its first frame`, gap(), 0);
                list.scrollTop = list.scrollHeight;
                await draw();
                list.replaceChildren(...[...list.children].slice(0, 15));
                await draw();
                check(`${n} messages, then 15: at their end`, gap(), 0);
            }

            /* Rows that a script fills again as it scrolls, under a box as high as the ones before them */
            const space = document.createElement("div"), pool = Array.from({ length: 16 }, () => message());
            const show = () => {
                const from = Math.max(0, Math.floor(list.scrollTop / 20) - 2);
                space.style.height = `${from * 20}px`;
                pool.forEach((row, i) => { row.firstChild.textContent = `row ${from + i}`; });
            };
            for (const row of pool) row.style.cssText = "height: 20px; padding: 0; overflow: hidden";
            const after = document.createElement("div");
            after.style.height = "4000px";
            list.replaceChildren(space, ...pool, after);
            list.addEventListener("scroll", show);
            const went = [];
            for (let i = 1; i < 12; i++) {
                list.scrollTop = i * 90;
                await draw();
                await draw();
                went.push(list.scrollTop - i * 90);
            }
            check("rows that are filled again: the scroll stays the one of who scrolls", went.every((by) => by === 0), true);
            list.removeEventListener("scroll", show);

            /* What is in the far ones changes */
            list.replaceChildren();
            add(510);
            await draw();
            list.scrollTop = 0;
            await draw();
            for (const row of list.children) row.firstChild.className = "hid";
            await draw();
            await draw();
            check("the content of all of them is hidden", list.scrollHeight, 510 * 10);
            host.remove();
            style.remove();
            await draw();
        }
        /* }}} */

        /* {{{ The wheel and the trackpad : window.scrollWheel() is what the system does (points, gestures, momentum) */
        {
            const START = 0, MOVE = 1, END = 2, GESTURE = 1, MOMENTUM = 3;
            const make = (css, inside) => {
                const box = document.createElement("div"), content = document.createElement("div");

                box.style.cssText = css;
                content.style.cssText = inside;
                box.appendChild(content);

                return box;
            };
            /* Two boxes that scroll, one in the other, and one next to them */
            const outer = make("position: absolute; left: 0; top: 0; width: 200px; height: 100px; overflow-y: auto", "height: 400px");
            const inner = make("width: 100px; height: 50px; overflow-y: auto", "height: 200px");
            const other = make("position: absolute; left: 220px; top: 0; width: 100px; height: 50px; overflow: auto",
                               "width: 300px; height: 200px");
            const wheels = [];
            const wheel = (event) => wheels.push(`${event.deltaX},${event.deltaY}`);

            outer.insertBefore(inner, outer.firstChild);
            document.body.append(outer, other);
            document.addEventListener("wheel", wheel);
            await draw();

            window.scrollWheel(50, 25, 0, 0.4, START, GESTURE);

            for (let i = 0; i < 9; i++) {
                window.scrollWheel(50, 25, 0, 0.4, MOVE, GESTURE);
            }

            await draw();
            check("a slow drag adds up : ten times less than half a point", `${inner.scrollTop} ${outer.scrollTop}`, "4 0");
            check("each one is a wheel event, with what the system said", `${wheels.length} ${wheels[0]}`, "10 0,0.4");

            /* The momentum : the mouse is over another box, then out of the window */
            for (let i = 0; i < 4; i++) {
                window.scrollWheel(i < 2 ? 270 : -50, i < 2 ? 25 : -50, 0, 3, MOVE, MOMENTUM);
            }

            window.scrollWheel(-50, -50, 0, 0, END, MOMENTUM);
            await draw();
            check("a gesture and its momentum scroll what it started on", `${inner.scrollTop} ${other.scrollTop} ${outer.scrollTop}`, "16 0 0");

            inner.scrollTop = 1000;
            await draw();
            window.scrollWheel(50, 25, 0, 6, START, GESTURE);
            window.scrollWheel(50, 25, 0, 6, MOVE, GESTURE);
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);
            await draw();
            check("a box at its end lets the one around it scroll", `${inner.scrollTop} ${outer.scrollTop}`, "150 12");

            /* A notch of a wheel : an event of its own, along the axis that moves the most */
            window.scrollWheel(270, 25, 3, 20);
            window.scrollWheel(270, 25, 30.5, -2);
            await draw();
            check("a wheel, one axis at a time", `${other.scrollTop} ${other.scrollLeft}`,
                  `20 ${window.devicePixelRatio >= 2 ? 30.5 : 31}`);

            document.removeEventListener("wheel", wheel);

            /* Two fingers that open, then close as much : a wheel with Control, as in browsers. It scrolls nothing */
            const pinches = [], places = () => `${inner.scrollTop} ${outer.scrollTop}`, before = places();
            const pinch = (event) => pinches.push(`${event.deltaX},${event.deltaY.toFixed(3)},${event.ctrlKey},${event.clientX},${event.clientY}`);

            document.addEventListener("wheel", pinch);
            window.pinch(50, 25, 1.1);
            window.pinch(50, 25, 1 / 1.1);
            window.pinch(50, 25, 0);
            await draw();
            check("a pinch is a wheel with Control", `${pinches.join(" ")} ${places() === before}`,
                  "0,-9.531,true,50,25 0,9.531,true,50,25 true");

            document.removeEventListener("wheel", pinch);
            outer.remove();
            other.remove();
        }
        /* }}} */

        /* {{{ Past the end of what is scrolled : it follows the fingers less and less, then a spring brings it back */
        {
            const START = 0, MOVE = 1, END = 2, GESTURE = 1, MOMENTUM = 3;
            const outer = document.createElement("div"), inner = document.createElement("div");
            const tall = document.createElement("div"), content = document.createElement("div");
            const scrolls = [];

            outer.style.cssText = "position: absolute; left: 0; top: 0; width: 200px; height: 100px; overflow-y: auto";
            inner.style.cssText = "width: 100px; height: 80px; overflow-y: auto";
            content.style.height = "200px";
            tall.style.height = "300px";
            inner.appendChild(content);
            outer.append(inner, tall);
            document.body.appendChild(outer);
            await draw();
            outer.addEventListener("scroll", () => scrolls.push("outer"));
            inner.addEventListener("scroll", () => scrolls.push("inner"));

            const past = (element) => Math.round(place(element).atop);
            const sleep = (ms) => new Promise((done) => setTimeout(done, ms));
            const back = async () => {
                for (let i = 0; i < 200 && (past(inner) !== -outer.scrollTop || past(content) !== past(inner) - inner.scrollTop); i++) {
                    await draw();
                }

                /* (what is left of it isn't seen) */
                await sleep(100);
                await draw();
            };

            window.scrollWheel(50, 25, 0, -20, START, GESTURE);
            await draw();
            const first = past(content);

            window.scrollWheel(50, 25, 0, -20, MOVE, GESTURE);
            await draw();
            const second = past(content);

            check("pulled past its start, less and less", first > 5 && first < 20 && second > first && second - first < first,
                  true);
            check("the closest box does it, and its position doesn't move",
                  `${inner.scrollTop} ${outer.scrollTop} ${past(inner)} ${scrolls.length}`, "0 0 0 0");

            for (let i = 0; i < 20; i++) {
                window.scrollWheel(50, 25, 0, -200, MOVE, GESTURE);
            }

            await draw();
            check("never further than its size", past(content) > 60 && past(content) < 80, true);

            const held = past(content);
            await sleep(150);
            await draw();
            check("it stays there as long as the fingers do", past(content), held);

            window.scrollWheel(50, 25, 0, 0, END, GESTURE);
            await sleep(60);
            await draw();
            const going = past(content);
            window.scrollWheel(50, 25, 0, -30, MOVE, MOMENTUM);
            check("then it comes back", going > 0 && going < held, true);
            await back();
            check("all the way, whatever the momentum says", `${past(content)} ${inner.scrollTop} ${scrolls.length}`, "0 0 0");

            /* What the fingers pulled is given back before it scrolls the other way */
            window.scrollWheel(50, 25, 0, -40, START, GESTURE);
            window.scrollWheel(50, 25, 0, 30, MOVE, GESTURE);
            await draw();
            check("back with the fingers", `${past(content) > 0} ${inner.scrollTop}`, "true 0");
            window.scrollWheel(50, 25, 0, 30, MOVE, GESTURE);
            await draw();
            check("and on", `${past(content)} ${inner.scrollTop}`, "-20 20");
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);

            /* The momentum gets to the end with some speed */
            inner.scrollTop = 110;
            await draw();
            window.scrollWheel(50, 25, 0, 1, START, GESTURE);
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);
            window.scrollWheel(50, 25, 0, 30, MOVE, MOMENTUM);
            await draw();
            await sleep(40);
            await draw();
            check("the momentum goes past the end", `${past(content) < -120} ${inner.scrollTop}`, "true 120");
            await back();
            check("and comes back", `${past(content)} ${inner.scrollTop} ${outer.scrollTop}`, "-120 120 0");

            window.scrollWheel(50, 25, 0, 20, MOVE, MOMENTUM);
            window.scrollWheel(50, 25, 0, -20, MOVE, MOMENTUM);
            await draw();
            check("once, even when the momentum lasts longer", `${past(content)} ${inner.scrollTop}`, "-120 120");
            window.scrollWheel(50, 25, 0, 0, END, MOMENTUM);

            /* One at its end lets the one around it scroll first */
            window.scrollWheel(50, 25, 0, 10, START, GESTURE);
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);
            await draw();
            check("what is around it scrolls first", `${inner.scrollTop} ${outer.scrollTop} ${past(content)}`, "120 10 -130");

            inner.style.overscrollBehavior = "contain";
            await draw();
            window.scrollWheel(50, 25, 0, 20, START, GESTURE);
            await draw();
            check("overscroll-behavior: contain, it bounces instead", `${outer.scrollTop} ${past(content) < -130}`, "10 true");
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);
            await back();

            inner.style.overscrollBehavior = "none";
            await draw();
            window.scrollWheel(50, 25, 0, 20, START, GESTURE);
            await draw();
            check("none, nothing does", `${outer.scrollTop} ${past(content)}`, "10 -130");
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);

            inner.style.overscrollBehavior = "";
            inner.scrollTop = outer.scrollTop = 0;
            await draw();
            window.scrollWheel(50, 25, 0, -20);
            await draw();
            check("a wheel doesn't bounce", past(content), 0);

            /* Drawn on each pixel of the display, not on each point */
            inner.scrollTop = 0;
            await draw();
            window.scrollWheel(50, 25, 0, 10.5);
            await draw();
            check("half a point is drawn too", `${-place(content).atop} ${inner.scrollTop}`,
                  window.devicePixelRatio >= 2 ? "10.5 10.5" : "11 11");
            inner.scrollTop = 0;
            await draw();

            /* No frame once it's back, nor while the fingers don't move, but the ones of the timers here (once the bars are gone) */
            await sleep(1500);
            window.scrollWheel(50, 25, 0, -20, START, GESTURE);
            await sleep(100);
            const drawn = document.getFrameStats().frames;
            await sleep(200);
            const still = document.getFrameStats().frames;
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);
            await sleep(1200);
            const after = document.getFrameStats().frames;
            await sleep(200);
            check("frames only while it moves", `${still - drawn <= 6} ${after - still > 15} ${document.getFrameStats().frames - after <= 6}`,
                  "true true true");

            /* The window, which does what the root element or the body says */
            outer.remove();
            tall.style.height = "3000px";
            document.body.appendChild(tall);
            await draw();
            const before = past(tall);
            window.scrollWheel(50, 25, 0, -40, START, GESTURE);
            await draw();
            check("the window bounces", `${past(tall) - before > 5} ${document.documentElement.scrollTop}`, "true 0");
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);
            await sleep(900);
            await draw();
            check("and comes back", past(tall), before);
            document.body.style.overscrollBehavior = "none";
            await draw();
            window.scrollWheel(50, 25, 0, -40, START, GESTURE);
            await draw();
            check("unless the body says no", past(tall), before);
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);
            document.body.style.overscrollBehavior = "";
            tall.remove();
            document.body.appendChild(outer);
            await draw();

            /* Taken out while it's pulled */
            window.scrollWheel(50, 25, 0, -20, START, GESTURE);
            await draw();
            outer.remove();
            await draw();
            window.scrollWheel(50, 25, 0, 0, END, GESTURE);
            await draw();
        }
        /* }}} */

        /* {{{ Where an element is, for a script : with what it just changed */
        {
            const rectOf = (element) => {
                const { left, top, width, height } = element.getBoundingClientRect();
                const round = (value) => Math.round(value * 100) / 100;

                return `${round(left)},${round(top)} ${round(width)}x${round(height)}`;
            };
            const make = (parent, css) => {
                const element = document.createElement("div");

                element.style.cssText = css;
                parent.appendChild(element);

                return element;
            };
            const outer = make(document.body, "position: absolute; left: 40px; top: 30px; width: 200px; height: 100px; "
                               + "border: 5px solid black; overflow-y: auto");
            const row = make(outer, "height: 50px; margin-left: 10px");
            const tall = make(outer, "height: 400px");

            check("at once, before any frame", rectOf(row), "55,35 190x50");
            check("its box, borders included", rectOf(outer), "40,30 210x110");

            row.style.marginLeft = "20px";
            check("what was just changed", rectOf(row), "65,35 180x50");

            for (let i = 0; i < 20; i++) {
                row.style.height = `${60 + i}px`;
                tall.textContent = String(i);

                if (rectOf(tall) !== `45,${95 + i} 200x400`) {
                    check(`however many times (${i})`, rectOf(tall), `45,${95 + i} 200x400`);
                }
            }

            const rect = row.getBoundingClientRect();
            check("a DOMRect", `${rect instanceof DOMRect} ${rect.x} ${rect.y} ${rect.right} ${rect.bottom} ${JSON.stringify(rect).length > 60}`,
                  "true 65 35 245 114 true");

            row.style.height = "50px";
            outer.scrollTop = 20;
            check("once it's scrolled", `${rectOf(row)} ${row.offsetTop}`, "65,15 180x50 0");
            outer.scrollTop = 0;
            check("its place in the one that is positioned", `${row.offsetLeft},${row.offsetTop} ${row.offsetWidth}x${row.offsetHeight} `
                  + `${tall.offsetTop} ${row.offsetParent === outer}`, "20,0 180x50 50 true");
            check("the inside of the borders", `${outer.clientLeft} ${outer.clientTop} ${row.clientTop}`, "5 5 0");
            check("in the body", `${outer.offsetLeft},${outer.offsetTop} ${outer.offsetWidth} ${outer.offsetParent === document.body}`,
                  "40,30 210 true");

            row.style.transform = "translateX(10px) scale(0.5)";
            check("with its transform", rectOf(row), "120,47.5 90x25");
            check("which the layout doesn't know", `${row.offsetLeft} ${row.offsetWidth}`, "20 180");
            outer.style.transform = "translate(100px, 50px)";
            check("and the ones around", rectOf(row), "220,97.5 90x25");
            outer.style.transform = row.style.transform = "";

            const text = document.createElement("p"), span = document.createElement("span");

            text.style.cssText = "position: absolute; left: 300px; top: 30px; margin: 0; padding: 8px; font-size: 20px; line-height: 30px";
            span.textContent = "inline";
            text.append("Some ", span, " text");
            document.body.appendChild(text);

            const inline = span.getBoundingClientRect();
            check("a part of a text", `${inline.left > 330} ${inline.top >= 30 && inline.bottom <= 78} ${inline.width > 30 && inline.width < 80} `
                  + `${span.offsetWidth === Math.round(inline.width)}`, "true true true true");

            const added = make(outer, "height: 40px; overflow-y: auto"), content = make(added, "height: 100px");

            added.scrollTop = 30;
            check("a box is scrolled as soon as it's added", `${added.scrollTop} ${rectOf(content)}`, `30 45,${added.getBoundingClientRect().top - 30} 200x100`);
            added.remove();

            const sized = make(outer, "height: 40px; border: 5px solid #000"), within = make(sized, "height: 100%");
            const inside = (element) => `${element.clientWidth}x${element.clientHeight}`;

            check("the inside of a box as soon as it's added", `${inside(sized)} ${inside(within)}`, "190x40 190x40");

            for (let i = 0; i < 20; i++) {
                sized.style.height = `${60 + i}px`;

                if (inside(sized) !== `190x${60 + i}`) {
                    check(`however many times (${i})`, inside(sized), `190x${60 + i}`);
                }
            }

            sized.style.display = "none";
            check("nothing once it's hidden", `${inside(sized)} ${inside(within)}`, "0x0 0x0");
            sized.remove();
            check("nor out of the document", inside(sized), "0x0");

            /* The controls, as soon as they are added too : what they show gives their size, unless they are stretched */
            const flex = make(document.body, "position: absolute; left: 0; top: 0; width: 400px; display: flex; flex-direction: column");
            const plain = "margin: 0; border: 0; padding: 0; font: 13px/16px sans-serif;";
            const fields = ["input", "textarea", "select"].map((name) => {
                const field = document.createElement(name);

                field.style.cssText = plain;
                flex.appendChild(field);

                return field;
            });
            const sizes = () => fields.map((field) => `${field.offsetWidth}x${field.offsetHeight}`).join(" ");

            check("controls in a column", sizes(), "400x16 400x32 400x16");
            flex.style.alignItems = "flex-start";
            const [input, area, select] = fields.map((field) => field.offsetWidth);
            check("that aren't stretched", `${input} ${area > 100 && area < 250} ${select} ${sizes().replace(/\d+x/g, "")}`, "150 true 100 16 32 16");
            fields[0].style.alignSelf = "stretch";
            check("but one", `${fields[0].offsetWidth} ${fields[1].offsetWidth === area}`, "400 true");
            fields[0].style.alignSelf = "";
            flex.style.cssText += "; align-items: stretch; flex-direction: row; height: 120px";
            check("in a row", sizes(), `${input}x120 ${area}x120 ${select}x120`);
            flex.style.display = "block";
            check("in a block, as wide as what they show", fields.map((field) => field.offsetWidth).join(), [input, area, select].join());
            fields[0].style.cssText = plain + "position: absolute; left: 10px; right: 20px";
            check("between two sides", `${fields[0].offsetWidth}x${fields[0].offsetHeight}`, "370x16");
            flex.remove();

            if (process.platform === "darwin") {
                /* A font of the system whose "fi" is one glyph, narrower than the two letters */
                const line = make(document.body, "position: absolute; left: 0; top: 0; font: 40px 'Hoefler Text'; white-space: pre");
                const width = (css) => {
                    line.style.fontVariantLigatures = line.style.fontFeatureSettings = "";
                    line.style.cssText += css;

                    return line.getBoundingClientRect().width;
                };

                line.textContent = "fi fi fi";

                const joined = width(""), apart = width("; font-variant-ligatures: none");

                check("font-variant-ligatures: none", apart > joined + 1, true);
                check("the common ones", `${width("; font-variant-ligatures: no-common-ligatures") === apart} `
                      + `${width("; font-variant-ligatures: common-ligatures") === joined}`, "true true");
                check("font-feature-settings", `${width("; font-feature-settings: 'liga' 0") === apart} `
                      + `${width("; font-variant-ligatures: none; font-feature-settings: 'liga'") === joined}`, "true true");
                line.remove();
            }

            const hidden = make(outer, "display: none");
            check("nothing for what isn't displayed", `${rectOf(hidden)} ${hidden.offsetWidth} ${hidden.offsetParent}`, "0,0 0x0 0 null");
            text.remove();
            check("nor in the document", `${rectOf(text)} ${rectOf(document.createElement("div"))} ${text.offsetWidth}`, "0,0 0x0 0,0 0x0 0");
            outer.style.position = "fixed";
            check("no parent for what is fixed", `${outer.offsetParent} ${document.body.offsetParent}`, "null null");
            outer.remove();

            const long = make(document.body, "height: 5000px");
            await draw();
            document.documentElement.scrollTop = 120;
            check("the window scrolled", `${window.scrollY} ${window.pageYOffset} ${long.getBoundingClientRect().top - long.offsetTop}`, "120 120 -120");
            document.documentElement.scrollTop = 0;
            long.remove();
            await draw();
        }
        /* }}} */

        /* {{{ Where a press moves the window (a window without title bar) */
        {
            const bar = document.createElement("div");

            bar.style.cssText = "position: absolute; left: 0; top: 0; width: 300px; height: 40px; app-region: drag";
            bar.innerHTML = '<span style="display: inline-block; width: 60px; height: 20px; background: #333">text</span>'
                            + '<button style="position: absolute; left: 100px; top: 5px; width: 60px; height: 30px">ok</button>'
                            + '<div id="hole" style="position: absolute; left: 200px; top: 0; width: 50px; height: 40px; -webkit-app-region: no-drag"/>';
            document.body.appendChild(bar);
            await draw();

            check("app-region: drag moves the window", window.dragsWindowAt(280, 20), true);
            check("and so does what the box has", window.dragsWindowAt(20, 10), true);
            check("but not a button", window.dragsWindowAt(130, 20), false);
            check("nor what says no-drag", window.dragsWindowAt(220, 20), false);
            check("nor the rest of the window", window.dragsWindowAt(280, 200), false);

            /* What shows there, whether it has the mouse or not, where a transform puts it and what clips it lets */
            const over = document.createElement("div");

            over.style.cssText = "position: absolute; left: 260px; top: 0; width: 20px; height: 40px; pointer-events: none; background: #888";
            document.body.appendChild(over);
            await draw();
            check("nor what is over it without the mouse", `${window.dragsWindowAt(270, 20)} ${window.dragsWindowAt(290, 20)}`, "false true");
            over.remove();

            for (const kept of ["auto", "transform"]) {
                bar.style.willChange = kept;
                bar.style.overflow = "hidden";
                bar.style.transform = "translate(0, 100px) scale(0.5)";
                bar.style.transformOrigin = "0 0";
                await draw();
                check(`a region that is scaled, will-change: ${kept}`, [[140, 110], [65, 110], [110, 110], [140, 130], [280, 20]]
                    .map(([x, y]) => window.dragsWindowAt(x, y)).join(" "), "true false false false false");
            }

            bar.style.transform = bar.style.willChange = bar.style.overflow = "";
            bar.style.appRegion = "none";
            await draw();
            check("a box that doesn't say it anymore", window.dragsWindowAt(280, 20), false);
            bar.remove();
        }
        /* }}} */

        /* {{{ At rest */
        {
            /*
                The two hooks of the layout run JS at each frame, and running JS is what asks for
                a frame: a document where nothing changes still runs none (the timers of this test
                are the only ones, a few of them)
            */
            const wait = (ms) => new Promise((done) => setTimeout(done, ms));

            await draw();

            /* What the tests before left running ends first: the bar of what was scrolled goes away */
            await wait(2000);

            /* The quietest of three half seconds: an event of the system (the window is on a desktop) is a frame too */
            let ran = Infinity;

            for (let i = 0; i < 3; i++) {
                const before = document.getFrameStats().frames;

                await wait(500);
                ran = Math.min(ran, document.getFrameStats().frames - before);
            }

            check("a document at rest runs no frame", ran <= 3 || ran, true);

            /* And one that changes still gets its frames */
            const box = document.createElement("div");

            box.style.cssText = "width: 10px; height: 10px; background: #f00";
            document.body.appendChild(box);

            const from = document.getFrameStats();

            await wait(200);
            box.style.width = "20px";
            await wait(200);

            const to = document.getFrameStats();

            check("a change is a frame, and is drawn", to.frames - from.frames >= 2 && to.drawn - from.drawn >= 2, true);
            box.remove();
        }
        /* }}} */

        /* {{{ What a style says that isn't a number : colors of any space, the color of the text, sheets that import */
        {
            const sheet = document.createElement("style"), swatch = document.createElement("div");
            const at = "position: absolute; left: 300px; top: 600px; width: 40px; height: 40px;";

            sheet.textContent = `@import "imported.css";
                .swatch { ${at} background-color: oklch(0.627955 0.257683 29.2339) }
                .swatch.mixed { background-color: color-mix(in srgb, rgb(255, 0, 0), rgb(0, 0, 255)) }
                .swatch.wide { background-color: color(display-p3 0 1 0) }
                .swatch.lined { background-color: rgb(255, 255, 255); color: rgb(0, 0, 255); border: 10px solid;
                                box-shadow: inset 0 0 0 14px }
                .swatch.lined.warm { color: rgb(255, 0, 0) }
                .app-region { background-color: rgb(0, 200, 0) }`;
            document.head.appendChild(sheet);
            swatch.className = "swatch";
            document.body.appendChild(swatch);
            await draw();
            check("a color of another space", `${getComputedStyle(swatch).backgroundColor} ${pixel(320, 620)}`,
                  "oklch(0.627955 0.257683 29.2339) 255,0,0");
            swatch.className = "swatch mixed";
            await draw();
            check("a mix of two colors", pixel(320, 620), "128,0,128");
            swatch.className = "swatch wide";
            await draw();
            check("a color the display can't show is the closest it can", pixel(320, 620), "0,255,0");
            swatch.className = "swatch lined";
            await draw();
            check("the color of the text, in a border and a shadow", `${pixel(305, 620)} ${pixel(315, 620)} ${pixel(330, 630)}`,
                  "0,0,255 0,0,255 255,255,255");
            swatch.className = "swatch lined warm";
            await draw();
            check("which follow it when it changes", `${pixel(305, 620)} ${pixel(315, 620)} ${pixel(330, 630)}`,
                  "255,0,0 255,0,0 255,255,255");
            swatch.className = "swatch imported";
            await draw();
            check("a sheet that is imported", pixel(320, 620), "1,2,3");
            swatch.className = "swatch app-region";
            await draw();
            check("a class named as a property of nidium", pixel(320, 620), "0,200,0");

            /* A value longer than any buffer */
            const long = `url("data:image/png;base64,${"A".repeat(20000)}")`;

            swatch.style.backgroundImage = long;
            await draw();
            check("a long value is whole", getComputedStyle(swatch).backgroundImage.length, long.length);
            swatch.remove();
            sheet.remove();
        }
        /* }}} */

        /* {{{ The sheets of the document, one by one, and what a script asks about styles */
        {
            const one = document.createElement("style"), two = document.createElement("style");
            const mark = document.createElement("div");
            const color = () => getComputedStyle(mark).color;

            one.textContent = ".mark { color: rgb(1, 1, 1); width: 11px }";
            two.textContent = ".mark { color: rgb(2, 2, 2) }";
            mark.className = "mark";
            document.head.append(one, two);
            document.body.appendChild(mark);
            await draw();
            check("the later sheet wins", color(), "rgb(2, 2, 2)");

            const between = document.createElement("style");

            between.textContent = ".mark { color: rgb(3, 3, 3); height: 13px }";
            document.head.insertBefore(between, two);
            await draw();
            check("a sheet put between two others is between them",
                  `${color()} ${getComputedStyle(mark).height}`, "rgb(2, 2, 2) 13px");

            two.textContent = ".mark { color: rgb(4, 4, 4) }";
            await draw();
            check("the text of a sheet that changes", color(), "rgb(4, 4, 4)");

            two.sheet.disabled = true;
            check("a sheet that is disabled, at once", color(), "rgb(3, 3, 3)");
            await draw();
            check("and after a frame", color(), "rgb(3, 3, 3)");
            two.sheet.disabled = false;
            between.media = "(max-width: 10px)";
            one.remove();
            await draw();
            check("a sheet for other media, and one that is removed",
                  `${color()} ${getComputedStyle(mark).height} ${getComputedStyle(mark).width}`, "rgb(4, 4, 4) auto auto");

            const adopted = new CSSStyleSheet();

            adopted.replaceSync(".mark { color: rgb(5, 5, 5) }");
            document.adoptedStyleSheets = [adopted];
            await draw();
            check("a sheet made by a script", color(), "rgb(5, 5, 5)");
            adopted.replaceSync(".mark { color: rgb(6, 6, 6) }");
            await draw();
            check("which is replaced", color(), "rgb(6, 6, 6)");
            document.adoptedStyleSheets = [];
            await draw();
            check("then dropped", `${color()} ${document.styleSheets.length >= 2} ${Array.from(document.styleSheets).includes(two.sheet)} ${document.styleSheets[0] instanceof CSSStyleSheet}`,
                  "rgb(4, 4, 4) true true true");
            between.remove();
            two.remove();

            check("media queries are asked to nidium",
                  [`(min-width: ${innerWidth}px)`, `(min-width: ${innerWidth + 1}px)`, "screen", "print",
                   `(prefers-color-scheme: ${window.colorScheme})`, "not all"].map((query) => matchMedia(query).matches).join(" "),
                  "true false true false true false");
            check("and what CSS supports",
                  [CSS.supports("display", "flex"), CSS.supports("display", "nothing"), CSS.supports("(display: flex) and (not (color: nothing))"),
                   CSS.supports("color: red"), CSS.supports("selector(a:has(b))"), CSS.supports("selector(:nothing)")].join(" "),
                  "true false true true true false");

            mark.style.cssText = "margin: 1px 2px; padding-top: 3px; padding-right: 3px; padding-bottom: 3px; padding-left: 3px";
            check("what a shorthand of the style of an element says of its longhands, and the reverse",
                  `${mark.style.marginTop} ${mark.style.marginLeft} ${mark.style.padding} ${mark.style.margin} [${mark.style.borderTopWidth}]`,
                  "1px 2px 3px 1px 2px []");
            mark.style.cssText = "";

            const computed = getComputedStyle(mark);
            const names = Array.from({ length: computed.length }, (unused, i) => computed.item(i));

            check("a computed style lists the longhands", `${names.length > 200} ${names.includes("margin-top")} ${names.includes("margin")}`,
                  "true true false");

            mark.style.left = "10px";
            mark.style.opacity = "1";
            await Animate(60, (style) => { style.left += 20; style.opacity = 0.5; style.color = "red"; }, mark.style).finished;
            check("Animate() with the style of an element", `${mark.style.left} ${mark.style.opacity} ${mark.style.color}`, "30px 0.5 red");
            mark.remove();
        }
        /* }}} */

        /* {{{ Transitions */
        {
            const style = document.createElement("style"), box = document.createElement("div"), told = [];
            const wait = (time) => new Promise((resolve) => setTimeout(resolve, time));
            const now = (name) => parseFloat(getComputedStyle(box)[name]);
            const between = (value, a, b) => value > a && value < b;

            style.textContent = `.fades { width: 100px; height: 20px; opacity: 1; background: rgb(255, 0, 0);
                                          transition: opacity 200ms linear, width 200ms linear 100ms }
                                 .fades.on { opacity: 0; width: 200px }`;
            document.head.append(style);
            box.className = "fades";

            for (const step of ["run", "start", "end", "cancel"]) {
                document.body.addEventListener(`transition${step}`, (e) => {
                    told.push(`${step} ${e.propertyName} ${e.elapsedTime} ${e.target === box} ${e.isTrusted}`);
                });
            }

            document.body.append(box);
            await draw();
            check("the first style isn't a transition", `${now("opacity")} ${told.length}`, "1 0");

            box.className = "fades on";
            check("a transition starts from the value before", now("opacity") > 0.9, true);
            await wait(80);
            check("a transition is in the middle, another waits", `${between(now("opacity"), 0.1, 0.9)} ${now("width")}`, "true 100");
            await wait(320);
            check("the transitions ended", `${now("opacity")} ${now("width")}`, "0 200");
            check("their events", told.sort().join(), ["end opacity 0.2 true true", "end width 0.2 true true", "run opacity 0 true true",
                  "run width 0 true true", "start opacity 0 true true", "start width 0 true true"].join());

            told.length = 0;
            box.className = "fades";
            await wait(80);
            const middle = now("opacity");
            box.className = "fades on";
            check("a transition turns back from where it is", Math.abs(now("opacity") - middle) < 0.1 && between(middle, 0.1, 0.9), true);
            await wait(350);
            check("and tells it", `${told.some((one) => one.startsWith("cancel opacity"))} ${now("opacity")}`, "true 0");

            told.length = 0;
            box.style.transition = "none";
            box.className = "fades";
            check("without a transition, at once", `${now("opacity")} ${now("width")}`, "1 100");
            await wait(50);
            check("and nothing is told", told.length, 0);

            box.style.transition = "";
            await draw();
            box.className = "fades on";
            await wait(60);
            box.remove();
            await wait(60);
            document.body.append(box);
            await draw();
            check("taken out while it runs, then put back", `${now("opacity")} ${now("width")}`, "0 200");
            box.remove();

            /* Moved and faded without another style : what is drawn, asked and pressed is the same thing */
            style.textContent += `
                .flies { position: absolute; left: 0; top: 0; width: 20px; height: 20px; background: rgb(255, 0, 0); transition: transform 300ms linear, opacity 300ms linear }
                .flies.on { transform: translateX(200px) }
                .field { position: absolute; left: 0; top: 0; width: 400px; height: 60px; background: rgb(255, 255, 255) }`;

            const field = document.createElement("div"), flies = document.createElement("div");
            const left = () => Math.round(nodeOf(flies).getBounds().left);

            field.className = "field";
            flies.className = "flies";
            field.append(flies);
            document.body.append(field);
            await draw();
            flies.className = "flies on";
            await wait(150);
            {
                await draw();
                const x = left();
                check("a box is where its transition is", `${between(x, 20, 199)} ${pixel(x + 10, 10) === "255,0,0"}`, "true true");
                flies.style.background = "rgb(0, 0, 255)";
                await draw();
                check("another style while it moves", pixel(left() + 10, 10) === "0,0,255", true);
            }
            await wait(300);
            await draw();
            check("it stays where it ends", `${left()} ${pixel(210, 10) === "0,0,255"} ${pixel(10, 10) === "255,255,255"}`, "200 true true");

            flies.style.opacity = "0";
            await wait(120);
            flies.style.transition = "none";
            flies.style.opacity = "1";
            await draw();
            check("a fade that is canceled leaves nothing", pixel(210, 10) === "0,0,255", true);
            field.remove();
            style.remove();
        }
        /* }}} */

        /* {{{ Animations (@keyframes) */
        {
            const style = document.createElement("style"), field = document.createElement("div"), told = [];
            const wait = (time) => new Promise((resolve) => setTimeout(resolve, time));
            const between = (value, a, b) => value > a && value < b;
            const now = (element, name) => parseFloat(getComputedStyle(element)[name]);
            const make = (className, content = "") => {
                field.innerHTML = `<div class="${className}">${content}</div>`;
                return field.firstChild;
            };
            const tell = (e) => told.push(`${e.type.slice(9)} ${e.animationName} ${e.elapsedTime} ${e.isTrusted} ${e instanceof AnimationEvent}`);

            style.textContent = `
                @keyframes slide { from { transform: translateX(0px) } to { transform: translateX(200px) } }
                @keyframes appear { from { opacity: 0 } }
                @keyframes grow { to { width: 200px } }
                @keyframes paint { 0%, 100% { background: rgb(0, 0, 255) } }
                .field { position: absolute; left: 0; top: 0; width: 400px; height: 60px; background: rgb(255, 255, 255) }
                .one { position: absolute; left: 0; top: 0; width: 20px; height: 20px; background: rgb(255, 0, 0) }
                .slides { animation: slide 400ms linear }
                .stays { animation: slide 100ms linear forwards }
                .appears { animation: appear 300ms linear }
                .grows { animation: grow 100ms linear 2 alternate }
                .painted { animation: paint 1s infinite }
                .still { animation-play-state: paused }
                .word { display: inline-block; width: 10px; height: 10px; animation: slide 400ms linear infinite }`;
            document.head.append(style);
            field.className = "field";
            document.body.append(field);

            for (const type of ["start", "iteration", "end", "cancel"]) {
                field.addEventListener(`animation${type}`, tell);
            }

            let box = make("one slides");

            await wait(150);
            await draw();
            {
                const x = Math.round(nodeOf(box).getBounds().left);
                check("a box is where its animation is", `${between(x, 20, 199)} ${pixel(x + 10, 10) === "255,0,0"}`, "true true");
            }
            await wait(400);
            await draw();
            check("it comes back at the end", `${pixel(10, 10)} ${pixel(210, 10)}`, "255,0,0 255,255,255");
            check("the events of an animation", told.join(), "start slide 0 true true,end slide 0.4 true true");

            told.length = 0;
            box = make("one stays");
            await wait(200);
            box.style.background = "rgb(0, 0, 255)";
            await draw();
            check("forwards : it stays at its end", `${pixel(10, 10)} ${pixel(210, 10)}`, "255,255,255 0,0,255");

            box = make("one appears");
            await draw();
            {
                const [, green] = pixel(10, 10).split(",");
                check("it fades in from its first frame", between(+green, 100, 256), true);
            }
            await wait(400);
            await draw();
            check("to the opacity it has", pixel(10, 10), "255,0,0");

            told.length = 0;
            box = make("one grows");
            await wait(400);
            check("its iterations, and the layout", `${now(box, "width")} ${told.join()}`,
                  "20 start grow 0 true true,iteration grow 0.1 true true,end grow 0.2 true true");

            box = make("one painted");
            await draw();
            check("a color", pixel(10, 10), "0,0,255");

            box = make("one slides");
            await wait(100);
            box.className = "one slides still";
            await draw();
            {
                const before = nodeOf(box).getBounds().left, frames = document.getFrameStats().frames;

                await wait(300);
                check("paused, without a frame", `${nodeOf(box).getBounds().left === before} ${between(before, 1, 199)} ${document.getFrameStats().frames - frames < 10}`,
                      "true true true");
            }
            told.length = 0;
            box.className = "one";
            await draw();
            check("canceled, it's in its place", `${pixel(10, 10)} ${told.join().slice(0, 12)}`, "255,0,0 cancel slide");

            box = make("", `text <span class="word"></span> text`);
            await wait(100);
            await draw();
            {
                const word = () => parseFloat(getComputedStyle(box.children[0]).transform.slice("translateX(".length));
                const before = word();

                await wait(50);
                check("in a line of text", between(before, 1, 199) && word() !== before, true);
            }

            box = make("one slides");
            await draw();
            field.style.display = "none";
            await wait(50);
            {
                const frames = document.getFrameStats().frames;

                await wait(300);
                check("nothing runs when it isn't displayed", document.getFrameStats().frames - frames < 10, true);
            }

            /* Out of view : no frame for what can't show */
            {
                const run = async (time = 250) => {
                    const frames = document.getFrameStats().frames;

                    await wait(time);
                    return document.getFrameStats().frames - frames;
                };
                const quiet = async () => { await draw(); await wait(50); return await run() < 6; };
                const more = document.createElement("style");

                more.textContent = `
                    @keyframes spin { to { transform: rotate(360deg) } }
                    @keyframes enter { from { transform: translateX(-600px) } to { transform: translateX(0px) } }
                    @keyframes far { from { transform: translateX(-600px) } to { transform: translateX(-500px) } }
                    @keyframes higher { to { height: 40px } }
                    @keyframes glow { to { background: rgb(0, 0, 255) } }
                    .scroller { position: absolute; left: 0; top: 0; width: 200px; height: 60px; overflow: auto }
                    .before { height: 600px }
                    .it { width: 20px; height: 20px; background: rgb(255, 0, 0) }
                    .spin { animation: spin 1s linear infinite }
                    .glow { animation: glow 1s linear infinite }
                    .higher { animation: higher 1s linear infinite }
                    .short { animation: glow 200ms linear 2 }
                    .enter { animation: enter 1s linear infinite }
                    .far { animation: far 1s linear infinite }
                    .fade { animation: appear 1s linear infinite }`;
                document.head.append(more);
                field.style.display = "";

                const scrolled = (name) => {
                    field.innerHTML = `<div class="scroller"><div class="before"></div><div class="it ${name}"></div><div class="before"></div></div>`;
                    return field.firstChild;
                };

                let scroller = scrolled("spin");
                check("a transform out of view runs no frame", await quiet(), true);
                scroller.scrollTop = 580;
                await draw();
                check("scrolled into view, it runs", await run() > 8, true);
                scroller.scrollTop = 0;
                check("and out of it, it doesn't", await quiet(), true);

                scroller = scrolled("glow");
                check("nor a color", await quiet(), true);
                scroller.scrollTop = 580;
                await draw();
                {
                    const [red, , blue] = pixel(10, 30).split(",").map(Number);
                    check("it's where it would be when it comes back", between(blue, 20, 255) && between(red, 0, 235), true);
                }

                scrolled("higher");
                await draw();
                check("what is laid out always runs", await run() > 8, true);

                told.length = 0;
                scrolled("short");
                await wait(550);
                check("the events come on time", told.join(), "start glow 0 true true,iteration glow 0.2 true true,end glow 0.4 true true");

                field.innerHTML = `<div class="one enter"></div>`;
                field.style.overflow = "hidden";
                await draw();
                check("what starts out of view and comes in runs", await run() > 8, true);
                field.innerHTML = `<div class="one far"></div>`;
                check("what never comes in doesn't", await quiet(), true);
                field.innerHTML = `<div class="one far"><div style="position: absolute; left: 540px; top: 0; width: 10px; height: 10px; background: rgb(0, 0, 255)"></div></div>`;
                await draw();
                check("but for what it has that does", await run() > 8, true);
                field.innerHTML = `<div class="one fade"></div>`;
                await draw();
                check("a fade from nothing runs", await run() > 8, true);

                /* On a board that is moved and scaled */
                const board = (transform, more = "", name = "spin") => {
                    field.innerHTML = `<div style="position: absolute; left: 0; top: 0; width: 0; height: 0; transform-origin: 0 0; transform: ${transform}">
                        <div class="slot" style="position: absolute; left: 0; top: 0; width: 100px; height: 100px; transform: translate(3000px, 0px); ${more}">
                            <div class="it ${name}" style="position: absolute; left: 40px; top: 40px"></div></div></div>`;
                    return field.firstChild;
                };

                let at = board("scale(1)");
                check("out of view by a transform of what it's in", await quiet(), true);
                at.style.transform = "scale(1) translate(-3000px, 0px)";
                await draw();
                check("the board moves, it's in view", await run() > 8, true);
                at.style.transform = "scale(0.01)";
                await draw();
                check("the board is far, it's in view", await run() > 8, true);
                /* (a new one : the end of an iteration runs a few frames) */
                at = board("scale(0.01)");
                await draw();
                at.style.transform = "scale(4)";
                check("the board is near, it isn't", await quiet(), true);
                at = board("translate(-3000px, 0px)", "overflow: hidden", "far");
                check("out of what clips it, on a board", await quiet(), true);
                at.firstElementChild.style.overflow = "";
                at.style.transform = "translate(-2400px, 0px)";
                await draw();
                check("and not clipped anymore", await run() > 8, true);
                at = board("translate(-3000px, 0px)", "animation: far 1s linear infinite");
                await draw();
                check("in something that moves too, it's not known", await run() > 8, true);

                /* Many parts of the window that change : each one is drawn, not all that is between them */
                if (document.getFrameStats().partial > 0) {
                    field.innerHTML = Array.from({ length: 12 }, (_, i) => `<div class="it glow"
                        style="position: absolute; width: 4px; height: 4px; left: ${(i % 4) * 60}px; top: ${Math.floor(i / 4) * 60}px"></div>`).join("");
                    await draw();
                    await wait(50);

                    const before = document.getFrameStats();

                    await wait(200);

                    const after = document.getFrameStats(), pixels = (after.pixels - before.pixels) / (after.drawn - before.drawn);

                    check("twelve that change in a square of 184", pixels < 184 * 184 * devicePixelRatio ** 2 / 4, true);
                }

                field.style.overflow = "";
                more.remove();
            }

            /* Element.animate() */
            {
                const x = (element) => Math.round(nodeOf(element).getBounds().left);
                const width = (element) => Math.round(now(element, "width"));
                const fails = (run) => { try { run(); return "nothing"; } catch (e) { return e.name; } };
                const slide = [{ transform: "translateX(0px)" }, { transform: "translateX(200px)" }];
                const near = (value, wanted, by = 40) => Math.abs(value - wanted) <= by;

                box = make("one");
                let a = box.animate(slide, 400);

                check("it waits for a frame", `${a.playState} ${a.pending} ${a.currentTime} ${a.startTime}`, "running true 0 null");
                await a.ready;
                check("then it plays", `${a.playState} ${a.pending} ${between(a.startTime, 0, document.timeline.currentTime + 1)}`, "running false true");
                await wait(150);
                await draw();
                check("the box is where it says", `${near(x(box), a.currentTime / 2, 25)} ${pixel(x(box) + 10, 10)}`, "true 255,0,0");
                a.onfinish = (e) => told.push(`${e.type} ${e.currentTime} ${e instanceof AnimationPlaybackEvent}`);
                told.length = 0;
                check("finished gives the animation", await a.finished === a, true);
                await draw();
                check("it's over", `${x(box)} ${a.playState} ${told.join()} ${box.getAnimations().length}`, "0 finished finish 400 true 0");

                /* What it's given */
                a = box.animate({ width: ["40px", "80px", "100px"], opacity: 0.5 }, { duration: 1000, easing: "linear", fill: "both", id: "w" });
                a.pause();
                a.currentTime = 250;
                check("keyframes by property, seen at once", `${width(box)} ${now(box, "opacity")} ${a.id}`, "60 0.875 w");
                a.currentTime = 750;
                check("and further", width(box), 90);
                check("getKeyframes()", a.effect.getKeyframes().map((k) => `${k.computedOffset}:${k.width}:${k.opacity}`).join(),
                      "0:40px:undefined,0.5:80px:undefined,1:100px:0.5");
                a.cancel();
                check("canceled, nothing is left of it", `${width(box)} ${a.playState} ${a.currentTime}`, "20 idle null");

                a = box.animate([{ width: "0px", easing: "steps(2, end)" }, { width: "100px", offset: 0.5 }, { width: "200px" }],
                                { duration: 1000, fill: "forwards" });
                a.pause();
                a.currentTime = 300;
                const early = width(box);
                a.currentTime = 750;
                check("an offset, and an easing for each", `${early} ${width(box)}`, "50 150");
                a.effect.setKeyframes([{ width: "10px" }, { width: "30px" }]);
                a.currentTime = 500;
                check("setKeyframes()", width(box), 20);
                a.effect.updateTiming({ duration: 2000 });
                check("updateTiming()", `${width(box)} ${a.effect.getComputedTiming().endTime}`, "15 2000");
                a.cancel();

                a = box.animate([{ width: "0px" }, { width: "100px" }], { duration: 100, iterations: 2.5, direction: "alternate", fill: "both" });
                a.finish();
                await draw();
                check("a part of an iteration, where it ends", `${width(box)} ${a.currentTime} ${a.effect.getComputedTiming().activeDuration}`, "50 250 250");
                a.cancel();
                a = box.animate([{ width: "0px" }, { width: "100px" }], { duration: 0, fill: "forwards" });
                await a.finished;
                check("without a duration", width(box), 100);
                a.cancel();

                /* Speed, direction */
                a = box.animate([{ width: "0px" }, { width: "100px" }], { duration: 1000, easing: "ease-in" });
                await a.ready;
                a.currentTime = 700;
                const forth = width(box);
                a.reverse();
                await a.ready;
                await draw();
                const back = width(box);
                await wait(200);
                await draw();
                check("reverse() goes back the same way", `${near(back, forth, 8)} ${width(box) < back - 10} ${a.playbackRate}`, "true true -1");
                a.updatePlaybackRate(-20);
                await a.finished;
                await draw();
                check("to its start", `${a.currentTime} ${a.playState} ${width(box)}`, "0 finished 20");
                a = box.animate([{ width: "0px" }, { width: "100px" }], { duration: 300, iterations: 2, direction: "alternate", fill: "both" });
                a.playbackRate = -1;
                a.play();
                await a.ready;
                await wait(60);
                check("backwards from its end", between(width(box), 5, 60), true);
                await a.finished;
                await draw();
                check("it stays at its start", width(box), 0);
                a.cancel();

                /* Pause and play again */
                a = box.animate(slide, 1000);
                await wait(120);
                a.pause();
                await a.ready;
                await draw();
                {
                    const at = x(box), frames = document.getFrameStats().frames;

                    await wait(250);
                    check("paused, without a frame", `${a.playState} ${x(box) === at} ${at > 5} ${document.getFrameStats().frames - frames < 6}`, "paused true true true");
                    a.play();
                    await a.ready;
                    await wait(100);
                    await draw();
                    check("it goes on from there", `${x(box) > at + 5} ${near(x(box), at + 25, 25)}`, "true true");
                }
                told.length = 0;
                a.oncancel = (e) => told.push(e.type);
                a.finished.catch((e) => told.push(e.name));
                a.cancel();
                await wait(20);
                check("cancel() tells", told.sort().join(), "AbortError,cancel");

                /* With the styles */
                box = make("one slides");
                box.style.animationDuration = "10s";
                a = box.animate([{ transform: "translateX(50px)" }, { transform: "translateX(50px)" }], 10000);
                await draw();
                check("above an @keyframes", x(box), 50);
                const b = box.animate([{ transform: "translateX(70px)" }, { transform: "translateX(70px)" }], 10000);
                await draw();
                check("the last one wins", `${x(box)} ${box.getAnimations().length} ${document.getAnimations().length} ${field.getAnimations({ subtree: true })[1] === b}`, "70 2 2 true");
                b.cancel();
                await draw();
                check("then the one under it", x(box), 50);
                a.cancel();

                box = make("one");
                a = box.animate({ transform: "translateX(90px)" }, { duration: 50, fill: "forwards" });
                await a.finished;
                a.commitStyles();
                a.cancel();
                await draw();
                check("commitStyles()", `${x(box)} ${box.style.transform}`, "90 translateX(90px)");
                box.style.transform = "";
                a = box.animate({ transform: "translateX(90px)" }, { duration: 50, fill: "forwards" });
                await a.finished;
                box.animate({ transform: "translateX(30px)" }, { duration: 50, fill: "forwards" });
                await wait(120);
                await draw();
                check("what a newer one covers is let go", `${a.replaceState} ${box.getAnimations().length} ${x(box)}`, "removed 1 30");
                box = make("one");
                box.style.transform = "translateX(30px)";
                a = box.animate({ transform: "translateX(10px)" }, { duration: 1000, composite: "add", fill: "forwards" });
                a.finish();
                await draw();
                check("added to the value of the element", x(box), 40);

                /* Out of the document, and back */
                box = make("one");
                a = box.animate([{ width: "0px" }, { width: "100px" }], { duration: 400, fill: "forwards" });
                await wait(50);
                box.remove();
                await wait(150);
                field.append(box);
                await draw();
                check("it went on while its element was out", between(width(box), 40, 95), true);
                box.style.display = "none";
                await a.finished;
                box.style.display = "";
                await draw();
                check("and ended while it wasn't displayed", width(box), 100);
                {
                    const alone = document.createElement("div");
                    const one = alone.animate({ opacity: 0 }, 60);

                    check("without a document at all", await one.finished === one, true);
                }

                /* Delays */
                a = make("one").animate(slide, { duration: 100, delay: 150, endDelay: 100, fill: "none" });
                await a.ready;
                await wait(60);
                check("its delay", `${x(field.firstChild)} ${a.playState}`, "0 running");
                {
                    const began = performance.now() - a.currentTime;

                    await a.finished;
                    check("its end has one too", near(performance.now() - began, 350, 30), true);
                }

                check("what isn't right is refused", [
                    fails(() => box.animate(3, 100)), fails(() => box.animate([], { duration: -1 })), fails(() => box.animate([], { easing: "fast" })),
                    fails(() => box.animate([{ offset: 0.6 }, { offset: 0.2 }], 100)), fails(() => box.animate([], { fill: "all" })),
                    fails(() => box.animate([], { iterations: Infinity, duration: 10 }).finish()), fails(() => box.animate([], { pseudoElement: "::before" }))
                ].join(), "TypeError,TypeError,TypeError,TypeError,TypeError,InvalidStateError,NotSupportedError");
                check("what nothing can be made of does nothing", box.animate({ nothing: 3, width: "a}b" }, 10) instanceof Animation, true);
                await wait(30);

                /* Out of view, as the ones of CSS */
                field.innerHTML = `<div style="position: absolute; left: 0; top: 0; width: 200px; height: 60px; overflow: auto"><div style="height: 600px"></div><div style="height: 20px"></div></div>`;
                a = field.firstChild.lastChild.animate({ transform: "rotate(360deg)" }, { duration: 500, iterations: Infinity });
                await wait(80);
                {
                    const frames = document.getFrameStats().frames;

                    await wait(250);
                    check("out of view, it runs no frame", document.getFrameStats().frames - frames < 6, true);
                }
                a.cancel();
            }

            /* The styles in a block of Animate() */
            {
                const { linear } = Animate.ease;
                const shown = (element, name) => getComputedStyle(element).getPropertyValue(name);
                const near = (value, wanted, by = 15) => Math.abs(parseFloat(value) - wanted) <= by;
                const go = (options, set) => Animate(typeof options === "number" ? { duration: options, ease: linear } : { ease: linear, ...options }, set);
                const only = (element) => element.getAnimations()[0];

                check("the longhands of a property", `${DisplayTree.longhands("inset").sort().join()} ${DisplayTree.longhands("left")} ${DisplayTree.longhands("--a").length}`,
                      "bottom,left,right,top left 0");

                box = make("one");
                box.style.left = "50px";
                let a = go(300, () => {
                    box.style.left = "150px";
                    box.style.transform = "translateX(100px)";
                    box.style.backgroundColor = "rgb(0, 0, 255)";
                    box.style.display = "flex";
                });

                check("the style says where it goes, the display where it is", `${box.style.left} ${shown(box, "left")} ${shown(box, "display")}`, "150px 50px flex");
                check("it plays", `${a.playing} ${a.duration} ${box.getAnimations().length}`, "true 300 1");
                await wait(150);
                a.pause();
                await draw();
                const half = parseFloat(shown(box, "left"));
                check("halfway", `${near(half, 100, 30)} ${near(shown(box, "transform").slice(11), half - 50, 1)} ${/^rgb\(\d+, 0, \d+\)$/.test(shown(box, "background-color"))}`,
                      "true true true");
                await wait(40);
                check("paused", `${parseFloat(shown(box, "left")) === half} ${a.playing}`, "true false");
                a.resume();
                check("then over", `${a.playing} ${await a.finished} ${shown(box, "left")} ${a.playing} ${box.getAnimations().length}`, "true true 150px false 0");

                /* What has nothing in between, a shorthand, a value that is taken away, the whole style */
                box = make("one");
                box.style.cssText = "height: auto; top: 40px; width: 20px";
                a = go(1000, () => {
                    box.style.height = "60px";
                    box.style.margin = "100px 50px";
                    box.style.removeProperty("top");
                    box.style.cssText += "; width: 120px";
                });
                only(box).pause();
                only(box).currentTime = 500;
                check("nothing in between is set at once, the others go there",
                      ["height", "margin-top", "margin-left", "top", "width"].map((name) => shown(box, name)).join(), "60px,50px,25px,20px,70px");
                a.finish();
                check("finish()", `${await a.finished} ${shown(box, "margin-top")} ${shown(box, "width")} ${box.getAnimations().length}`, "true 100px 120px 0");

                /* reverse, loop */
                box = make("one");
                box.style.left = "10px";
                a = go({ duration: 100, reverse: true, loop: 2 }, () => { box.style.left = "110px"; });
                check("with reverse, the style is the one it ends with", `${box.style.cssText} ${only(box).effect.getTiming().iterations}`, "left: 10px; 4");
                only(box).pause();
                only(box).currentTime = 150;
                const back = shown(box, "left");
                only(box).play();
                check("it comes back", `${back} ${await a.finished} ${shown(box, "left")}`, "60px true 10px");
                a = go({ duration: 100, loop: true }, () => { box.style.left = "90px"; });
                await wait(130);
                a.finish();
                check("one that never ends goes to its end", `${await a.finished} ${shown(box, "left")}`, "true 90px");

                /* The last one that sets a property has it */
                box = make("one");
                a = go(400, () => { box.style.inset = "100px auto auto 100px"; });
                await wait(150);
                const left = parseFloat(shown(box, "left"));
                let b = go(60, () => { box.style.left = "0px"; });
                check("another block starts from what shows", `${left > 5} ${near(shown(box, "left"), left, 0.01)}`, "true true");
                await b.finished;
                await wait(20);
                check("and only takes what it sets", `${shown(box, "left")} ${parseFloat(shown(box, "top")) > left} ${a.playing}`, "0px true true");
                box.style.top = "7px";
                check("a value that is set takes it back", `${shown(box, "top")} ${await a.finished} ${a.playing}`, "7px false false");
                a = go(300, () => { box.style.top = "107px"; });
                box.style.top = "107px";
                check("the same one doesn't", a.playing, true);
                await wait(100);
                a.stop();
                check("stop() leaves it there", `${box.style.top === shown(box, "top")} ${between(parseFloat(box.style.top), 8, 100)} ${await a.finished}`, "true true false");

                /* A spring goes on at the speed there was */
                const spring = Animate.spring({ stiffness: 200, damping: 15 });
                box = make("one");
                a = Animate(spring, () => { box.style.left = "200px"; });
                check("a spring has its own duration", Math.abs(a.duration - Animate(spring, () => {}).duration) < 1 && a.duration > 500, true);
                await wait(90);
                await draw();
                const start = parseFloat(shown(box, "left"));
                b = Animate(spring, () => { box.style.left = "0px"; });
                only(box).pause();
                only(box).currentTime = 20;
                check("it first goes further, then comes back", parseFloat(shown(box, "left")) > start, true);
                b.finish();

                /* The curves are the ones of the canvases */
                box = make("one");
                check("the easings", ["outBack", "outElastic", "outBounce", "inOutCubic", "inOut"].filter((name) => {
                    const one = Animate(1000, Animate.ease[name], () => { box.style.left = "100px"; });

                    only(box).pause();
                    only(box).currentTime = 300;
                    const right = near(shown(box, "left"), Animate.ease[name](0.3) * 100, 0.3);
                    one.finish();
                    box.style.left = "0px";

                    return !right;
                }).join(), "");

                /* A block that throws, an element that isn't displayed, a canvas or an object with it, a block in another */
                try {
                    go(200, () => { box.style.left = "5px"; throw new Error("no"); });
                } catch (e) {
                    check("a block that throws sets what it set", `${e.message} ${shown(box, "left")} ${box.getAnimations().length}`, "no 5px 0");
                }

                const alone = document.createElement("div"), object = { x: 0 };
                a = go(5000, () => { alone.style.left = "5px"; });
                check("out of the document, it's set", `${alone.style.left} ${await a.finished}`, "5px true");
                a = Animate({ duration: 100, ease: linear }, (o) => { o.x = 10; box.style.left = "105px"; }, object);
                await wait(60);
                check("with an object", `${object.x > 0 && object.x < 10} ${near(shown(box, "left"), 5 + object.x * 10, 20)}`, "true true");
                check("both end", `${await a.finished} ${object.x} ${shown(box, "left")}`, "true 10 105px");
                a = go(200, () => {
                    b = go(1000, () => { box.style.top = "50px"; });
                    box.style.left = "0px";
                });
                check("a block in another", box.getAnimations().map((one) => one.effect.getTiming().duration).join(), "1000,200");
                a.finish();
                b.finish();
            }

            field.remove();
            style.remove();
        }
        /* }}} */

        /* {{{ Transforms */
        {
            const style = document.createElement("style"), host = document.createElement("div");

            style.textContent = `#moved { position: absolute; left: 0; top: 0; width: 400px; height: 400px; background: rgb(255, 255, 255); }
                                 .t { position: absolute; left: 100px; top: 100px; width: 80px; height: 20px; background: rgb(255, 0, 0); }
                                 .half { position: absolute; left: 40px; top: 0; width: 40px; height: 20px; background: rgb(0, 255, 0); }
                                 .turned { transform: rotate(90deg) }`;
            host.id = "moved";
            document.head.append(style);
            document.body.append(host);

            const WHITE = "255,255,255", RED = "255,0,0", GREEN = "0,255,0", BLUE = "0,0,255";
            const show = async (css, inner = `<div class="half"></div>`) => {
                host.innerHTML = `<div class="t">${inner}</div>`;
                host.firstChild.style.cssText = css;
                await draw();
                return host.firstChild;
            };
            const at = (...points) => points.map(([x, y]) => pixel(x, y)).join(" ");
            const rect = (node) => { const b = nodeOf(node).getBounds(); return [b.left, b.top, b.width, b.height].map((v) => Math.round(v * 10) / 10).join(" "); };

            const press = (x, y) => { for (const type of ["mousemove", "mousedown", "mouseup"]) mouse(type, host, x, y); };

            /* The box is from 100 to 180 and from 100 to 120, its middle is 140, 110 */
            let box = await show("transform: rotate(90deg)");
            check("rotate()", at([140, 75], [140, 145], [105, 110]), `${RED} ${GREEN} ${WHITE}`);
            check("where it's displayed", rect(box), "130 70 20 80");
            box = await show("transform: translate(50%, -200%)");
            check("translate() with percentages of its size", at([145, 70], [215, 70], [105, 110]), `${RED} ${GREEN} ${WHITE}`);
            box = await show("transform: translateX(calc(100% + 20px)) scale(0.5)");
            check("a sum, then another function", rect(box), "220 105 40 10");
            box = await show("transform: scale(0.5) translateX(100px)");
            check("the order of the functions", rect(box), "170 105 40 10");
            box = await show("translate: 10px 20px; rotate: 90deg; scale: 2; transform: translateX(10px)");
            check("translate, rotate, scale, then transform", rect(box), "130 70 40 160");
            box = await show("transform: scale(2); transform-origin: left 10px");
            check("transform-origin", rect(box), "100 90 160 40");
            box = await show("transform: scale(2); transform-origin: 100% 100%");
            check("in percentages", rect(box), "20 80 160 40");
            box = await show("transform: matrix(0, 1, -1, 0, 0, 0)");
            check("matrix()", rect(box), "130 70 20 80");
            box = await show("transform: skewX(45deg)");
            check("skewX()", rect(box), "90 100 100 20");
            box = await show("transform: translate3d(10px, 0, 0) rotateY(180deg) translateZ(5px)");
            check("3D, seen from the front", `${rect(box)} ${at([115, 110], [185, 110])}`, `110 100 80 20 ${GREEN} ${RED}`);
            box = await show("transform: scale(0)");
            check("scale(0)", at([140, 110]), WHITE);
            box = await show("-webkit-transform: translateY(50px)");
            check("with its prefix", rect(box), "100 150 80 20");

            /* It changes */
            box.className = "t turned";
            box.style.cssText = "";
            await draw();
            check("by a class", at([140, 75], [105, 110], [105, 160]), `${RED} ${WHITE} ${WHITE}`);
            box.className = "t";
            await draw();
            check("then without", at([140, 75], [105, 110]), `${WHITE} ${RED}`);
            box.style.transform = "translateX(100px)";
            box.style.width = "40px";
            await draw();
            check("with another size", rect(box), "200 100 40 20");
            box.style.cssText = "display: none; transform: translateX(100px)";
            await draw();
            box.style.display = "";
            await draw();
            check("displayed again", rect(box), "200 100 80 20");
            check("its computed value", getComputedStyle(box).transform, "translateX(100px)");

            /* The mouse */
            box = await show("transform: rotate(90deg) scale(2); border: 1px solid rgb(0, 0, 255); box-sizing: border-box");
            {
                const got = [], half = box.firstChild;

                for (const type of ["mousedown", "click"]) {
                    host.addEventListener(type, (ev) => got.push(`${type} ${ev.target === half ? "half" : ev.target === box ? "box" : "host"} ${Math.round(ev.offsetX)} ${Math.round(ev.offsetY)} ${ev.clientX}`));
                }

                /* It's from 120 to 160, and from 30 to 190 */
                press(140, 50);
                press(140, 150);
                press(105, 110);
                await draw();
                check("the mouse finds it", got.join(), "mousedown box 9 9 140,click box 9 9 140,mousedown half 19 9 140,click half 19 9 140,mousedown host 105 110 105,click host 105 110 105");
            }

            /* A text, a span, what is placed in it */
            box = await show("transform: translateX(100px); white-space: nowrap", `some <span id="sp">text</span>`);
            check("a span in it", Math.round(nodeOf(document.getElementById("sp")).getBounds().left) > 210, true);
            host.innerHTML = `<div style="margin: 50px; height: 40px"><i class="half" style="left: 10px"></i></div>`;
            await draw();
            check("an absolute box, in one that isn't positioned", rect(host.querySelector("i")), "10 0 40 20");
            host.firstChild.style.transform = "translateX(0)";
            await draw();
            check("nor when it has a transform", rect(host.querySelector("i")), "60 50 40 20");
            host.firstChild.style.transform = "";
            await draw();
            check("then has none", rect(host.querySelector("i")), "10 0 40 20");

            /* What can be in it, or with it */
            box = await show("transform: rotate(180deg); overflow: hidden", `<div class="half" style="left: 60px"></div>`);
            check("overflow: hidden", at([105, 110], [90, 110], [175, 110]), `${GREEN} ${WHITE} ${RED}`);
            box = await show("transform: translateY(100px); opacity: 0.5");
            /* A half is 127 or 128 : Ganesh and Graphite don't round it the same way */
            check("opacity", at([110, 210], [110, 110]).replace(/128/g, "127"), `255,127,127 ${WHITE}`);
            box = await show("transform: rotate(90deg); box-shadow: 0 0 0 5px rgb(0, 0, 255); border-radius: 2px");
            check("a shadow", at([140, 67], [140, 152], [95, 110]), `${BLUE} ${BLUE} ${WHITE}`);
            box = await show("transform: rotate(90deg)", `<canvas width="80" height="20"></canvas>`);
            box.firstChild.getContext("2d").fillStyle = "rgb(0, 0, 255)";
            box.firstChild.getContext("2d").fillRect(0, 0, 40, 20);
            await draw();
            check("a <canvas>", at([140, 75], [140, 145]), `${BLUE} ${RED}`);

            /* A text field : the mouse puts the caret where it's seen */
            box = await show("transform: translate(50px, 100px) scale(2); transform-origin: 0 0; width: 150px; height: 30px",
                             `<input id="tf" value="aaaaaaaaaa" style="font: 16px sans-serif; width: 140px"/>`);
            {
                const field = document.getElementById("tf"), b = nodeOf(field).getBounds();

                press(b.left + b.width - 10, b.top + b.height / 2);
                await draw();
                check("its end", field.selectionStart, 10);
                press(b.left + 6, b.top + b.height / 2);
                await draw();
                check("its start", field.selectionStart, 0);
                press(b.left + 60, b.top + b.height / 2);
                await draw();
                check("in between", field.selectionStart > 1 && field.selectionStart < 5, true);
                field.blur();
            }

            /* What scrolls */
            const rows = (n, css = "") => Array.from({ length: n }, (unused, i) => `<div class="row" style="height: 20px; ${css}"><b>${i}</b></div>`).join("");
            box = await show("transform: translate(100px, 100px); width: 100px; height: 100px; overflow-y: auto", rows(50));
            box.children[40].scrollIntoView();
            await draw();
            check("scrollIntoView() in it", box.scrollTop, 800);
            check("the lane of its scroll bar", [viewport.displayTree.scrollBarEvent("mousemove", 297, 250) !== null,
                                                viewport.displayTree.scrollBarEvent("mousemove", 197, 150) !== null].join(), "true,false");
            box = await show("width: 100px; height: 100px; overflow-y: auto", rows(50));
            box.children[40].style.transform = "translateY(-200px)";
            box.children[40].scrollIntoView();
            await draw();
            check("scrollIntoView() of what is moved", box.scrollTop, 600);

            /* A long list that moves itself, as the virtual ones of the web do */
            const has = (row) => nodeOf(row.firstChild).getBounds() !== null && nodeOf(row).getRuns().length > 0;
            box = await show("width: 100px; height: 100px; overflow-y: auto",
                             `<div style="height: 20000px"><div id="vl">${rows(400)}</div></div>`);
            document.getElementById("vl").style.transform = "translateY(6000px)";
            box.scrollTop = 6000;
            await draw();
            await draw();
            {
                const list = document.getElementById("vl");
                const hidden = nodeOf(list.children[200]);

                check("a long list moved where it's scrolled to", rect(list.children[0]), "100 100 100 20");
                screen = document.getScreenData();
                let dark = 0;
                for (let y = 100; y < 200; y++) for (let x = 100; x < 120; x++) if (pixel(x, y) !== RED) dark++;
                check("its rows have their text", dark > 100, true);
                check("the others are still not made", hidden.hasCanvas && nodeOf(list.children[200].firstChild).hasCanvas, false);
            }

            /* A row that comes to what is seen with a transform */
            box = await show("width: 100px; height: 100px; overflow-y: auto", `<div id="vl">${rows(400)}</div>`);
            box.firstChild.children[300].style.cssText += "transform: translateY(-6000px); background: rgb(0, 0, 255)";
            await draw();
            await draw();
            check("a far row, moved to the first", `${rect(box.firstChild.children[300])} ${has(box.firstChild.children[300])}`, "100 100 100 20 true");

            host.remove();
            style.remove();
        }
        /* }}} */

        /* {{{ What moves as a whole : drawn once in a texture, for as long as it's the same (Context::movesAsOne()) */
        {
            const holder = document.createElement("div");

            holder.style.cssText = "position: absolute; left: 0px; top: 0px; width: 600px; height: 400px; background: rgb(255, 255, 255); overflow: hidden; z-index: 100";
            document.body.appendChild(holder);

            const textures = () => document.getFrameStats().moving;
            /* 40 cells of 20 pixels, one color in two, in a panel of 200x80 at 100,100 */
            const cells = Array.from({ length: 40 }, (unused, i) => `<div style="position: absolute; left: ${(i % 10) * 20}px; top: ${Math.floor(i / 10) * 20}px; width: 20px; height: 20px; background: ${i % 2 ? "rgb(0, 0, 255)" : "rgb(255, 0, 0)"}"></div>`).join("");
            const show = async (css = "", inner = cells) => {
                holder.innerHTML = `<div style="position: absolute; left: 100px; top: 100px; width: 200px; height: 80px; background: rgb(0, 255, 0); ${css}">${inner}</div>`;
                await frames(3);
                return holder.firstChild;
            };
            const move = async (panel, from, to, transform = (n) => `translateX(${n}px)`) => {
                const step = from < to ? 1 : -1;

                for (let n = from; n !== to + step; n += step) {
                    panel.style.transform = transform(n);
                    await frames(1);
                }
            };
            const at = (...points) => {
                screen = document.getScreenData();
                return points.map(([x, y]) => pixel(x, y)).join(" ");
            };
            const RED = "255,0,0", BLUE = "0,0,255", GREEN = "0,255,0", WHITE = "255,255,255";

            let panel = await show(), before = textures();
            await move(panel, 1, 20);
            check("drawn once while it moves", textures() - before, 1);
            check("its pixels", at([130, 110], [150, 110], [115, 110], [325, 110]), [RED, BLUE, WHITE, WHITE].join(" "));

            panel.children[0].style.background = "rgb(0, 255, 0)";
            await move(panel, 21, 22);
            check("what changes in it shows at once", at([130, 110], [150, 110]), [GREEN, BLUE].join(" "));
            await move(panel, 23, 30);
            check("and it's drawn once more", textures() - before, 2);
            check("still there", at([140, 110], [160, 110]), [GREEN, BLUE].join(" "));

            before = textures();
            await frames(12);
            check("nothing is drawn again once it stopped", textures() - before, 0);
            check("the same pixels", at([140, 110], [160, 110]), [GREEN, BLUE].join(" "));

            /* It changes at each frame */
            panel = await show();
            before = textures();
            for (let i = 1; i < 30; i++) {
                panel.style.transform = `translateX(${i}px)`;
                panel.children[0].style.width = `${10 + i % 7}px`;
                await frames(1);
            }
            check("no texture of what changes at each frame", textures() - before, 0);

            /* From out of the window */
            panel = await show("left: -200px");
            before = textures();
            await move(panel, 1, 150, (n) => `translateX(${n * 2}px)`);
            check("what comes in was drawn once", textures() - before <= 1, true);
            check("all of it is there", at([110, 110], [130, 110], [290, 110]), [RED, BLUE, BLUE].join(" "));

            /* What clips in it */
            panel = await show("", `<div style="position: absolute; left: 20px; top: 0px; width: 30px; height: 80px; overflow: hidden"><div style="position: absolute; left: -20px; top: 0px; width: 200px; height: 80px">${cells}</div></div>${"<div style=\"position: absolute; left: 190px; top: 0px; width: 5px; height: 5px; background: rgb(0, 0, 0)\"></div>".repeat(16)}`);
            before = textures();
            await move(panel, 1, 20);
            check("a box that clips, in it", textures() - before, 1);
            check("clipped with it", at([130, 110], [145, 110], [165, 110], [175, 110]), [GREEN, BLUE, RED, GREEN].join(" "));

            /* A transform in it is in the texture */
            panel = await show("", `${cells}<div style="position: absolute; left: 0px; top: 0px; width: 20px; height: 20px; background: rgb(0, 255, 0); transform: translateX(60px)"></div>`);
            before = textures();
            await move(panel, 1, 20);
            check("a transform in it", textures() - before, 1);
            check("which is where it has to be", at([130, 110], [190, 110], [210, 110]), [RED, GREEN, RED].join(" "));

            panel.lastChild.style.transform = "translateX(100px)";
            await move(panel, 21, 22);
            check("it changes at once", at([192, 110], [232, 110]), [BLUE, GREEN].join(" "));
            await move(panel, 23, 30);
            check("then it's drawn once more", textures() - before, 2);

            /* The picture while it moves is the one it has once stopped, which is drawn without the texture. |css| : of the panel */
            const inner = {
                "turned": `<div style="position: absolute; left: 60px; top: 10px; width: 60px; height: 40px; background: rgb(0, 255, 0); transform: rotate(90deg)"><div style="position: absolute; left: 0px; top: 0px; width: 20px; height: 20px; background: rgb(0, 0, 0)"></div></div>`,
                "a box that clips in what is turned": `<div style="position: absolute; left: 60px; top: 10px; width: 60px; height: 40px; background: rgb(0, 255, 0); overflow: hidden; transform: rotate(90deg)"><div style="position: absolute; left: 40px; top: 0px; width: 60px; height: 20px; background: rgb(0, 0, 0)"></div></div>`,
                "turned in a box that clips": `<div style="position: absolute; left: 40px; top: 0px; width: 40px; height: 40px; overflow: hidden"><div style="position: absolute; left: 0px; top: 10px; width: 80px; height: 20px; background: rgb(0, 255, 0); transform: rotate(90deg)"></div></div>`,
                "half turned in a box that clips": `<div style="position: absolute; left: 60px; top: 10px; width: 40px; height: 40px; overflow: hidden"><div style="position: absolute; left: -20px; top: -20px; width: 80px; height: 80px; background: rgb(0, 255, 0); transform: rotate(45deg)"></div></div>`,
                "one in another, that both clip": `<div style="position: absolute; left: 40px; top: 0px; width: 80px; height: 60px; overflow: hidden; background: rgb(0, 255, 0); transform: scale(0.5)"><div style="position: absolute; left: 40px; top: 20px; width: 60px; height: 60px; overflow: hidden; background: rgb(0, 0, 0); transform: rotate(180deg)"><div style="position: absolute; left: 30px; top: 30px; width: 60px; height: 60px; background: rgb(255, 255, 255)"></div></div></div>`,
                "translucent": `<div style="position: absolute; left: 60px; top: 10px; width: 60px; height: 40px; background: rgb(0, 255, 0); opacity: 0.5; transform: rotate(90deg)"><div style="position: absolute; left: 0px; top: 0px; width: 20px; height: 20px; background: rgb(0, 0, 0)"></div></div>`,
                "a text": `<div style="position: absolute; left: 20px; top: 20px; width: 60px; height: 20px; background: rgb(255, 255, 255); font-size: 14px; transform: rotate(90deg)">nidium</div>`,
                "out of the panel": `<div style="position: absolute; left: 0px; top: 0px; width: 40px; height: 40px; background: rgb(0, 0, 0); transform: translate(-60px, 60px)"></div>`
            };
            /* The pixels of the window from 0,0 to 400,300 that differ by more than what the edges are smoothed with */
            const differences = (one, other) => {
                let count = 0;

                for (let y = 0; y < 300; y++) {
                    for (let x = 0; x < 400; x++) {
                        const a = pixelOf(one, x, y), b = pixelOf(other, x, y);

                        if (a.some((value, k) => Math.abs(value - b[k]) > 40)) {
                            count++;
                        }
                    }
                }

                return count;
            };
            const pixelOf = (image, x, y) => {
                const k = image.width / window.innerWidth, i = (Math.floor(y * k) * image.width + Math.floor(x * k)) * 4;

                return [image.data[i], image.data[i + 1], image.data[i + 2]];
            };

            for (const [name, html] of Object.entries(inner)) {
                for (const [how, css, change] of [["slides", "", (n) => ({ transform: `translateX(${n * 2}px)` })],
                                                  ["fades", "", (n) => ({ opacity: String(1 - n / 40) })]]) {
                    panel = await show(css, cells + html);
                    before = textures();

                    for (let n = 1; n <= 12; n++) {
                        Object.assign(panel.style, change(n));
                        await frames(1);
                    }

                    /* (with OpenGL, what is read is a frame late) */
                    await frames(2);
                    const moving = document.getScreenData();
                    const drawn = textures() - before;
                    await frames(12);
                    const wrong = differences(moving, document.getScreenData());
                    check(`${name}, in what ${how}`, `${drawn} texture, ${wrong > 12 ? wrong : "no"} other pixels`, "1 texture, no other pixels");
                }
            }

            /* It turns while the panel moves : the panel isn't drawn in a texture at each frame */
            panel = await show("", cells + inner["turned"]);
            before = textures();
            for (let n = 1; n <= 30; n++) {
                panel.style.transform = `translateX(${n}px)`;
                panel.lastChild.style.transform = `rotate(${n * 3}deg)`;
                await frames(1);
            }
            check("no texture when what is in it turns at each frame", textures() - before, 0);

            /* From out of the window, with something turned */
            panel = await show("left: -260px", cells + inner["turned"]);
            before = textures();
            await move(panel, 1, 150, (n) => `translateX(${(n * 12) / 5}px)`);
            check("what comes in with a transform in it was drawn once", textures() - before <= 1, true);
            await frames(2);
            {
                const moving = document.getScreenData();
                await frames(12);
                check("all of it", differences(moving, document.getScreenData()) <= 12, true);
            }

            /* Larger : drawn again, a few times and not at each frame */
            panel = await show("transform-origin: 0 0");
            before = textures();
            await move(panel, 1, 40, (n) => `scale(${1 + n / 40})`);
            check("a scale draws it a few times", textures() - before >= 2 && textures() - before <= 6, true);
            check("scaled", at([120, 120], [160, 120], [200, 120]), [RED, BLUE, RED].join(" "));

            /* Under and over other things */
            panel = await show();
            holder.insertAdjacentHTML("beforeend", `<div style="position: absolute; left: 140px; top: 100px; width: 40px; height: 40px; background: rgb(0, 255, 0)"></div>`);
            await move(panel, 1, 20);
            check("what is over it stays over it", at([130, 110], [150, 110], [190, 110]), [RED, GREEN, BLUE].join(" "));

            /* Translucent things over each other are the same as without it */
            panel = await show("", `${cells}<div style="position: absolute; left: 0px; top: 0px; width: 200px; height: 80px; background: rgb(0, 0, 0); opacity: 0.5"></div>`);
            await move(panel, 1, 20);
            const during = at([130, 110], [150, 110]);
            await frames(12);
            check("the opacities in it", at([130, 110], [150, 110]), during);

            /* {{{ The opacity is the one of all it has, at once */
            const near = (what, points, expected) => {
                const got = at(...points).split(" ");
                const same = got.length === expected.length && got.every((one, i) => one.split(",").every((c, j) => Math.abs(c - expected[i].split(",")[j]) <= 2));

                check(what, same ? "same" : got.join(" "), "same");
            };
            const cell = (css, inner = "") => `<div style="position: absolute; ${css}">${inner}</div>`;
            const blue = "background: rgb(0, 0, 255)", red = "background: rgb(255, 0, 0)";
            const half = "255,127,127", halfBlue = "127,127,255", halfGreen = "127,255,127";
            /* Over the green of the panel : at 110,110 the parent, at 130,110 its child, at 170,110 what is out of it */
            const over = "50% of the parent";
            const G = { parent: "127,127,0", child: "0,127,127" };

            await show("", cell(`left: 0px; top: 0px; width: 100px; height: 40px; opacity: 0.5; ${red}`, cell(`left: 20px; top: 0px; width: 30px; height: 20px; ${blue}`)));
            near(`the parent isn't seen through its child (${over})`, [[110, 110], [130, 110], [230, 110]], [G.parent, G.child, GREEN]);

            await show("", cell(`left: 0px; top: 0px; width: 100px; height: 40px; opacity: 0.5; ${red}`,
                                cell(`left: 20px; top: 0px; width: 60px; height: 20px; opacity: 0.5; ${blue}`, cell(`left: 20px; top: 0px; width: 20px; height: 20px; ${red}`))));
            near("one in another", [[110, 110], [130, 110], [150, 110], [170, 110]], [G.parent, "64,127,64", G.parent, "64,127,64"]);

            await show("background: none; opacity: 0.5", cell(`left: 0px; top: 0px; width: 20px; height: 20px; ${red}`) + cell(`left: 20px; top: 0px; width: 20px; height: 20px; ${blue}`));
            near("next to each other", [[110, 110], [130, 110]], [half, halfBlue]);

            await show("opacity: 0.5; transform: rotate(180deg)", cell(`left: 0px; top: 0px; width: 40px; height: 40px; ${red}`, cell(`left: 20px; top: 0px; width: 20px; height: 40px; ${blue}`)));
            near("in a transform", [[290, 170], [270, 170], [110, 110]], [half, halfBlue, halfGreen]);

            /* It fades */
            panel = await show();
            before = textures();
            for (let i = 1; i <= 20; i++) {
                panel.style.opacity = 1 - i * 0.025;
                panel.style.transform = `translateX(${i}px)`;
                await frames(1);
            }
            check("what fades and moves is drawn once", textures() - before, 1);
            /* (with OpenGL, what is read is a frame late) */
            await frames(2);
            near("with its opacity", [[130, 110], [150, 110]], [half, halfBlue]);
            await frames(12);
            near("the same when it stopped", [[130, 110], [150, 110]], [half, halfBlue]);
            panel.children[0].style.background = "rgb(0, 255, 0)";
            await frames(2);
            near("what changes in it", [[130, 110], [150, 110]], [halfGreen, halfBlue]);
            panel.style.opacity = "";
            await frames(8);
            near("opaque again", [[130, 110], [150, 110]], [GREEN, BLUE]);

            /* One that fades in one that fades */
            panel = await show("background: none", cell(`left: 0px; top: 0px; width: 100px; height: 40px; ${red}`, cell(`left: 20px; top: 0px; width: 30px; height: 20px; ${blue}`)));
            for (let i = 1; i <= 25; i++) {
                panel.style.opacity = 1 - i * 0.02;
                panel.firstChild.style.opacity = 1 - i * 0.02;
                await frames(1);
            }
            /* (with OpenGL, what is read is a frame late) */
            await frames(2);
            near("two that fade, one in the other", [[110, 110], [130, 110]], ["255,191,191", "191,191,255"]);
            await frames(12);
            near("stopped", [[110, 110], [130, 110]], ["255,191,191", "191,191,255"]);

            /* What reads the window follows what fades under it, and has the opacity of what it's in */
            panel = await show("background: none", cell(`left: 0px; top: 0px; width: 200px; height: 80px; ${red}`, cell(`left: 0px; top: 0px; width: 10px; height: 10px; ${blue}`)));
            holder.insertAdjacentHTML("beforeend", cell("left: 150px; top: 110px; width: 60px; height: 50px; opacity: 0.5", cell("left: 0px; top: 0px; width: 60px; height: 50px; backdrop-filter: invert(1)") + cell(`left: 0px; top: 0px; width: 10px; height: 10px; ${blue}`)));
            for (let i = 1; i <= 10; i++) {
                panel.firstChild.style.opacity = 1 - i * 0.05;
                await frames(1);
            }
            await frames(2);
            near("an effect over what fades", [[120, 140], [180, 140]], [half, "128,127,127"]);
            await frames(12);
            near("the same once it stopped", [[120, 140], [180, 140]], [half, "128,127,127"]);

            /* In what clips, out of a transform */
            panel = await show("background: none; overflow: hidden; width: 50px", cell(`left: 0px; top: 0px; width: 100px; height: 40px; ${red}`, cell(`left: 20px; top: 0px; width: 80px; height: 20px; ${blue}`)));
            for (let i = 1; i <= 10; i++) {
                panel.firstChild.style.opacity = 1 - i * 0.05;
                await frames(1);
            }
            /* (with OpenGL, what is read is a frame late) */
            await frames(2);
            near("clipped while it fades", [[110, 110], [130, 110], [160, 110]], [half, halfBlue, WHITE]);
            await frames(12);
            near("clipped once it stopped", [[110, 110], [130, 110], [160, 110]], [half, halfBlue, WHITE]);
            /* }}} */

            holder.remove();
        }
        /* }}} */

        /* {{{ The effects of nidium in backdrop-filter. White on the left of 200, black on its right, the glass from 120 to 240 */
        {
            const holder = document.createElement("div");
            const style = document.createElement("style");

            style.textContent = `.glass { position: absolute; left: 120px; top: 50px; width: 120px; height: 120px; border-radius: 60px }
                                 .bent { backdrop-filter: liquid-glass(depth 96px, shine 0, dispersion 0) }
                                 .slow { transition: backdrop-filter 0.3s linear }`;
            document.head.appendChild(style);
            holder.style.cssText = "position: absolute; left: 0px; top: 0px; width: 400px; height: 300px; background: rgb(255, 255, 255)";
            holder.innerHTML = '<div style="position: absolute; left: 200px; top: 0; width: 200px; height: 300px; background: rgb(0, 0, 0)"></div>'
                             + '<div class="glass bent"></div>';
            document.body.appendChild(holder);

            const glass = holder.lastChild;
            const WHITE = "255,255,255", BLACK = "0,0,0";

            await draw();
            check("the glass, in the middle", `${pixel(175, 110)} ${pixel(206, 110)}`, `${WHITE} ${BLACK}`);
            check("the glass, on its rim", pixel(237, 110), WHITE);
            check("the glass, out of its corners", pixel(236, 54), BLACK);
            check("the glass, computed", getComputedStyle(glass).backdropFilter, "liquid-glass(depth 96px, dispersion 0, shine 0)");
            check("the glass, supported", `${CSS.supports("backdrop-filter", "blur(1px) liquid-glass()")} ${CSS.supports("backdrop-filter", "liquid-glass(1px)")}`, "true false");

            /* A transition of its parameters goes through what is in between, and what is under is only filtered once */
            glass.className = "glass bent slow";
            glass.style.backdropFilter = "blur(2px) liquid-glass(shine 0, dispersion 0)";
            await new Promise((done) => setTimeout(done, 500));
            await frames(3);

            const before = document.getFrameStats().backdrops;

            glass.style.backdropFilter = "blur(2px) liquid-glass(shine 0, dispersion 0, depth 8px)";
            await new Promise((done) => setTimeout(done, 120));

            const depth = parseFloat(/depth ([\d.]+)px/.exec(getComputedStyle(glass).backdropFilter)?.[1]);

            check("the glass, in between", depth > 8 && depth < 48, true);
            await new Promise((done) => setTimeout(done, 400));
            await draw();
            check("the glass, its backdrop is kept", document.getFrameStats().backdrops - before, 0);
            check("the glass, thinner", pixel(228, 110), BLACK);
            holder.remove();
            style.remove();
        }
        /* }}} */

        /* {{{ Text out of its box */
        {
            const holder = document.createElement("div");

            holder.style.cssText = "position: absolute; left: 0px; top: 0px; width: 400px; height: 400px; background: rgb(255, 255, 255); font: 16px sans-serif; color: rgb(0, 0, 0)";
            document.body.appendChild(holder);

            const show = async (css, inner, parent = "") => {
                holder.innerHTML = `<div style="position: absolute; left: 100px; top: 100px; ${parent}"><div style="${css}">${inner}</div></div>`;
                await frames(4);
                screen = document.getScreenData();
                return holder.firstChild.firstChild;
            };
            /* Something is drawn between these places */
            const ink = (left, top, right, bottom) => {
                const ratio = screen.width / innerWidth;

                for (let y = Math.round(top * ratio); y < bottom * ratio; y++) {
                    for (let x = Math.round(left * ratio); x < right * ratio; x++) {
                        if (screen.data[(y * screen.width + x) * 4 + 1] < 200) {
                            return true;
                        }
                    }
                }

                return false;
            };
            /* On the left, over, on the right and under a box of 60 by |height| at 100, 100 */
            const around = (height) => [ink(20, 100, 99, 100 + height), ink(100, 50, 160, 99), ink(161, 100, 300, 100 + height), ink(100, 101 + height, 160, 250)].map(Number).join("");
            const WORD = "internationalization";
            let box = await show("width: 60px", `an ${WORD} is`);
            const line = box.offsetHeight / 3;

            check("a long word goes out of its box", around(box.offsetHeight), "0010");
            check("on a line of its own", texts(box)[0].lineCount, 3);
            check("which there is to scroll", box.scrollWidth > 100, true);
            box = await show("width: 60px; direction: rtl", WORD);
            check("on the left of a text from right to left", around(box.offsetHeight), "1000");
            box = await show("width: 60px; overflow: hidden", WORD);
            check("unless the box hides it", `${around(box.offsetHeight)} ${box.scrollWidth > 100}`, "0000 true");
            box = await show("width: 60px; overflow-wrap: anywhere", WORD);
            check("overflow-wrap: anywhere", `${around(box.offsetHeight)} ${box.offsetHeight > line * 1.5}`, "0000 true");
            box = await show("width: 60px; overflow-wrap: break-word", `an ${WORD}`);
            check("overflow-wrap: break-word, from the next line", `${around(box.offsetHeight)} ${texts(box)[0].lineCount > 3}`, "0000 true");
            box = await show("width: 60px; font-size: 14px; word-break: break-all", "an international");
            check("word-break: break-all, from the same line", `${around(box.offsetHeight)} ${texts(box)[0].lineCount}`, "0000 2");
            box = await show("width: 60px; white-space: nowrap", "a text on one line");
            check("a line that isn't broken goes out too", `${around(box.offsetHeight)} ${texts(box)[0].lineCount}`, "0010 1");
            box = await show("width: 60px; font-size: 40px; line-height: 20px", "Åg");
            check("letters higher than their line", `${box.offsetHeight} ${around(20)}`, "20 0101");
            box = await show("width: 60px; font-size: 40px; line-height: 20px; overflow: hidden", "Åg");
            check("which a box can hide", around(20), "0000");

            /* What Skia rounds of a line is less than a point : the rows of pixels that have ink, with and without padding */
            const rows = async (css) => {
                await show(css, "gypqj,\u00c5");
                const ratio = screen.width / innerWidth;
                const found = [];

                for (let y = Math.round(80 * ratio); y < 160 * ratio; y++) {
                    for (let x = 90 * ratio; x < 300 * ratio; x++) {
                        if (screen.data[(y * screen.width + x) * 4 + 1] < 200) {
                            found.push(y);
                            break;
                        }
                    }
                }

                return `${found.length} ${found[0] / ratio}`;
            };

            /* The ones of Chrome, with the font of macOS */
            if (navigator.platform === "MacIntel") {
                const heights = [];

                for (const size of [12, 13, 14, 16, 17, 20]) {
                    heights.push((await show(`font: ${size}px system-ui`, "gypq")).offsetHeight);
                }

                check("the height of a line, as in a browser", heights.join(" "), "15 16 17 18 20 23");
                box = await show("font: 14px system-ui; overflow: hidden", "gypq");
                check("which has room for its letters", ink(100, 116, 160, 117), true);
            }

            for (const size of [12, 13, 14, 16, 17]) {
                const font = `font: ${size}px system-ui; white-space: nowrap`;

                check(`no row of the letters is cut at ${size}px`, await rows(font), await rows(`${font}; padding: 20px 0; margin-top: -20px`));
            }

            box = await show("width: 60px; text-shadow: 0px 30px 0px rgb(255, 0, 0)", "abc");
            check("the shadow of a text", around(Math.max(box.offsetHeight, 25)), "0001");

            /* What changes once it's displayed */
            box = await show("width: 60px", "abc");
            box.textContent = WORD;
            await frames(4);
            screen = document.getScreenData();
            check("a text that gets longer", around(box.offsetHeight), "0010");
            box.textContent = "abc";
            await frames(4);
            screen = document.getScreenData();
            check("and shorter", around(box.offsetHeight), "0000");

            /* In a row, a text isn't narrower than its longest word */
            box = await show("display: flex; width: 60px", `<div>${WORD}</div><div>${WORD} of</div>`);
            const [first, second] = box.children;
            check("two long words in a row", second.getBoundingClientRect().left >= first.getBoundingClientRect().right
                                                && first.offsetWidth > 60 && Math.abs(first.offsetWidth - second.offsetWidth) <= 1, true);
            first.style.minWidth = "0";
            await frames(4);
            check("min-width: 0", first.offsetWidth < 5, true);
            first.style.minWidth = "";
            first.style.overflow = "hidden";
            await frames(4);
            check("a hidden overflow", first.offsetWidth < 5, true);
            box = await show("display: flex; width: 300px", `<div style="flex: 1">home</div><div style="flex: 1">notifications</div><div style="flex: 1">me</div>`);
            check("words that fit don't change flex: 1", [...box.children].map((item) => item.offsetWidth).join(), "100,100,100");

            /* The automatic minimum sizes of CSS : an item is as small as what it has, not smaller */
            const sizes = (list) => [...list].map((item) => `${item.offsetWidth}x${item.offsetHeight}`).join(" ");
            const brick = (width, height) => `<div style="width: ${width}px; height: ${height}px; flex-shrink: 0"></div>`;
            box = await show("display: flex; width: 100px", `<div>${brick(80, 10)}</div><div style="width: 90px">${brick(40, 10)}</div>`);
            check("boxes in a row that is too narrow", sizes(box.children), "80x10 40x10");
            box = await show("display: flex; flex-direction: column; width: 50px; height: 60px",
                             `<div>${brick(10, 50)}</div><div style="overflow: hidden">${brick(10, 50)}</div><div style="min-height: 0">${brick(10, 50)}</div>`);
            check("and in a column that is too low : what it hides, and min-height: 0, can be", sizes(box.children), "50x50 50x5 50x5");
            box = await show("display: flex; width: 300px", `<div style="flex: 0 1 40px">${brick(70, 10)}</div><div style="flex: 1">${brick(10, 10)}</div>`);
            check("a basis smaller than what the item has", sizes(box.children), "70x10 230x10");
            box = await show("display: flex; flex-direction: column; width: 50px", `<div style="flex: 0 1 40px">${brick(10, 10)}</div><div style="flex: 1 1 0">${brick(10, 20)}</div>`);
            check("a basis in a column as high as what it has", sizes([box, ...box.children]), "50x60 50x40 50x20");
            box = await show("display: flex; width: 50px", `<canvas width="80" height="20"></canvas><canvas width="80" height="20" style="min-width: 0"></canvas>`);
            check("a canvas isn't narrower than its bitmap", [...box.children].map((item) => item.offsetWidth).join(), "80,0");

            /* {{{ order : where the items are, what is over the others and what the mouse finds */
            {
                const item = (color, css) => `<div style="width: 20px; height: 20px; flex-shrink: 0; background: ${color}; ${css}"></div>`;
                const RED = "255,0,0", BLUE = "0,0,255", LIME = "0,255,0";
                const row = (...at) => at.map((x) => pixel(100 + x, 110)).join(" ");
                const lefts = () => [...box.children].map((one) => one.getBoundingClientRect().left - 100).join();

                box = await show("display: flex; width: 100px", item("red", "order: 2") + item("blue", "") + item("lime", "order: -1"));
                check("order", `${row(10, 30, 50)} ${lefts()}`, `${LIME} ${BLUE} ${RED} 40,20,0`);
                box.children[0].style.order = "-2";
                await frames(4);
                await draw();
                check("another order", `${row(10, 30, 50)} ${lefts()}`, `${RED} ${LIME} ${BLUE} 0,40,20`);
                box.children[0].style.order = box.children[2].style.order = "";
                await frames(4);
                await draw();
                check("none : the order of the document", `${row(10, 30, 50)} ${lefts()}`, `${RED} ${BLUE} ${LIME} 0,20,40`);
                box.children[0].style.order = "1";
                box.insertAdjacentHTML("beforeend", item("blue", "order: 1"));
                await frames(4);
                check("an item that is added, the same order as another", lefts(), "40,0,20,60");
                box.style.display = "block";
                await frames(4);
                check("not in a block", [...box.children].map((one) => one.getBoundingClientRect().top - 100).join(), "0,20,40,60");
                box = await show("display: flex; width: 100px", item("red", "order: 1; margin-left: -10px") + item("blue", ""));
                check("the last one is over the others", row(5, 15, 25), `${BLUE} ${RED} ${RED}`);
                let pressed = null;
                box.addEventListener("mousedown", (ev) => { pressed = ev.target; });
                mouse("mousemove", box, 115, 110);
                mouse("mousedown", box, 115, 110);
                mouse("mouseup", box, 115, 110);
                check("for the mouse too", pressed === box.children[0], true);
                box = await show("display: flex; width: 100px", `text${item("red", "order: -1")}`);
                check("before a text", `${row(10)} ${lefts()}`, `${RED} 0`);
                box = await show("display: flex; flex-direction: column", item("red", "order: 1") + item("blue", ""));
                check("in a column", [...box.children].map((one) => one.getBoundingClientRect().top - 100).join(), "20,0");
            }
            /* }}} */

            /* {{{ Gradients that repeat */
            {
                const RED = "255,0,0", BLUE = "0,0,255";
                const along = async (image, ...at) => {
                    await show(`width: 100px; height: 100px; background: ${image}`, "");
                    return at.map((x) => pixel(100 + x, 150)).join(" ");
                };

                check("a gradient that repeats", await along("repeating-linear-gradient(90deg, red 0 10px, blue 10px 20px)", 5, 15, 25, 35, 85, 95),
                      [RED, BLUE, RED, BLUE, RED, BLUE].join(" "));
                check("before its first color too", await along("repeating-linear-gradient(90deg, red 30px 40px, blue 40px 50px)", 5, 15, 25, 35, 45, 55),
                      [BLUE, RED, BLUE, RED, BLUE, RED].join(" "));
                check("from a place out of the box", await along("repeating-linear-gradient(90deg, red -10px 0, blue 0 10px)", 5, 15, 25, 95),
                      [BLUE, RED, BLUE, RED].join(" "));
                check("without places, it's the whole line", await along("repeating-linear-gradient(90deg, red, blue)", 25, 75),
                      await along("linear-gradient(90deg, red, blue)", 25, 75));
                check("without a length, it's its last color", await along("repeating-linear-gradient(90deg, red 20px, blue 20px)", 5, 50), `${BLUE} ${BLUE}`);
                /* From the center, at 50 */
                check("circles that repeat", await along("repeating-radial-gradient(circle, red 0 10px, blue 10px 20px)", 55, 65, 75, 85, 95, 35, 25),
                      [RED, BLUE, RED, BLUE, RED, BLUE, RED].join(" "));
                check("inside the first one too", await along("repeating-radial-gradient(circle, red 25px 35px, blue 35px 45px)", 52, 60, 80, 90, 98),
                      [BLUE, RED, RED, BLUE, RED].join(" "));
                check("from under the center", await along("repeating-radial-gradient(circle, red -10px 0, blue 0 10px)", 55, 65, 75), [BLUE, RED, BLUE].join(" "));
                check("ellipses that repeat", await along("repeating-radial-gradient(20px 40px, red 0 50%, blue 50% 100%)", 55, 65, 75, 85),
                      [RED, BLUE, RED, BLUE].join(" "));

                /* Around the center, at 50,50 */
                const around = async (image, ...at) => {
                    await show(`width: 100px; height: 100px; background: ${image}`, "");
                    return at.map(([x, y]) => pixel(100 + x, 100 + y)).join(" ");
                };

                check("a conic gradient", await around("conic-gradient(red 90deg, blue 0 180deg, lime 0.5turn 75%, black 0)", [75, 25], [75, 75], [25, 75], [25, 25]),
                      [RED, BLUE, "0,255,0", "0,0,0"].join(" "));
                check("from an angle, at a place", await around("conic-gradient(from -90deg at 20px 80%, red 25%, blue 0)", [10, 70], [30, 70], [10, 90]),
                      [RED, BLUE, BLUE].join(" "));
                check("one that repeats", await around("repeating-conic-gradient(red 0 45deg, blue 0 90deg)", [60, 20], [80, 40], [80, 60], [60, 80], [20, 60]),
                      [RED, BLUE, RED, BLUE, BLUE].join(" "));

                /* Colors out of the line : it's the same gradient, seen in part */
                check("colors before and after the line", await along("linear-gradient(90deg, rgb(200, 0, 0) -50%, rgb(0, 0, 200) 150%)", 50)
                      .then((color) => color.split(",").map((one) => Math.round(one / 10) * 10).join()), "100,0,100");
                check("the same as on a longer one", await along("linear-gradient(90deg, red -50px, lime -20px, blue 180px)", 10, 90),
                      await along("linear-gradient(90deg, red, lime 30px, blue 230px) -50px 0 / 230px 100%", 10, 90));
                check("all before", await along("linear-gradient(90deg, red -50%, blue -10%)", 5, 95), `${BLUE} ${BLUE}`);
                check("all after", await along("linear-gradient(90deg, red 120%, blue 150%)", 5, 95), `${RED} ${RED}`);
                check("circles too", await along("radial-gradient(circle closest-side, red -100%, blue 300%)", 50, 99),
                      await along("radial-gradient(circle 200px, red -50px, blue 150px)", 50, 99));
            }
            /* }}} */

            /* A part of a text is where it is in its box, whatever Yoga measured it for */
            box = await show("display: flex; width: 300px", `<p style="flex-shrink: 0; width: 100px; height: 110px; margin: 0">some words, then <b>${WORD}</b> and others that follow</p>`);
            box.querySelector("b").textContent += "s"; // read before it's drawn again
            const inner = box.querySelector("b").getBoundingClientRect(), outer = box.querySelector("p").getBoundingClientRect();
            check("a part of a text in its column", inner.left - outer.left < 100 && inner.top > outer.top, true);

            /* Symbols among the emoji that aren't some, compared with a character no font has */
            const glyph = async (text) => {
                await show("width: 60px; height: 30px", text);
                const ratio = screen.width / innerWidth, out = [];
                for (let y = 100 * ratio; y < 130 * ratio; y++) {
                    out.push(screen.data.slice((y * screen.width + 100 * ratio) * 4, (y * screen.width + 130 * ratio) * 4).join());
                }
                return out.join();
            };
            const none = await glyph("\u0378"), shown = [];
            for (const symbol of ["\u2605", "\u2606", "\u2713"]) shown.push(await glyph(symbol) !== none);
            check("symbols have a glyph", shown.join(), "true,true,true");

            holder.remove();
        }
        /* }}} */

        /*
            {{{ @font-face. The fonts of fonts/ are boxes (make.py) : the ones of "weights" are 0.2em wide at the weight 100
            and 1em at 900, the ones of "half" 0.5em at any
        */
        {
            /* Two runs at the same time each have their own */
            const PORT = 20000 + Math.floor(Math.random() * 20000);
            const holder = document.createElement("div"), sheet = document.createElement("style");
            const asked = [];
            const waiting = [];
            const server = new HTTPServer("127.0.0.1", PORT);

            /* Answers when it's told to */
            server.onrequest = (request, response) => {
                asked.push(request.url);
                waiting.push(() => {
                    if (request.url === "/missing.ttf") {
                        response.writeHead(404);
                        response.end("no");
                    } else {
                        response.end(File.readSync(`fonts${request.url}`));
                    }
                });
            };

            const until = async (condition) => {
                for (let i = 0; i < 200 && !condition(); i++) {
                    await new Promise((done) => setTimeout(done, 10));
                }

                await frames(3);
            };
            const show = async (style, text, count = 3) => {
                const span = document.createElement("span");

                span.style.cssText = `display: inline-block; white-space: nowrap; font-size: 20px; ${style}`;
                span.textContent = text;
                holder.appendChild(span);
                await frames(count);

                return span;
            };
            const width = async (style, text) => (await show(style, text)).offsetWidth;

            sheet.textContent = `
                @font-face { font-family: "Box Weights"; font-weight: 100 900; src: url(fonts/nothing.svg) format("svg"), url(fonts/weights.ttf); }
                @font-face { font-family: Packed; font-weight: 100 900; src: url(fonts/weights.woff2) format("woff2-variations"); }
                @font-face { font-family: Limited; font-weight: 300 500; src: url(fonts/weights.ttf); }
                @font-face { font-family: Styles; font-weight: 300; src: url(fonts/weights.ttf); }
                @font-face { font-family: Styles; font-weight: 600; src: url(fonts/weights.ttf); }
                @font-face { font-family: Styles; font-weight: 300; font-style: italic; src: url(fonts/half.ttf); }
                @font-face { font-family: Parts; font-weight: 100 900; src: url(fonts/weights.ttf); unicode-range: U+0-60; }
                @font-face { font-family: Parts; font-weight: 100 900; src: url(fonts/half.ttf); unicode-range: U+61-63; }
                @font-face { font-family: Net; font-weight: 900; src: url(http://127.0.0.1:${PORT}/weights.ttf); }
                @font-face { font-family: Net; font-weight: 900; src: url(http://127.0.0.1:${PORT}/half.ttf); unicode-range: U+430-44F; }
                @font-face { font-family: Moved; src: url(http://127.0.0.1:${PORT}/missing.ttf), url(fonts/half.ttf); }`;
            document.head.appendChild(sheet);
            /* In the window : a field is only drawn when it shows */
            holder.style.cssText = "position: absolute; left: 0; top: 0; width: 400px; background: white";
            document.body.appendChild(holder);

            check("@font-face: its file is there for the first frame", (await show("font-family: 'box weights'", "AAAA", 1)).offsetWidth, 40);

            const weights = [];

            for (const weight of [100, 350, 400, 450, 700, 900]) {
                weights.push(await width(`font-family: Box Weights; font-weight: ${weight}`, "AAAAA"));
            }

            check("a variable font has every weight", weights.join(), "20,45,50,55,80,100");
            check("the ones its rule gives", [await width("font-family: Limited; font-weight: 100", "AAAAA"),
                                              await width("font-family: Limited; font-weight: 450", "AAAAA"),
                                              await width("font-family: Limited; font-weight: 900", "AAAAA")].join(), "40,55,60");
            check("the closest face", [await width("font-family: Styles", "AAAAA"), await width("font-family: Styles; font-weight: 500", "AAAAA"),
                                       await width("font-family: Styles; font-weight: 700", "AAAAA")].join(), "40,40,70");
            check("and the one of its style", await width("font-family: Styles; font-style: italic; font-size: 40px", "AAAAA"), 100);

            if (!navigator.platform.startsWith("Win")) {
                check("a WOFF2 file", await width("font-family: Packed; font-weight: 900", "AAAAA"), 100);
            }

            check("unicode-range: each face has its characters", [await width("font-family: Parts; font-weight: 900", "AAAA"),
                                                                 await width("font-family: Parts; font-weight: 900", "aaaa"),
                                                                 await width("font-family: Parts; font-weight: 900", "AabA")].join(), "80,40,60");
            check("and not the others, even when its file does", await width("font-family: Parts, Box Weights; font-weight: 900", "dddd"), 80);
            check("a font that has no face for a character", await width("font-family: Parts", "dddd"), await width("font-family: sans-serif", "dddd"));

            /* From a server */
            const plain = await width("font-family: sans-serif", "Aii");
            const text = await show("font-family: Net", "Aii"), after = await show("", "x");
            const field = document.createElement("input");

            field.style.cssText = "font: 20px Net; width: 200px; padding: 0; border: 0";
            field.value = "iiii";
            holder.appendChild(field);
            await until(() => waiting.length > 0);
            check("a font that isn't there yet: the text is shown with another", text.offsetWidth, plain);
            check("only what the texts need is downloaded, once", asked.join(), "/weights.ttf");

            const from = after.getBoundingClientRect().left;

            waiting.pop()();
            await until(() => text.offsetWidth !== plain);
            check("then with it", `${text.offsetWidth} ${Math.round(after.getBoundingClientRect().left - from)}`, `60 ${60 - plain}`);
            check("a field too", boxOf(field).field.paragraph.maxWidth.toFixed(1), "80.0");

            text.textContent = "Aж";
            await until(() => waiting.length > 0);
            check("the next characters ask for their part", asked.join(), "/weights.ttf,/half.ttf");
            waiting.pop()();
            await until(() => text.offsetWidth === 30);
            check("which draws them", text.offsetWidth, 30);

            const moved = await show("font-family: Moved", "ii");

            await until(() => waiting.length > 0);
            waiting.pop()();
            await until(() => moved.offsetWidth === 20);
            check("a file that isn't there: the next source", moved.offsetWidth, 20);

            /* A rule that goes */
            const kept = await show("font-family: Box Weights", "iiii");

            sheet.remove();
            await frames(3);
            check("a sheet that goes takes its fonts", kept.offsetWidth, await width("font-family: sans-serif", "iiii"));

            server.stop();
            holder.remove();
        }
        /* }}} */

        /* {{{ What a review of the code found (2026-12-26) */
        {
            const host = document.createElement("div"), style = document.createElement("style");
            const native = (row) => nodeOf(row.firstChild).hasCanvas;
            const count = (list) => [...list].filter(native).length;
            const list = Array.from({ length: 300 }, (_, i) => `<div class="far"><div>${i}</div></div>`).join("");

            style.textContent = `#far { height: 100px; width: 200px; overflow-y: auto } .far { padding: 5px } .far div { height: 20px }
                .tagged { display: inline-block; width: 20px } .tagged.wide { width: 90px; color: rgb(200, 0, 0) }`;
            document.head.appendChild(style);
            document.body.insertBefore(host, document.body.firstChild);
            await frames(3);

            check("inline scripts : escaped, and in several CDATA sections", (globalThis.inlineScripts ?? []).join(" "), "< true ]]>");

            /* The host is displayed, and empty : where an application is mounted */
            host.innerHTML = `<div id="far">${list}</div>`;
            await frames(4);

            let rows = [...host.firstChild.children];

            check("a long list put in an empty element : its far rows wait", count(rows) < 30, true);

            const other = document.createElement("div");

            document.body.appendChild(other);
            other.appendChild(rows[250]);
            await frames(4);
            check("a far row that goes out of its list is made", native(rows[250]), true);
            other.appendChild(host.firstChild);
            await frames(4);
            other.firstChild.nextSibling.scrollTop = 1e6;
            await frames(6);
            check("a long list that moved makes its rows", native(rows[299]), true);

            for (const [what, then] of [["toImage()", (list) => list.toImage()],
                                        ["shown with a transform", (list, row) => { row.style.cssText = "transform: translateY(8px)"; }],
                                        ["its rows are read", (list) => { [...list.children].slice(100, 290).forEach((row) => row.firstChild.getBoundingClientRect()); }]]) {
                host.innerHTML = `<div id="far">${list}</div>`;
                await frames(4);
                rows = [...host.firstChild.children];
                rows[200].style.display = "none";
                await frames(3);
                await then(host.firstChild, rows[200]);
                await frames(3);
                check(`a far row that was hidden, then ${what}`, rows[200].isConnected, true);
            }

            other.remove();

            /* What is in a text keeps its place in it */
            host.innerHTML = `<p style="margin: 0">text <a class="tagged">x</a><b> text</b></p>`;
            await frames(3);

            const tag = host.querySelector("a"), after = host.querySelector("b"), gaps = [];

            for (let i = 0; i < 4; i++) {
                tag.classList.toggle("wide");
                await frames(3);
                gaps.push(Math.round(after.getBoundingClientRect().left - tag.getBoundingClientRect().right));
            }
            check("an inline-block whose size and text change : what follows it", gaps.join(), "0,0,0,0");

            /* Sizes that a script reads with the style it just wrote */
            host.innerHTML = `<div style="width: 100px; height: 50px; overflow: auto"><p style="margin: 0; height: 10px"></p></div>`;
            await frames(3);

            const pane = host.firstChild;

            pane.firstChild.style.height = "300px";
            check("scrollHeight, once the style of what it has changed", pane.scrollHeight, 300);
            pane.style.display = "none";
            await frames(2);
            pane.style.display = "";
            pane.scrollTop = 40;
            check("of a box that is displayed again, and its scroll", `${pane.scrollHeight} ${pane.scrollTop}`, "300 40");

            /* Backgrounds of many tiles, above everything else */
            document.body.appendChild(host);
            host.innerHTML = `<div style="position: fixed; left: 0; top: 0; width: 400px; height: 400px;
                background: linear-gradient(to right, rgb(255, 0, 0) 50%, rgb(0, 0, 255) 50%) 0 0 / 4px 2px"></div>`;
            await draw();
            check("a background of 20,000 tiles", [[1, 1], [3, 1], [201, 201], [203, 201], [397, 399]].map(([x, y]) => pixel(x, y)).join(" "),
                  "255,0,0 0,0,255 255,0,0 0,0,255 255,0,0");
            host.firstChild.style.background = "url(pixels.png) 0 0 / 8px 4px";
            await frames(4);
            await draw();
            check("of a picture", [[1, 1], [5, 1], [201, 1], [205, 201]].map(([x, y]) => pixel(x, y)).join(" "),
                  [[1, 1], [5, 1], [1, 1], [5, 1]].map(([x, y]) => pixel(x, y)).join(" "));
            check("which isn't one color", pixel(1, 1) !== pixel(5, 1), true);
            host.firstChild.style.background = "linear-gradient(rgb(0, 128, 0), rgb(0, 128, 0)) 10px 5px / 4px 4px repeat-x, rgb(255, 255, 255)";
            await draw();
            check("repeated in a line", [[12, 7], [390, 7], [12, 4], [12, 10]].map(([x, y]) => pixel(x, y)).join(" "),
                  "0,128,0 0,128,0 255,255,255 255,255,255");

            /* The style attribute : what is set last wins, whatever the shorthands around */
            const order = (...sets) => {
                const element = document.createElement("div");

                sets.forEach(([name, value]) => { element.style[name] = value; });

                return element.style.cssText;
            };

            check("a longhand set again after a shorthand that has it", order(["alignItems", "center"], ["placeItems", "start"], ["alignItems", "end"]),
                  "place-items: start; align-items: end;");
            check("two shorthands that have one in common", order(["borderTop", "1px solid red"], ["borderColor", "blue"], ["borderTop", "2px solid lime"]),
                  "border-color: blue; border-top: 2px solid lime;");
            check("a shorthand goes with what was set apart", order(["border", "1px solid"], ["borderTopColor", "red"], ["border", ""]), "");

            host.innerHTML = "<template><p>a</p></template>";
            check("innerHTML : what is in a <template>", host.firstChild.content.firstChild.localName, "p");
            host.remove();
            style.remove();
        }
        /* }}} */

        /* {{{ calc() with pixels and a percentage, in the layout */
        {
            const host = document.createElement("div");
            const sizes = async (outer, inner, inside = "") => {
                host.style.cssText = `position: absolute; left: 0; top: 0; width: 300px; height: 200px; ${outer}`;
                host.innerHTML = `<div style="${inner}">${inside}</div><div style="height: 10px; width: 10px"></div>`;
                await frames(2);

                const rect = host.firstChild.getBoundingClientRect(), next = host.lastChild.getBoundingClientRect();

                return `${rect.left},${rect.top} ${rect.width}x${rect.height} ${next.left},${next.top}`;
            };

            document.body.append(host);

            for (const [name, outer, inner, expected] of [
                ["width, height", "", "width: calc(100% - 20px); height: calc(50% + 5px)", "0,0 280x105 0,105"],
                ["less than nothing", "", "width: calc(10% - 50px); height: 10px", "0,0 0x10 0,10"],
                ["nested, with factors", "", "width: calc((100% - 60px) / 3); height: calc(2 * (10% + 1px))", "0,0 80x42 0,42"],
                ["min-width, max-height", "", "width: 10px; min-width: calc(50% - 10px); height: 100px; max-height: calc(25% + 1px)", "0,0 140x51 0,51"],
                ["margin, padding", "", "height: 10px; margin: calc(10% - 10px) 0 0 calc(10% + 3px); padding-left: calc(20% + 1px); width: 5px; box-sizing: content-box", "33,20 66x10 0,30"],
                ["left, bottom", "", "position: absolute; left: calc(50% - 10px); bottom: calc(10% + 2px); width: 20px; height: 20px", "140,158 20x20 0,0"],
                ["gap, flex-basis", "display: flex; gap: calc(10% + 5px)", "flex: 0 0 calc(50% - 30px); height: 10px", "0,0 120x10 155,0"],
                ["a variable", "--side: 60px", "width: calc(100% - var(--side)); height: 10px", "0,0 240x10 0,10"],
                ["min()", "", "width: min(100%, 120px); height: min(10%, 50px)", "0,0 120x20 0,20"],
                ["max()", "", "width: max(20%, 50px); height: max(10%, 50px)", "0,0 60x50 0,50"],
                ["clamp()", "", "width: clamp(50px, 50%, 100px); height: clamp(none, 50%, 30px)", "0,0 100x30 0,30"],
                ["one in the other", "", "width: calc(100% - max(20%, 70px) - 2 * min(5%, 10px)); height: min(50%, max(20px, 10% + 5px))", "0,0 210x25 0,25"],
                ["min-width, max-height, with max()", "", "width: 10px; min-width: max(10%, 40px); height: 100px; max-height: min(10%, 30px)", "0,0 40x20 0,20"],
                ["margin, padding, with min()", "", "height: 10px; margin: min(5%, 8px) 0 0 max(5%, 20px); padding-left: clamp(4px, 5%, 10px); width: 5px; box-sizing: content-box", "20,8 15x10 0,18"],
                ["gap, flex-basis, with min()", "display: flex; gap: max(2%, 12px)", "flex: 0 0 min(60%, 90px); height: 10px", "0,0 90x10 102,0"],
                ["left, right, with min()", "", "position: absolute; left: min(50%, 60px); right: clamp(5px, 10%, 90px); top: 0; height: 20px", "60,0 210x20 0,0"]
            ]) {
                check(`calc() : ${name}`, await sizes(outer, inner), expected);
            }

            /* An image follows the side it's given, a transition goes from one unit to the other */
            await sizes("", "height: 10px; width: 50px; transition: width 100ms linear");
            host.firstChild.style.width = "100%";
            await new Promise((done) => setTimeout(done, 50));

            const middle = host.firstChild.getBoundingClientRect().width;

            await new Promise((done) => setTimeout(done, 200));
            check("calc() : a transition from pixels to a percentage", `${middle > 60 && middle < 295} ${host.firstChild.getBoundingClientRect().width}`, "true 300");

            /* It follows what it's in */
            await sizes("", "width: calc(100% - 20px); height: 10px");
            host.style.width = "200px";
            await frames(2);
            check("calc() : what it's in changes", host.firstChild.getBoundingClientRect().width, 180);
            host.remove();
        }
        /* }}} */

        /* {{{ The pixels of a box and of what is in it : the edges that touch do, wherever they are */
        {
            const host = document.createElement("div");
            let apart = 0;

            host.style.cssText = "position: absolute; left: 0; top: 0; width: 300px; height: 300px";
            host.innerHTML = '<div style="position: absolute"><div style="position: absolute; right: 0; bottom: 0; width: 10.3px; height: 7.7px"></div></div>';
            document.body.append(host);

            const box = host.firstChild;

            for (let i = 0; i < 20; i++) {
                box.style.left = `${3 + i * 0.13}px`;
                box.style.top = `${5 + i * 0.17}px`;
                box.style.width = `${50 + i * 0.29}px`;
                box.style.height = `${40 + i * 0.37}px`;
                await frames(2);

                const a = box.getBoundingClientRect(), b = box.firstChild.getBoundingClientRect();

                apart += Math.abs(a.right - b.right) > 0.001 || Math.abs(a.bottom - b.bottom) > 0.001;
            }

            check("layout : what is at the end of a box, at fractions of a pixel", apart, 0);

            /* Half a point is a pixel, with two of them in a point */
            if (window.devicePixelRatio === 2) {
                host.style.background = "rgb(255, 255, 255)";
                box.style.cssText = "position: absolute; left: 10.5px; top: 20.5px; width: 10.5px; height: 10px; background: rgb(255, 0, 0)";
                box.innerHTML = "";
                await draw();
                check("layout : a box at half a point", [[10, 25], [10.5, 25], [20.5, 25], [21, 25], [15, 20], [15, 20.5], [15, 30], [15, 30.5]].map(([x, y]) => pixel(x, y) === "255,0,0" ? 1 : 0).join(""), "01100110");
            }

            host.remove();
        }
        /* }}} */

        /* {{{ What keeps its proportions, in each kind of box (the sizes of Chrome) */
        {
            const host = document.createElement("div"), image = (css, more = "") => `<img src="pixels.png" ${more} style="${css}"/>`;
            const row = "display: flex", column = "display: flex; flex-direction: column", tall = '<i style="width: 20px; height: 90px"></i>';

            host.style.cssText = "position: absolute; left: 0; top: 0";
            document.body.append(host);

            /* (4x2) */
            for (const [name, outer, inner, expected] of [
                ["a block", "", image("display: block; width: 50px"), "50x25"],
                ["a limit", "", image("display: block; min-width: 130px"), "130x65"],
                ["a limit in percents", "", image("display: block; min-width: 50%"), "100x50"],
                ["two limits", "", image("display: block; min-width: 130px; max-height: 20px"), "130x20"],
                ["a limit, in a text", "", image("min-height: 20px"), "40x20"],
                ["a limit, out of the flow", "position: relative", image("position: absolute; left: 0; right: 0; min-width: 40px"), "40x20"],
                ["a row", row, image(""), "4x2"],
                ["a row that has a height", `${row}; height: 20px`, image(""), "40x20"],
                ["a row another item makes higher", row, image("") + tall, "4x90"],
                ["a row, a width", `${row}; height: 100px`, image("width: 50px"), "50x100"],
                ["a row, not stretched", `${row}; height: 100px; align-items: center`, image("width: 50px"), "50x25"],
                ["a row, auto margins", `${row}; height: 100px`, image("margin: auto 0"), "4x2"],
                ["a row that wraps", `${row}; height: 100px; flex-wrap: wrap`, image("") + tall, "4x100"],
                ["a row that is narrower", `${row}; height: 100px; width: 60px`, image(""), "200x100"],
                ["and may shrink it", `${row}; height: 100px; width: 60px`, image("min-width: 0"), "60x100"],
                ["a column", column, image(""), "200x100"],
                ["a column that is lower", `${column}; height: 60px`, image(""), "200x100"],
                ["a column, a limit", column, image("max-width: 50px"), "50x25"],
                ["a column, not stretched", `${column}; align-items: flex-start`, image("min-width: 30px"), "30x15"],
                ["aspect-ratio", `${row}; height: 100px`, image("aspect-ratio: 1"), "100x100"],
                ["its attributes are its size", `${row}; height: 100px`, image("", 'width="40" height="30"'), "40x30"],
                ["that a rule wins over", "", image("display: block; height: auto", 'width="40" height="30"'), "40x20"],
                ["one attribute", "", image("display: block", 'width="40"'), "40x20"],
                ["an <svg>", `${row}; height: 100px; font-size: 10px`, '<svg viewBox="0 0 40 20" width="2em" height="1em"></svg>', "20x10"],
                ["an <svg> without a size", `${row}; height: 100px`, '<svg viewBox="0 0 40 20"></svg>', "200x100"],
                ["a <canvas>", `${row}; height: 100px`, '<canvas width="20" height="10"></canvas>', "200x100"],
                ["a <canvas>, a limit", "", '<canvas width="20" height="10" style="display: block; max-width: 10px"></canvas>', "10x5"]
            ]) {
                host.innerHTML = `<div style="width: 200px; ${outer}">${inner}</div>`;

                const shown = host.firstChild.firstChild;

                if (shown.decode) {
                    await shown.decode();
                }

                /* The bitmap of a <canvas> is a canvas in its box */
                if (shown.getContext) {
                    shown.getContext("2d").fillRect(0, 0, 20, 10);
                }

                await frames(2);

                const rect = shown.getBoundingClientRect();

                check(`proportions : ${name}`, `${rect.width}x${rect.height}`, expected);
            }

            /* The bitmap follows, and a limit in percents follows what it's in */
            host.innerHTML = '<div style="width: 100px"><canvas width="200" height="100" style="display: block; max-width: 50%"></canvas></div>';

            const canvas = host.querySelector("canvas"), context = canvas.getContext("2d");

            context.fillStyle = "rgb(0, 0, 255)";
            context.fillRect(0, 0, 200, 100);
            await draw();
            check("proportions : the bitmap of a <canvas>", `${pixel(47, 22)} ${pixel(47, 27) === "0,0,255"}`, "0,0,255 false");
            host.firstChild.style.width = "200px";
            await draw();
            check("proportions : in something larger", `${canvas.offsetWidth}x${canvas.offsetHeight} ${pixel(97, 47)}`, "100x50 0,0,255");
            host.remove();
        }
        /* }}} */

        /* {{{ A radius per corner, lines that are dashed or dotted */
        {
            const host = document.createElement("div");

            host.style.cssText = "position: absolute; left: 0; top: 0; width: 200px; height: 200px; background: rgb(255, 255, 255)";
            document.body.append(host);

            const show = async (css, inside = "") => {
                host.innerHTML = `<div style="position: absolute; left: 20px; top: 20px; width: 80px; height: 40px; box-sizing: border-box; ${css}">${inside}</div>`;
                await draw();
            };
            /* Which corners of the box are there : top left, top right, bottom right, bottom left */
            const corners = (inset = 2) => [[inset, inset], [80 - inset, inset], [80 - inset, 40 - inset], [inset, 40 - inset]]
                .map(([x, y]) => pixel(20 + x, 20 + y) === "255,255,255" ? "-" : "x").join("");
            /* How many times a line goes from nothing to something, and how much of it there is */
            const along = (length, at) => {
                let parts = 0, there = 0, before = false;

                for (let i = 0; i < length * 2; i++) {
                    const now = pixel(...at(i / 2 + 0.25)) !== "255,255,255";

                    parts += now && !before;
                    there += now;
                    before = now;
                }

                return [parts, there / (length * 2)];
            };

            await show("background: red; border-radius: 15px 0 15px 0");
            check("corners : a background", corners(), "-x-x");
            await show("background: red; border-top-right-radius: 50%");
            check("corners : one, in percents of each side", `${corners()} ${pixel(20 + 70, 20 + 3) === "255,255,255"} ${pixel(20 + 45, 20 + 3)}`, "x-xx true 255,0,0");
            await show("background: red; border-radius: 30px 10px / 10px 30px");
            check("corners : ellipses", `${pixel(20 + 12, 20 + 1) === "255,255,255"} ${pixel(20 + 1, 20 + 12)}`, "true 255,0,0");
            await show("border: 4px solid red; border-radius: 0 15px 15px 0");
            check("corners : borders", corners(1), "x--x");
            await show("", '<img src="pixels.png" style="display: block; width: 80px; height: 40px; border-radius: 0 0 20px 0"/>');
            await host.querySelector("img").decode();
            await draw();
            check("corners : an image is clipped", corners(), "xx-x");
            await show("border-radius: 0 0 20px 0; box-shadow: inset 0 0 0 40px red");
            check("corners : a shadow inside", corners(), "xx-x");
            await show("border-radius: 20px 0 0 0; box-shadow: 0 0 0 5px red");
            check("corners : a shadow around", `${pixel(17, 17) === "255,255,255"} ${pixel(103, 17)} ${pixel(20 + 40, 20 + 20)}`, "true 255,0,0 255,255,255");
            await show("border-radius: 20px 0 0 0; backdrop-filter: invert(1)");
            check("corners : a backdrop", corners(), "-xxx");

            const top = (x) => [20 + x, 22];

            await show("border-top: 4px dashed red");

            let [parts, there] = along(80, top);

            check("a dashed border", `${parts} ${there > 0.6 && there < 0.75} ${pixel(21, 22)} ${pixel(99, 22)}`, "7 true 255,0,0 255,0,0");
            await show("border-top: 4px dotted red");
            [parts, there] = along(80, top);
            check("a dotted one", `${parts} ${there > 0.45 && there < 0.65} ${pixel(22, 22)}`, "11 true 255,0,0");
            await show("border: 4px dashed red; border-radius: 12px");
            [parts] = along(56, (x) => [32 + x, 22]);
            check("around round corners", parts >= 4 && parts <= 6, true);
            await show("border: 4px solid blue; border-left: 4px dotted red");
            [parts] = along(32, (y) => [22, 24 + y]);
            check("one side", `${parts >= 3 && parts <= 5} ${along(72, (x) => [24 + x, 22]).join()}`, "true 1,1");
            await show("outline: 4px dashed red; outline-offset: 2px");
            [parts] = along(80, (x) => [20 + x, 16]);
            check("an outline", parts >= 6 && parts <= 8, true);
            host.remove();
        }
        /* }}} */

        /* {{{ A background that a child of the same size hides isn't drawn : it would show around it, where their edge is between two pixels */
        {
            const host = document.createElement("div");

            host.style.cssText = "position: fixed; left: 0; top: 0; width: 200px; height: 200px; background: rgb(0, 0, 90)";
            document.body.append(host);

            /* The pixels with some of the white of the parent, that nothing else has */
            const white = async () => {
                await draw();

                const ratio = screen.width / innerWidth;
                let count = 0;

                for (let y = 0; y < 200 * ratio; y++) {
                    for (let x = 0; x < 200 * ratio; x++) {
                        count += screen.data[(y * screen.width + x) * 4 + 1] > 2;
                    }
                }

                return count;
            };
            const build = (parent, child, around = "", inside = "") => {
                host.innerHTML = `<div style="position: absolute; left: 0; top: 0; transform-origin: 0 0; transform: translate(20.13px, 20.13px) ${around}">
                    <div style="width: 100px; height: 60px; background: rgb(255, 255, 255); ${parent}"><div style="height: 100%; background: rgb(80, 0, 0); ${child}">${inside}</div></div></div>`;

                return host.firstElementChild.firstElementChild;
            };

            for (const [name, parent, child, around, inside] of [["", "", ""], ["scaled", "", "", "scale(0.713)"], ["turned", "", "", "rotate(20deg)"], ["that clips", "overflow: hidden", ""],
                ["by a gradient", "", "background: linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0))"], ["by a gradient, scaled", "", "background: linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0))", "translate(100.25px, 50.25px) scale(0.7)"],
                ["by a gradient, turned", "", "background: linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0))", "rotate(20deg)"], ["by a radial gradient", "", "background: radial-gradient(circle, rgb(80, 0, 0), rgb(40, 0, 0) 20px)", "scale(0.713)"],
                ["by a repeating gradient", "", "background: repeating-linear-gradient(45deg, rgb(80, 0, 0) 0 5px, rgb(40, 0, 0) 5px 10px)", "scale(0.713)"],
                ["by the second of two gradients", "", "background: linear-gradient(rgb(90 0 0 / 50%), transparent), linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0))", "scale(0.713)"],
                ["by a gradient over the border", "", "box-sizing: border-box; border: 4px solid rgb(60, 0, 0); background: linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0)) border-box", "scale(0.713)"],
                ["by one that is hidden too", "", "background: rgb(0, 255, 0)", "", '<div style="height: 100%; background: rgb(80, 0, 0)"></div>']]) {
                build(parent, child, around, inside);
                check(`a background that is hidden ${name}`, await white(), 0);
            }

            for (const [name, parent, child] of [["rounded", "", "border-radius: 10px"], ["translucent", "", "background: rgb(80 0 0 / 50%)"], ["opacity", "", "opacity: 0.5"], ["hidden", "", "visibility: hidden"],
                ["none", "", "display: none"], ["lower", "", "height: 90%"], ["moved", "", "transform: translateX(10px)"], ["at another place", "", "position: relative; left: 10px"], ["in a padding", "padding: 5px", ""],
                ["a gradient that ends", "", "background: linear-gradient(rgb(80, 0, 0), transparent)"],
                ["a gradient that is smaller", "", "background: linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0)) 0 0 / 50% 100% no-repeat"], ["a gradient at another place", "", "background: linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0)) 10px 0 no-repeat"],
                ["a gradient in the padding", "", "padding: 5px; box-sizing: border-box; background: linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0)) content-box"], ["a gradient with corners", "", "border-radius: 10px; background: linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0))"]]) {
                build(parent, child);
                check(`a background that shows : ${name}`, await white() > 100, true);
            }

            /* What it shows of itself but its color stays */
            build("box-shadow: 0 0 0 4px rgb(0, 255, 0)", "");
            check("a background that is hidden, with a shadow", await white() > 100, true);

            /* It comes back with what hid it */
            const box = build("overflow: hidden", "height: 100%");
            const seen = [await white()];

            for (const [name, value] of [["height", "50%"], ["height", "100%"], ["opacity", "0.5"], ["opacity", ""], ["borderRadius", "8px"], ["borderRadius", ""], ["background", "transparent"], ["background", "rgb(80, 0, 0)"],
                ["background", "linear-gradient(rgb(80, 0, 0), transparent)"], ["background", "linear-gradient(rgb(80, 0, 0), rgb(40, 0, 0))"]]) {
                box.firstElementChild.style[name] = value;
                seen.push(await white());
            }

            box.insertAdjacentHTML("beforeend", '<div style="height: 30px"></div>');
            seen.push(await white());
            box.style.overflow = "auto";
            await draw();
            box.scrollTop = 20;
            seen.push(await white());
            box.firstElementChild.remove();
            seen.push(await white());
            check("a background, when what hides it changes", seen.map((count) => (count > 100 ? 1 : count ? "?" : 0)).join(""), "01010101010011");
            host.remove();
        }
        /* }}} */

        /* {{{ will-change: transform : drawn from a texture while it moves, and as usual when it doesn't (Graphics/KeptTextures.h) */
        {
            const host = document.createElement("div"), kept = () => document.getFrameStats().kept;
            const wait = (ms) => new Promise((done) => setTimeout(done, ms));
            const style = document.createElement("style");

            style.textContent = `.k-host { position: fixed; left: 0; top: 0; width: 400px; height: 400px; overflow: hidden; background: rgb(200, 210, 220) }
                .k-board { position: absolute; left: 0; top: 0; width: 100px; height: 100px; transform-origin: 0 0 }
                .k-page { position: absolute; top: 10px; width: 100px; height: 150px; overflow: hidden; background: rgb(255, 255, 255); box-shadow: 0 2px 8px rgb(0 0 0 / 40%) }
                .on .k-page { will-change: transform }
                .k-line { height: 12px; margin: 4px; background: rgb(0, 120, 200); color: rgb(255, 255, 255); font-size: 9px; border-radius: 3px }
                .k-first { height: 20px; margin: 0; background: rgb(255, 0, 0) }`;
            document.head.append(style);
            host.className = "k-host";
            document.body.append(host);

            const page = (left, more = "") => `<div class="k-page" style="left: ${left}px"><div class="k-first"></div>${more}`
                                              + Array.from({ length: 12 }, (_, i) => `<div class="k-line">line ${i}</div>`).join("") + "</div>";
            const board = () => host.firstChild, pages = () => [...host.querySelectorAll(".k-page")];
            const fill = async (more, count = 3) => {
                host.innerHTML = `<div class="k-board on">${Array.from({ length: count }, (_, i) => page(10 + i * 130, i === 1 ? more : "")).join("")}</div>`;
                await wait(300);
            };
            const at = (x, y, scale = 1) => { board().style.transform = `translate(${x}px, ${y}px) scale(${scale})`; };
            /* The pixels that aren't the ones of |other|, by more than |by| */
            const differ = (other, by) => {
                let count = 0;

                for (let i = 0; i < screen.data.length; i += 4) {
                    count += Math.max(Math.abs(screen.data[i] - other.data[i]), Math.abs(screen.data[i + 1] - other.data[i + 1]), Math.abs(screen.data[i + 2] - other.data[i + 2])) > by;
                }

                return count;
            };
            /* What shows now, and without the property */
            const without = async (by) => {
                const now = screen;

                board().classList.remove("on");
                await draw();

                const count = differ(now, by);

                board().classList.add("on");

                return count;
            };

            let before = kept();

            await fill("", 5);
            check("will-change : the textures are made before it moves, out of the window too", kept() - before >= 5, true);

            before = kept();
            at(20, 40);
            await draw();
            check("will-change : what moves", `${pixel(35, 55)} ${pixel(395, 395)} ${pixel(165, 55)}`, "255,0,0 200,210,220 255,0,0");
            check("will-change : the pixels it would have", await without(2), 0);
            await wait(250);
            before = kept();

            for (let i = 0; i < 12; i++) {
                at(20 + i, 40);
                await frames(1);
            }

            check("will-change : nothing is made again by a move", kept() - before, 0);

            /* A zoom : stretched, then as sharp as without (where the pages are on whole pixels, that the property puts them on) */
            for (let i = 0; i < 6; i++) {
                at(20, 40, 1 + i * 0.06);
                await frames(1);
            }

            await draw();
            check("will-change : what is scaled", pixel(20 + 60 * 1.3, 40 + 20 * 1.3), "255,0,0");
            await wait(300);
            await draw();
            check("will-change : once it's still, the pixels it would have", await without(0), 0);
            at(5, 5, 0.3);
            await wait(300);
            await draw();
            /*
                (without the shadows : a record that is expensive is kept in a texture of its size, which is shrunk, but not
                in an element that is kept, where it's drawn again and is sharper)
            */
            pages().forEach((page) => { page.style.boxShadow = "none"; });
            await wait(300);
            await draw();
            check("will-change : and smaller", await without(0), 0);
            pages().forEach((page) => { page.style.boxShadow = ""; });
            at(5, 5, 6);
            await wait(300);
            at(7, 5, 6);
            await draw();
            check("will-change : too large for a texture", pixel(7 + 6 * 15, 5 + 6 * 15), "255,0,0");

            /* What changes in it while it moves is shown, and only its own texture is another */
            const inside = `<div class="k-box" style="position: absolute; left: 10px; top: 30px; width: 80px; height: 60px; overflow: auto; background: rgb(255, 255, 0)">
                <div class="k-in" style="width: 40px; height: 30px; background: rgb(0, 255, 0)"></div><div style="height: 200px; background: rgb(0, 0, 0)"></div></div>`;
            const changes = {
                "a color": (box, one) => { one.style.background = "rgb(255, 0, 255)"; },
                "a text": (box, one) => { one.textContent = "MMMM"; },
                "an element that is added": (box) => { box.insertAdjacentHTML("afterbegin", '<div style="width: 20px; height: 20px; background: rgb(255, 0, 0)"></div>'); },
                "an element that is removed": (box, one) => { one.remove(); },
                "a size": (box, one) => { one.style.width = "70px"; },
                "display: none": (box, one) => { one.style.display = "none"; },
                "visibility: hidden": (box, one) => { one.style.visibility = "hidden"; },
                "an opacity": (box, one) => { one.style.opacity = "0.3"; },
                "a transform": (box, one) => { one.style.transform = "translateX(30px)"; },
                "what is scrolled": (box) => { box.scrollTop = 25; },
                "a <canvas>": (box) => { const context = box.querySelector("canvas").getContext("2d"); context.fillStyle = "rgb(1, 2, 250)"; context.fillRect(0, 0, 20, 10); },
                "its own background": (box) => { box.parentNode.style.background = "rgb(120, 0, 0)"; },
                "its own opacity": (box) => { box.parentNode.style.opacity = "0.4"; },
                "its own transform": (box) => { box.parentNode.style.transform = "translateY(20px)"; }
            };

            for (const [name, change] of Object.entries(changes)) {
                await fill(name === "a <canvas>" ? inside.replace("</div><div", '</div><canvas width="30" height="20" style="display: block"></canvas><div') : inside);
                at(3, 5);
                await draw();

                const shown = screen;

                before = kept();
                change(host.querySelector(".k-box"), host.querySelector(".k-in"));
                at(3, 5);
                await draw();

                const seen = differ(shown, 40) > 20;

                at(4, 5);
                await draw();
                check(`will-change : ${name}, while it moves`, `${seen} ${await without(40)} ${kept() - before <= (/^its own (opacity|transform)/.test(name) ? 0 : 2)}`, "true 0 true");
            }

            /* What changes while nothing moves is in the textures of the next move : the layout too, that only Yoga knows of */
            const still = {
                "a color": (box, one) => { one.style.background = "rgb(255, 0, 255)"; },
                "a place": (box, one) => { one.style.position = "relative"; one.style.left = "30px"; },
                "a width": (box, one) => { one.style.width = "70px"; },
                "a margin": (box, one) => { one.style.marginTop = "25px"; },
                "a padding": (box) => { box.style.paddingLeft = "25px"; },
                "the place of an absolute box": (box) => { box.style.top = "50px"; },
                "its own height": (box) => { box.parentNode.style.height = "80px"; }
            };

            for (const [name, change] of Object.entries(still)) {
                await fill(inside);
                at(3, 5);
                await wait(300);
                await draw();

                const shown = screen;

                before = kept();
                change(host.querySelector(".k-box"), host.querySelector(".k-in"));
                await wait(300);

                const made = kept() - before;

                at(4, 5);
                await draw();
                at(3, 5);
                await draw();
                check(`will-change : ${name}, while it's still`, `${made > 0 && made <= 2} ${differ(shown, 40) > 20} ${await without(40)}`, "true true 0");
            }

            /* The ones after it are placed elsewhere : theirs are the same */
            await fill("");
            board().style.cssText = "display: flex; flex-direction: column; width: 100px; height: 600px";
            pages().forEach((page) => { page.style.cssText = "position: relative; left: 0; top: 0; flex: none"; });
            await wait(300);
            before = kept();
            pages()[0].style.height = "170px";
            await wait(300);
            check("will-change : one that is larger, before others", kept() - before <= 2 && kept() > before, true);

            /* A canvas that draws at each frame, and nothing says it */
            await fill('<canvas width="30" height="20" style="display: block"></canvas>');
            at(3, 5);
            await wait(300);

            const drawn = host.querySelector("canvas").getContext("2d");

            before = kept();

            for (let i = 0; i < 100; i++) {
                drawn.fillStyle = i % 2 ? "rgb(1, 2, 250)" : "rgb(250, 2, 1)";
                drawn.fillRect(0, 0, 30, 20);
                await frames(1);
            }

            check("will-change : a <canvas> that draws at each frame", kept() - before <= 12, true);

            /* No texture is that high : nothing waits for one */
            host.innerHTML = `<div class="k-board on">${[0, 1, 2, 3].map((i) => page(10 + i * 90).replace("px\"", "px; width: 60px; height: 9000px\"")).join("")}</div>`;
            await wait(500);
            before = document.getFrameStats().frames;
            await wait(500);
            check("will-change : too high for a texture", document.getFrameStats().frames - before < 20, true);

            /* One that changes all the time is drawn as usual, the others aren't made again */
            await fill(inside);
            at(3, 5);
            await draw();
            before = kept();

            for (let i = 0; i < 40; i++) {
                host.querySelector(".k-in").style.background = i % 2 ? "rgb(255, 0, 255)" : "rgb(0, 255, 255)";
                at(3 + i % 5, 5);
                await frames(1);
            }

            check("will-change : one changes at each frame", kept() - before < 12, true);
            await draw();
            check("will-change : and is what it is now", await without(40), 0);

            /* What reads what is under it finds the page, when nothing shows through that one */
            const glass = '<div style="position: absolute; left: 0; top: 0; width: 60px; height: 40px; backdrop-filter: invert(1)"></div>';

            await fill(glass);
            before = kept();
            at(2, 3);
            await draw();
            check("will-change : a backdrop-filter in it", `${pixel(2 + 150, 3 + 15)} ${kept() - before}`, "0,255,255 0");
            pages()[1].style.background = "none";
            await wait(300);
            at(4, 3);
            await draw();
            /* (a shadow kept in a texture is rounded another way than one that is drawn : 1 of 255) */
            check("will-change : one that has no background", `${pixel(4 + 150, 3 + 15)} ${await without(1)}`, "0,255,255 0");

            /* What clips it, what is over it, and what is found there */
            await fill("");
            host.insertAdjacentHTML("beforeend", '<div style="position: absolute; left: 0; top: 60px; width: 400px; height: 10px; background: rgb(9, 9, 9)"></div>');
            host.style.width = "200px";
            at(3, 5);
            await draw();
            check("will-change : what is over it, and what clips it", `${pixel(60, 65)} ${pixel(190, 20)} ${pixel(230, 20) !== "255,0,0"}`, "9,9,9 255,0,0 true");
            at(30, 5);
            await frames(2);
            check("will-change : where its elements are", pages()[0].firstChild.getBoundingClientRect().left, 40);
            host.style.width = "";

            /* A window that is resized is drawn from the textures too, then as usual */
            await fill(inside);
            at(3, 5);
            await draw();
            await wait(400);

            const size = [window.innerWidth, window.innerHeight], resized = [];

            for (const pause of [0, 400]) {
                window.resizeByUser([size[0] + 20, size[1], ...size]);
                await frames(3);
                await wait(pause);
                await draw();
                resized.push(await without(40));
                await wait(400);
            }

            check("will-change : while the window is resized, and after", `${window.innerWidth === size[0]} ${resized}`, "true 0,0");

            /* As a transform, it's what the absolute boxes in it are placed from */
            host.insertAdjacentHTML("beforeend", '<div class="k-off" style="margin: 50px 0 0 70px; width: 50px; height: 50px"><div style="position: absolute; left: 5px; top: 6px; width: 10px; height: 10px"></div></div>');
            await frames(3);

            const off = host.querySelector(".k-off"), from = () => {
                const a = off.getBoundingClientRect(), b = off.firstChild.getBoundingClientRect();

                return `${b.left - a.left},${b.top - a.top}`;
            };
            const placed = [from()];

            for (const value of ["transform", "auto"]) {
                off.style.willChange = value;
                await frames(3);
                placed.push(from());
            }

            check("will-change : where an absolute box is", `${placed[0] === placed[2]} ${placed[0] !== placed[1]} ${placed[1]}`, "true true 5,6");
            off.remove();

            /* Its sides are on the pixels, moving or not : what covers all of it hides all of it */
            for (const [name, lines] of [["with a texture", 12], ["too small for one", 1]]) {
                host.innerHTML = `<div class="k-board on">${[0, 1].map((i) => `<div class="k-page" style="box-shadow: none; left: ${10 + i * 110.5}px">
                    <div style="height: 100%; background: rgb(80, 0, 0)">${'<div style="height: 10px; background: rgb(80, 0, 0)"></div>'.repeat(lines)}</div></div>`).join("")}</div>`;
                host.style.background = "rgb(0, 0, 90)";
                at(20, 20, 0.7);
                await wait(300);

                let light = 0, changed = 0, off = 0;
                /* The page and what is around it have no green : the white behind would */
                const count = () => {
                    let inside = 0;

                    for (let i = 0; i < screen.width * 400 * window.devicePixelRatio * 4; i += 4) {
                        light += screen.data[i + 1] > 2 && screen.data[i] !== 255;
                        inside += screen.data[i] === 80;
                    }

                    return inside;
                };

                for (const [x, y, scale] of [[20.25, 20.25, 0.7], [20.13, 20.4, 0.7013], [21, 21.3, 0.3713], [22.2, 20.1, 0.05], [20.6, 20.7, 1]]) {
                    at(x, y, scale);
                    await wait(300);
                    at(x + 0.21, y + 0.13, scale);
                    await draw();

                    const moving = count();
                    const rect = pages()[1].getBoundingClientRect();

                    off = Math.max(off, Math.abs(rect.left - (x + 0.21 + 120.5 * scale)), Math.abs(rect.width - 100 * scale));
                    await wait(300);
                    await draw();
                    changed += Math.abs(count() - moving);
                }

                check(`will-change : the sides of a page, ${name}`, `${light} ${changed} ${off < 0.01}`, "0 0 true");
            }

            host.style.background = "";
            await fill("");

            /* It goes while it moves */
            at(33, 5);
            await frames(1);
            pages()[0].remove();
            await draw();
            check("will-change : one that goes", `${pixel(60, 25)} ${pixel(180, 25)}`, "200,210,220 255,0,0");
            host.remove();
            style.remove();
            await frames(3);
        }
        /* }}} */
    } catch (e) {
        console.log(`  FAIL ${e} ${e.stack}`);
    }

    console.log(`DISPLAY ${passed}/${checks}`);
    process.exit(0);
});
