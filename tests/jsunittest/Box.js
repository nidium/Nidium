/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Canvases that are boxes of CSS : canvas.setBox(new BoxStyle({...}), paragraph). Their pixels are read on the window.

(function() {

const WHITE = [255, 255, 255, 255], BLACK = [0, 0, 0, 255];
const RED = [255, 0, 0, 255], GREEN = [0, 255, 0, 255], BLUE = [0, 0, 255, 255];

function assertColor(actual, expected, msg) {
    for (let i = 0; i < 4; i++) {
        Assert(Math.abs(actual[i] - expected[i]) <= 3, `${msg} : expected ${expected} but got ${actual}`);
    }
}

function wait(ms) {
    return new Promise((resolve) => setTimeout(resolve, ms));
}

/* A function that gives the color of a pixel of the window (in points) */
async function readScreen() {
    /* The first call only enables the readback */
    document.getScreenData();
    await wait(150);

    const screen = document.getScreenData();
    const ratio = window.devicePixelRatio;

    return (x, y) => {
        const i = (Math.floor(y * ratio) * screen.width + Math.floor(x * ratio)) * 4;

        return Array.from(screen.data.slice(i, i + 4));
    };
}

/* A canvas at this place of a white background that covers the window, in |t.root| */
function box(t, x, y, width, height, style, paragraph) {
    const canvas = new Canvas();

    canvas.setLayout({ position: "absolute", left: x, top: y, width, height });
    t.root.add(canvas);

    if (style !== undefined || paragraph !== undefined) {
        canvas.setBox(style ? new BoxStyle(style) : null, paragraph || null);
    }

    return canvas;
}

/* A test that is an async function : what it displayed is removed, and its exception is its result */
function test(name, fn) {
    Tests.registerAsync(name, (next) => {
        const current = Tests.currentTest;
        const root = new Canvas();

        root.setLayout({ position: "absolute", left: 0, top: 0, width: 400, height: 300 });
        root.setBox(new BoxStyle({ background: "#ffffff" }));
        document.canvas.add(root);

        fn({ root }).then(() => {
            root.removeFromParent();

            if (Tests.currentTest === current && !current.finished) {
                next();
            }
        }, (error) => {
            root.removeFromParent();
            setTimeout(() => { throw error; }, 0);
        });
    }, 5000);
}

test("Box background and radius", async (t) => {
    box(t, 10, 10, 60, 40, { background: "#ff0000" });
    box(t, 80, 10, 60, 40, { background: "#00ff00", radius: 20 });
    box(t, 150, 10, 60, 40, { background: "blue", radius: "50%" });
    box(t, 220, 10, 60, 40, { background: "rgba(0, 0, 0, .5)" });
    box(t, 290, 10, 60, 40, {});

    const at = await readScreen();

    assertColor(at(11, 11), RED, "a corner");
    assertColor(at(69, 49), RED, "the opposite corner");
    assertColor(at(71, 11), WHITE, "after the box");
    assertColor(at(82, 12), WHITE, "a round corner");
    assertColor(at(110, 30), GREEN, "in a round box");
    assertColor(at(81, 30), GREEN, "the side of a round box");
    assertColor(at(152, 12), WHITE, "a round corner in percents");
    assertColor(at(180, 30), BLUE, "in a round box");
    assertColor(at(250, 30), [127, 127, 127, 255], "a translucent background");
    assertColor(at(320, 30), WHITE, "a style that paints nothing");
});

test("Box borders", async (t) => {
    box(t, 10, 10, 60, 40, { background: "#00ff00", borderWidth: 4, borderColor: "#ff0000" });
    box(t, 80, 10, 60, 40, { borderWidth: [4, 8, 4, 8], borderColor: ["red", "lime", "blue", "black"] });
    box(t, 150, 10, 60, 40, { background: "#00ff00", borderWidth: [0, 0, 5, 0], borderColor: "#ff0000" });
    box(t, 220, 10, 60, 40, { borderWidth: 4, borderColor: "#ff0000", radius: 20 });

    const at = await readScreen();

    assertColor(at(12, 12), RED, "a uniform border");
    assertColor(at(67, 30), RED, "its right side");
    assertColor(at(15, 15), GREEN, "inside it");
    assertColor(at(110, 12), RED, "the top side");
    assertColor(at(136, 30), GREEN, "the right side");
    assertColor(at(110, 48), BLUE, "the bottom side");
    assertColor(at(84, 30), BLACK, "the left side");
    assertColor(at(110, 30), WHITE, "inside the four sides");
    assertColor(at(180, 11), GREEN, "no top side");
    assertColor(at(180, 47), RED, "the bottom side alone");
    assertColor(at(222, 12), WHITE, "a round corner");
    assertColor(at(222, 30), RED, "the side of a round border");
    assertColor(at(250, 30), WHITE, "inside a round border");
});

test("Box shadows and outline", async (t) => {
    const under = box(t, 20, 20, 60, 40, { shadows: [{ x: 10, y: 10, color: "#ff0000" }] });
    /* The first shadow is over the others */
    box(t, 110, 20, 60, 40, { background: "#00ff00", shadows: [{ spread: 4, color: "blue" }, { spread: 8, color: "red" }] });
    box(t, 200, 20, 60, 40, { background: "#ffffff", shadows: [{ x: 0, y: 6, color: "#0000ff", inset: true }] });
    const line = box(t, 290, 20, 60, 40, { background: "#00ff00", outline: { width: 3, offset: 2, color: "red" } });

    Assert.equal(under.coating, 10, "a canvas is drawn as far as its shadow");
    Assert.equal(line.coating, 5, "and as its outline");

    const at = await readScreen();

    assertColor(at(50, 40), WHITE, "nothing of a shadow under its box");
    assertColor(at(85, 50), RED, "a shadow beside its box");
    assertColor(at(50, 65), RED, "a shadow under its box");
    assertColor(at(140, 40), GREEN, "a box over its shadows");
    assertColor(at(108, 40), BLUE, "the first shadow");
    assertColor(at(104, 40), RED, "the second one");
    assertColor(at(230, 23), BLUE, "a shadow inside");
    assertColor(at(230, 40), WHITE, "after it");
    assertColor(at(289, 40), WHITE, "between a box and its outline");
    assertColor(at(286, 40), RED, "the outline");
    assertColor(at(283, 40), WHITE, "after it");

    line.setBox(new BoxStyle({ background: "#0000ff" }));
    Assert.equal(line.coating, 0, "the coating follows the style");

    const after = await readScreen();

    assertColor(after(320, 40), BLUE, "another style");
    assertColor(after(286, 40), WHITE, "without the outline");
});

test("Box text", async (t) => {
    const paragraph = new Paragraph();
    const write = (color) => {
        /* A line of text over its own background : its place can be read */
        paragraph.begin(new TextStyle({ size: 20, color, background: color }));
        paragraph.text("nidium");
    };

    write("#ff0000");

    /* As wide as its text, with its paddings */
    const canvas = new Canvas();

    canvas.setLayout({ position: "absolute", left: 20, top: 20, paddingLeft: 10, paddingTop: 6, paddingRight: 4, paddingBottom: 2 });
    canvas.setMeasure(paragraph);
    canvas.setBox(new BoxStyle({ background: "#00ff00" }), paragraph);
    t.root.add(canvas);

    /* A text without a style */
    const alone = box(t, 200, 20, 100, 30, undefined, paragraph);

    let at = await readScreen();

    Assert(canvas.layoutWidth > 50 && canvas.layoutWidth < 120, "the size is the one of the text : " + canvas.layoutWidth);
    assertColor(at(25, 35), GREEN, "the left padding");
    assertColor(at(60, 23), GREEN, "the top padding");
    assertColor(at(60, 35), RED, "the text");
    assertColor(at(20 + canvas.layoutWidth - 2, 35), GREEN, "the right padding");
    assertColor(at(202, 30), RED, "a text alone");

    /* Changed in place, then told */
    write("#0000ff");
    canvas.setMeasure(paragraph);
    canvas.requestPaint();
    alone.requestPaint();

    at = await readScreen();
    assertColor(at(60, 35), BLUE, "another text");
    assertColor(at(202, 30), BLUE, "in both boxes");
});

test("Box size, opacity and end", async (t) => {
    const canvas = box(t, 10, 10, 40, 40, { background: "#ff0000" });
    const faded = box(t, 100, 10, 40, 40, { background: "#00ff00", borderWidth: 5, borderColor: "#00ff00" });
    let paints = 0;

    canvas.addEventListener("paint", () => paints++);
    faded.opacity = 0.5;

    let at = await readScreen();

    assertColor(at(30, 30), RED, "the box");
    /* As a whole : what its border covers isn't darker */
    assertColor(at(120, 30), [127, 255, 127, 255], "a translucent box");
    assertColor(at(102, 30), [127, 255, 127, 255], "its border over its background");

    canvas.setLayout({ position: "absolute", left: 10, top: 10, width: 80, height: 60 });
    at = await readScreen();
    assertColor(at(85, 65), RED, "a bigger box is painted again");

    Assert.equal(paints, 0, "a box has no paint event");
    Assert.equal(canvas.getContext("2d"), null, "nor a 2D context");
    Assert.equal(canvas.ctx, null, "its own isn't for scripts");
    Assert.equal(canvas.ownSurface, false, "it has no surface");
    canvas.clear();

    canvas.setBox(null);
    at = await readScreen();
    assertColor(at(30, 30), WHITE, "not a box anymore");
    Assert.equal(paints, 1, "it's painted by scripts again");

    const ctx = canvas.getContext("2d");

    Assert(ctx !== null, "a 2D context");
    ctx.fillStyle = "#0000ff";
    ctx.fillRect(0, 0, 40, 40);
    at = await readScreen();
    assertColor(at(30, 30), BLUE, "drawn by a script");
});

Tests.register("Box arguments", () => {
    const throws = (fn, msg) => {
        let thrown = false;

        try {
            fn();
        } catch (e) {
            thrown = true;
        }

        Assert(thrown, msg);
    };

    const drawn = new Canvas(10, 10), sized = new Canvas(10, 10), canvas = new Canvas(10, 10);

    drawn.getContext("2d");
    sized.setSurfaceSize(20, 20);

    throws(() => drawn.setBox(new BoxStyle({})), "a canvas that has a context");
    throws(() => sized.setBox(new BoxStyle({})), "a canvas whose surface has its own size");
    throws(() => canvas.setBox({ background: "red" }), "an object that isn't a style");
    throws(() => canvas.setBox(null, {}), "an object that isn't a paragraph");

    canvas.setBox(new BoxStyle());
    canvas.setBox(new BoxStyle({ radius: "a", borderWidth: "b", shadows: 3, outline: null, background: 12 }));
    canvas.setBox(null, new Paragraph());
    canvas.setBox(null);
    canvas.setBox(null, null);
});

/* Boxes without a reference are collected with what they share still used by others */
test("Box collected", async (t) => {
    const style = new BoxStyle({ background: "#ff0000", shadows: [{ x: 2, y: 2, blur: 4, color: "black" }] });

    for (let i = 0; i < 2000; i++) {
        new Canvas(10, 10).setBox(style);
    }

    const canvas = new Canvas();

    canvas.setLayout({ position: "absolute", left: 10, top: 10, width: 40, height: 40 });
    canvas.setBox(style);
    t.root.add(canvas);

    for (let i = 0; i < 20; i++) {
        const passing = new Canvas(30, 30);

        passing.setBox(style);
        t.root.add(passing);
        await wait(10);
        passing.removeFromParent();
    }

    assertColor((await readScreen())(30, 30), RED, "the one that stays");
});

})();
