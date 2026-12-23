/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// canvas.translateX, scaleX, rotation... : where a canvas and what it has are drawn, clipped, and found by the mouse

(function() {

const RATIO = window.devicePixelRatio;
const WHITE = [255, 255, 255, 255], RED = [255, 0, 0, 255], GREEN = [0, 255, 0, 255], BLUE = [0, 0, 255, 255],
      BLACK = [0, 0, 0, 255];

const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

async function readScreen() {
    /* The first call only enables the readback */
    document.getScreenData();
    await wait(120);

    const screen = document.getScreenData();

    return (x, y) => {
        const i = (Math.floor(y * RATIO) * screen.width + Math.floor(x * RATIO)) * 4;

        return Array.from(screen.data.slice(i, i + 4));
    };
}

function assertColor(actual, expected, msg, by = 3) {
    Assert(actual.every((c, i) => Math.abs(c - expected[i]) <= by), `${msg} : expected ${expected} but got ${actual}`);
}

function test(name, fn, timeout = 5000) {
    Tests.registerAsync("Transform " + name, async (next) => {
        const root = new Canvas(400, 300);

        root.position = "absolute";
        root.setBox(new BoxStyle({ background: "#ffffff" }));
        document.canvas.add(root);

        try {
            await fn(root);
        } finally {
            root.removeFromParent();
        }

        next();
    }, timeout);
}

/* The ways a canvas is drawn : a box, a record, a surface */
const KINDS = {
    box: (canvas, color) => canvas.setBox(new BoxStyle({ background: color })),
    record: (canvas, color) => fill(canvas, canvas.getContext("2d", { record: true }), color),
    surface: (canvas, color) => fill(canvas, canvas.getContext("2d", { record: false }), color)
};

function fill(canvas, ctx, color) {
    ctx.fillStyle = color;
    ctx.fillRect(0, 0, canvas.width, canvas.height);
}

function put(parent, left, top, width, height, color, kind = "box") {
    const canvas = new Canvas(width, height);

    canvas.position = "relative";
    canvas.setLayout({ position: "absolute", left, top, width, height });
    parent.add(canvas);

    if (color) {
        KINDS[kind](canvas, color);
    }

    return canvas;
}

for (const kind in KINDS) {
    test(`of a ${kind}`, async (root) => {
        const moved = put(root, 10, 10, 40, 40, "#ff0000", kind), scaled = put(root, 110, 30, 20, 20, "#ff0000", kind),
              turned = put(root, 200, 40, 80, 20, "#ff0000", kind), corner = put(root, 300, 10, 20, 20, "#ff0000", kind);

        moved.translateX = 40;
        moved.translateY = 5;
        scaled.scale = 3;
        turned.rotation = 90;
        corner.originX = corner.originY = 0;
        corner.scaleX = 2;

        let at = await readScreen();

        assertColor(at(30, 30), WHITE, "where it was");
        assertColor(at(52, 17), RED, "moved");
        assertColor(at(88, 53), RED, "moved, its other corner");
        assertColor(at(70, 57), WHITE, "moved, under it");
        assertColor(at(92, 12), RED, "larger, from its middle");
        assertColor(at(148, 68), RED, "larger, its other corner");
        assertColor(at(152, 40), WHITE, "larger, after it");
        assertColor(at(240, 12), RED, "turned, its top");
        assertColor(at(240, 88), RED, "turned, its bottom");
        assertColor(at(210, 50), WHITE, "turned, where it was");
        assertColor(at(338, 28), RED, "from its corner");
        assertColor(at(298, 28), WHITE, "from its corner, before it");
        assertColor(at(310, 32), WHITE, "wider only");
        Assert.equal(moved.layoutLeft, root.layoutLeft + 10, "the layout doesn't know");

        moved.translateX = 0;
        scaled.scale = 0;
        turned.rotation = 0;
        at = await readScreen();
        assertColor(at(30, 30), RED, "back");
        assertColor(at(70, 30), WHITE, "nothing is left where it was");
        assertColor(at(120, 40), WHITE, "a scale of 0");
        assertColor(at(210, 50), RED, "turned back");
        assertColor(at(240, 20), WHITE, "nothing is left of it turned");

        scaled.scale = 1;
        scaled.opacity = 0.5;
        scaled.rotation = 45;
        at = await readScreen();
        assertColor(at(120, 40), [255, 127, 127, 255], "seen again, translucent", 4);
        assertColor(at(120, 28), [255, 127, 127, 255], "its corner, at the top", 4);
        assertColor(at(111, 31), WHITE, "where its corner was");
    });
}

test("with what it has, and what clips it", async (root) => {
    const view = put(root, 20, 20, 100, 100, "#0000ff"), group = put(view, 0, 0, 100, 100),
          child = put(group, 0, 0, 20, 20, "#ff0000"), inner = put(child, 5, 5, 10, 10, "#00ff00", "record");

    view.overflow = false;
    /* A quarter turn : the corner at the top left goes to the top right */
    group.rotation = 90;

    let at = await readScreen();

    assertColor(at(102, 22), RED, "turned with its parent");
    assertColor(at(110, 30), GREEN, "and what it has");
    assertColor(at(30, 30), BLUE, "where it was");

    /* To the right by 10, in the group : down by 10 in the window. Then half out of the view */
    child.translateX = 10;
    group.translateX = 10;
    at = await readScreen();
    assertColor(at(115, 31), RED, "one in the other");
    assertColor(at(115, 28), BLUE, "it went down");
    assertColor(at(122, 40), WHITE, "clipped by the one around it");

    /* What clips is turned : a square on its corner */
    child.translateX = group.translateX = group.rotation = 0;
    view.rotation = 45;
    child.setLayout({ position: "absolute", left: -50, top: -50, width: 200, height: 200 });
    at = await readScreen();
    assertColor(at(70, 5), RED, "its top corner");
    assertColor(at(25, 25), WHITE, "out of it, in the rectangle around it");
    assertColor(at(115, 115), WHITE, "out of it, at the other side");
    assertColor(at(70, 70), RED, "its middle");
});

test("into the clip, and out of it", async (root) => {
    const view = put(root, 0, 0, 100, 100), list = put(view, 0, 0, 100, 5000), rows = [];

    view.overflow = false;

    for (let i = 0; i < 60; i++) {
        rows.push(put(list, 0, 0, 100, 20, i % 2 ? "#00ff00" : "#ff0000"));
        rows[i].setLayout({ position: "relative", width: 100, height: 20, flexShrink: 0 });
    }

    const last = put(rows[59], 0, 0, 20, 20, "#0000ff");

    /* A few frames where nothing changes : the walk skips what is out of the clip */
    let at = await readScreen();

    assertColor(at(50, 30), GREEN, "the second one");
    last.translateY = -59 * 20;
    at = await readScreen();
    assertColor(at(10, 10), BLUE, "what a row far under has");
    last.translateY = 0;
    rows[40].translateY = -40 * 20 + 40;
    at = await readScreen();
    assertColor(at(10, 10), RED, "gone");
    assertColor(at(50, 50), RED, "a row far under");
    await wait(100);
    view.scrollTop = 20;
    at = await readScreen();
    assertColor(at(50, 30), RED, "scrolled");
    assertColor(at(50, 10), GREEN, "with the others");
    list.scale = 0.5;
    list.originX = list.originY = 0;
    view.scrollTop = 0;
    at = await readScreen();
    assertColor(at(25, 95), GREEN, "smaller, more of them show");
    assertColor(at(75, 95), WHITE, "smaller");
    /* Moved and out of the view : all that is in it is too */
    view.translateX = 150;
    at = await readScreen();
    assertColor(at(25, 15), WHITE, "not there anymore");
    assertColor(at(175, 15), GREEN, "there");
});

test("the mouse", async (root) => {
    const button = put(root, 50, 50, 40, 20, "#ff0000"), inner = put(button, 10, 5, 10, 10, "#00ff00"), got = [];

    root.addEventListener("mousedown", (ev) => got.push([root, button, inner].indexOf(ev.target)));

    const press = async (x, y) => {
        got.length = 0;
        window.touch("start", 1, x, y);
        await frame(); await frame(); await frame();
        window.touch("end", 1, x, y);
        await frame(); await frame();

        return ["root", "button", "inner"][got[0]];
    };

    await frame(); await frame();
    Assert.equal(await press(65, 60), "inner", "without a transform");
    button.translateX = 100;
    Assert.equal(await press(65, 60), "root", "where it was");
    Assert.equal(await press(165, 60), "inner", "moved");
    Assert.equal(await press(185, 60), "button", "moved");
    button.translateX = 0;
    button.rotation = 90;
    /* From 60 to 80, and from 40 to 80 */
    Assert.equal(await press(70, 42), "button", "turned");
    Assert.equal(await press(70, 55), "inner", "turned");
    Assert.equal(await press(52, 60), "root", "turned, where it was");
    button.scale = 0;
    Assert.equal(await press(70, 60), "root", "a scale of 0");
});

test("where it's pressed", async (root) => {
    const button = put(root, 50, 50, 40, 20, "#ff0000");
    let got = null;

    button.addEventListener("mousedown", (ev) => { got = [ev.layerX, ev.layerY, ev.x, ev.y]; });
    button.scale = 2;
    button.rotation = 90;
    await frame(); await frame();
    /* Its middle is at 70, 60 : 20 lower is 10 to the right in it, 10 to the left is 5 lower */
    window.touch("start", 1, 60, 80);
    await frame(); await frame(); await frame();
    window.touch("end", 1, 60, 80);
    Assert.equal(JSON.stringify(got), JSON.stringify([30, 15, 60, 80]), "from its corner, before its transform");
});

test("animated", async (root) => {
    const canvas = put(root, 10, 10, 20, 20, "#ff0000");
    const move = Animate(150, Animate.ease.linear, () => {
        canvas.translateX += 100;
        canvas.scale = 2;
        canvas.rotation = 360;
    });

    Assert.equal(canvas.translateX, 100, "its end, at once");
    Assert.equal(canvas.scaleY, 2, "both");
    Assert.equal(await move.finished, true, "finished");

    const at = await readScreen();

    assertColor(at(102, 12), RED, "at its end");
    assertColor(at(138, 38), RED, "at its end, twice its size");
    assertColor(at(20, 20), WHITE, "nothing is left at its start");
    canvas.originX = 1.2;
    Assert.equal(canvas.originX, 1.2, "read as it was given");
    canvas.originX = 0.5;
    canvas.translateX = NaN;
    canvas.translateY = "a";
    canvas.scaleX = Infinity;
    Assert.equal([canvas.translateX, canvas.translateY, canvas.scaleX].join(), "100,0,2", "what isn't a number changes nothing");
});

test("is drawn at its size, not stretched", async (root) => {
    /* Many paths : a record that is kept as an image when it doesn't change */
    const canvas = put(root, 100, 100, 20, 20), ctx = canvas.getContext("2d", { record: true });

    for (let i = 0; i < 400; i++) {
        ctx.beginPath();
        ctx.moveTo(0, 0);
        ctx.lineTo(10, 0);
        ctx.quadraticCurveTo(10, 10, 10, 20);
        ctx.lineTo(0, 20);
        ctx.fill();
    }

    await wait(300);
    canvas.scale = 8;
    await wait(300);

    const at = await readScreen();

    /* Its edge is at 110 : one point around it at most isn't black or white */
    assertColor(at(108.5, 110), BLACK, "before the edge", 8);
    assertColor(at(111, 110), WHITE, "after the edge", 8);
});

test("of what draws out of its canvas", async (root) => {
    const canvas = put(root, 100, 100, 40, 40), ctx = canvas.getContext("2d", { record: true });

    ctx.fillStyle = "#ff0000";
    ctx.fillRect(-50, -50, 200, 200);
    canvas.rotation = 45;

    /* At the first frames, and once it's known */
    for (let i = 0; i < 2; i++) {
        const at = await readScreen();

        assertColor(at(120, 120), RED, "its middle");
        assertColor(at(120, 95), RED, "its corner, at the top");
        assertColor(at(101, 101), WHITE, "where its corner was");
        assertColor(at(120, 80), WHITE, "out of it");
        canvas.translateY = 0.25;
    }
});

test("with an effect behind it, and a shader", async (root) => {
    put(root, 0, 0, 100, 200, "#000000");

    const glass = put(root, 60, 40, 80, 20);

    /* A half turn : what is behind it doesn't turn */
    glass.backgroundEffect = new BackgroundEffect({ filter: "invert(1)" });
    glass.rotation = 90;

    const shader = put(root, 200, 40, 80, 20, "#ff0000", "surface");

    shader.getContext("2d").attachFragmentShader(
        "precision mediump float; void main() { gl_FragColor = n_TexCoord.x < 0.5 ? vec4(0.0, 0.0, 1.0, 1.0) : vec4(0.0, 1.0, 0.0, 1.0); }");
    shader.rotation = 90;

    let at = await readScreen();

    assertColor(at(95, 15), WHITE, "inverted black");
    assertColor(at(105, 85), BLACK, "inverted white");
    assertColor(at(65, 50), BLACK, "where it was");
    assertColor(at(240, 15), BLUE, "a shader, the left is at the top");
    assertColor(at(240, 85), GREEN, "a shader, the right is at the bottom");
    assertColor(at(205, 50), WHITE, "a shader, where it was");
    glass.rotation = 180;
    glass.translateX = 5;
    at = await readScreen();
    assertColor(at(95, 15), BLACK, "gone");
    assertColor(at(75, 50), WHITE, "a half turn : the left stays the left");
    assertColor(at(130, 50), BLACK, "a half turn : the right too");
});

})();
