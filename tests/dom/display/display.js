/*
    What the display of a document has to do : the boxes of the elements are
    where the styles put them, painted as the styles say, follow the
    changes of the document, and the mouse events of their canvases become
    the ones of the DOM. Prints "DISPLAY <passed>/<checks>".
*/
const boxOf = (node) => node[Object.getOwnPropertySymbols(node).find((symbol) => symbol.description == "box")];
let screen = null;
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
    const d = boxOf(node).canvas.getDimensions();

    return `${d.aleft},${d.atop} ${d.width}x${d.height}`;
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

        await draw();
        check("flex container", pixel(5, 5), "30,60,200");
        check("flex item", pixel(50, 25), "255,255,255");
        check("flex item with its class", pixel(200, 25), "255,200,0");
        check("border", pixel(22, 72), "200,0,0");
        check("background", pixel(30, 80), "0,160,0");
        check("absolute box", pixel(380, 400), "128,0,128");
        check("background of the body", pixel(395, 150), "240,240,240");
        check("block with margin, border and padding", rect(card), "20,70 360x48");
        check("inline-block keeps the width of its content", boxOf(button).canvas.getDimensions().width < 100, true);

        /* Text : a box that only has text is the canvas of its paragraph */
        const text = boxOf(long).own.paragraph;

        check("text on several lines", text.lineCount > 2, true);
        check("its box is as high", rect(long).endsWith(`x${Math.ceil(text.height)}`), true);
        check("an inline box is a part of the text", boxOf(document.getElementById("bold")).canvas, null);

        const inl = document.getElementById("inl"), bold = document.getElementById("bold");
        const atom = document.getElementById("atom"), big = document.getElementById("big");
        const run = boxOf(inl).runs[0];
        let leaf = run.leaf.getDimensions();
        /* Where the text of a span is, in the window */
        const span = (node) => {
            const at = run.spans.indexOf(boxOf(node));
            const r = run.paragraph.rects(run.spans[at + 1], run.spans[at + 2]);

            leaf = run.leaf.getDimensions();

            return { left: leaf.aleft + r[0], top: leaf.atop + r[1], width: r[2], height: r[3] };
        };
        const mark = span(document.getElementById("mark"));
        const place = run.paragraph.placeholders();
        const a = boxOf(atom).canvas.getDimensions();
        const g = boxOf(big).canvas.getDimensions();

        check("background of a span", pixel(mark.left + 1, mark.top + 2), "255,255,0");
        check("text is painted", pixel(g.aleft + 12, g.atop + 20), "0,0,255");
        check("an inline-block is in the line", a.left > mark.left - leaf.aleft && a.left == Math.round(place[0])
                                                 && a.top == Math.round(place[1]), true);
        check("which has its size", `${place[2]}x${place[3]}`, `${a.width}x${a.height}`);
        check("the line is as high", leaf.height >= a.height, true);
        check("text that is cut", boxOf(document.getElementById("cut")).own.paragraph.truncated, true);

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
        check("display: none removed", rect(card), "20,90 360x67");
        extra.remove();
        await draw();
        check("removed", pixel(5, 5), "30,60,200");

        /* The mouse : what the canvases get from nidium */
        const viewport = boxOf(document).canvas;
        const mouse = (type, node, x, y) => viewport.fireEvent(type, { x, y, target: boxOf(node).canvas, which: 1 });
        const b = boxOf(button).canvas.getDimensions();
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

        const c = boxOf(checkbox).canvas.getDimensions();

        mouse("mousemove", checkbox, c.aleft + 5, c.atop + 5);
        mouse("mousedown", checkbox, c.aleft + 5, c.atop + 5);
        mouse("mouseup", checkbox, c.aleft + 5, c.atop + 5);
        await draw();
        check("a click checks the box", checkbox.checked, true);
        check("which is painted", pixel(c.aleft + 6, c.atop + 6), "0,0,0");

        /* The mouse in the text : the span that is there */
        const at = span(bold);

        viewport.fireEvent("mousemove", { x: at.left + at.width / 2, y: at.top + at.height / 2, target: run.leaf, which: 0 });
        check("a span under the mouse", bold.matches(":hover") && inl.matches(":hover"), true);
        viewport.fireEvent("mousemove", { x: leaf.aleft + 2, y: at.top + at.height / 2, target: run.leaf, which: 0 });
        check("the text around it", !bold.matches(":hover") && inl.matches(":hover"), true);

        /* The text changes : the atom follows, the box of a line that breaks is higher */
        bold.textContent = "a much bolder text";
        await draw();
        check("an atom follows its text", boxOf(atom).canvas.getDimensions().left > a.left, true);
        inl.style.width = "120px";
        await draw();
        check("lines break around an atom", run.paragraph.lineCount > 2
                                            && boxOf(inl).canvas.getDimensions().height == Math.ceil(run.paragraph.height), true);
        bold.style.display = "block";
        await draw();
        check("an inline box that becomes a block", boxOf(inl).runs.length == 2 && boxOf(bold).canvas !== null
                                                    && boxOf(bold).canvas.getDimensions().width == 120, true);
        bold.style.display = "";
        await draw();
        check("and a part of the text again", boxOf(inl).runs.length == 1 && boxOf(bold).canvas === null, true);
    } catch (e) {
        console.log(`  FAIL ${e} ${e.stack}`);
    }

    console.log(`DISPLAY ${passed}/${checks}`);
    process.exit(0);
});
