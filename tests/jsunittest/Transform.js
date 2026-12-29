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
    button.scale = 1;
    button.rotation = 0;

    /* pointerEvents : the mouse is for what is under it, and under what it has unless it says "auto" */
    Assert.equal(button.pointerEvents, "auto", "by default");
    button.pointerEvents = "none";
    Assert.equal(inner.pointerEvents, "none", "as its parent");
    Assert.equal(await press(85, 60), "root", "through it");
    Assert.equal(await press(65, 60), "root", "through what it has");
    inner.pointerEvents = "auto";
    Assert.equal(await press(65, 60), "inner", "but for one that says auto");
    inner.pointerEvents = null;
    Assert.equal(inner.pointerEvents, "none", "as its parent again");
    button.pointerEvents = "nothing";
    Assert.equal(button.pointerEvents, "none", "a value that isn't one changes nothing");
    button.pointerEvents = "auto";
    Assert.equal(await press(65, 60), "inner", "back");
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

// {{{ With everything else a canvas can be, have, or be in
/* Red on the left, green on the right (blue at the top left corner of a WebGL one) */
function halves(canvas, ctx, width, height) {
    ctx.fillStyle = "#ff0000";
    ctx.fillRect(0, 0, width / 2, height);
    ctx.fillStyle = "#00ff00";
    ctx.fillRect(width / 2, 0, width / 2, height);
}

function glHalves(gl, width, height) {
    gl.enable(gl.SCISSOR_TEST);

    for (const [x, color] of [[0, [1, 0, 0, 1]], [width / 2, [0, 1, 0, 1]]]) {
        gl.scissor(x, 0, width / 2, height);
        gl.clearColor(...color);
        gl.clear(gl.COLOR_BUFFER_BIT);
    }

    gl.disable(gl.SCISSOR_TEST);
}

test("of a WebGL canvas, in what clips it", async (root) => {
    const make = (parent, left, top) => {
        const canvas = put(parent, left, top, 80, 20), gl = canvas.getContext("webgl", { preserveDrawingBuffer: true });

        glHalves(gl, 80 * RATIO, 20 * RATIO);

        return canvas;
    };
    const turned = make(root, 10, 50), view = put(root, 150, 20, 60, 60), clipped = make(view, -10, 20),
          faded = make(root, 250, 20);

    turned.rotation = 90;
    view.overflow = false;
    view.scale = 2;
    faded.opacity = 0.5;
    faded.translateY = 50;

    let at = await readScreen();

    assertColor(at(50, 25), RED, "turned, its left is at the top");
    assertColor(at(50, 95), GREEN, "turned, its right is at the bottom");
    assertColor(at(15, 60), WHITE, "turned, where it was");
    /* The view is from 120 to 240 and -10 to 110, its content from 30 to 70 */
    assertColor(at(125, 50), RED, "in a view that is larger");
    assertColor(at(235, 50), GREEN, "in a view that is larger");
    assertColor(at(245, 50), WHITE, "out of the view");
    assertColor(at(180, 75), WHITE, "under it");
    assertColor(at(260, 80), [255, 127, 127, 255], "translucent", 4);
    assertColor(at(260, 30), WHITE, "where the translucent one was");
    turned.rotation = 0;
    at = await readScreen();
    assertColor(at(15, 60), RED, "turned back");
    assertColor(at(50, 25), WHITE, "nothing is left of it turned");
});

if (__nidium__.gpu) {
    test("of a WebGPU canvas", async (root) => {
        const canvas = put(root, 10, 50, 80, 20), context = canvas.getContext("webgpu");
        const device = await (await __nidium__.gpu.requestAdapter()).requestDevice(), encoder = device.createCommandEncoder();

        context.configure({ device, format: __nidium__.gpu.getPreferredCanvasFormat() });
        encoder.beginRenderPass({ colorAttachments: [{ view: context.getCurrentTexture().createView(), loadOp: "clear",
                                                       storeOp: "store", clearValue: { r: 1, g: 0, b: 0, a: 1 } }] }).end();
        device.queue.submit([encoder.finish()]);
        canvas.rotation = 90;

        const at = await readScreen();

        assertColor(at(50, 25), RED, "its top");
        assertColor(at(50, 95), RED, "its bottom");
        assertColor(at(15, 60), WHITE, "where it was");
    });
}

test("of a surface with its own size, and with a coating", async (root) => {
    const canvas = put(root, 20, 50, 80, 20);

    canvas.setSurfaceSize(8, 2);
    halves(canvas, canvas.getContext("2d"), 8, 2);
    canvas.rotation = 90;

    /* What is drawn around the canvas follows it */
    const coated = put(root, 200, 50, 80, 20), ctx = coated.getContext("2d", { record: true });

    coated.coating = 10;
    ctx.fillStyle = "#ff0000";
    ctx.fillRect(0, 0, 80, 20);
    ctx.fillStyle = "#0000ff";
    ctx.fillRect(-10, 0, 10, 20);
    coated.rotation = 90;

    const at = await readScreen();

    assertColor(at(60, 25), RED, "stretched, its left");
    assertColor(at(60, 95), GREEN, "stretched, its right");
    assertColor(at(25, 60), WHITE, "stretched, where it was");
    assertColor(at(240, 15), BLUE, "around it, on its left");
    assertColor(at(240, 25), RED, "the canvas");
    assertColor(at(240, 105), WHITE, "nothing on its right");
});

test("of what scrolls, and in it", async (root) => {
    const view = put(root, 50, 50, 100, 100, "#0000ff");
    const tile = put(view, 0, 0, 100, 100, "#ff0000"), next = put(view, 0, 100, 100, 100, "#00ff00");

    view.overflow = false;
    view.scrollable = true;
    view.rotation = 180;
    await readScreen();
    view.scrollTop = 50;

    let at = await readScreen();

    /* Upside down : what comes from the bottom comes from the top */
    assertColor(at(100, 60), GREEN, "scrolled");
    assertColor(at(100, 140), RED, "scrolled");
    assertColor(at(100, 45), WHITE, "out of it");
    view.rotation = 0;
    next.translateX = 50;
    at = await readScreen();
    assertColor(at(70, 140), BLUE, "one of its canvases moved");
    assertColor(at(140, 140), GREEN, "one of its canvases moved");
    assertColor(at(155, 140), WHITE, "and clipped");
    next.translateX = 0;
    view.rotation = 180;
    await frame(); await frame();

    const before = view.scrollTop;

    window.scrollWheel(100, 60, 0, -20);
    await frame(); await frame(); await frame();
    Assert(view.scrollTop !== before, "the wheel finds it");
});

test("an effect in what is turned, and over it", async (root) => {
    put(root, 0, 0, 200, 100, "#000000");

    const group = put(root, 50, 50, 100, 100), glass = put(group, 0, 0, 100, 50);

    glass.backgroundEffect = new BackgroundEffect({ filter: "invert(1)" });
    /* Its glass is on the right : from 100 to 150, half over the black */
    group.rotation = 90;

    let at = await readScreen();

    assertColor(at(125, 75), WHITE, "inverted black");
    assertColor(at(125, 125), BLACK, "inverted white");
    assertColor(at(75, 75), BLACK, "next to it");

    /* What moves under it with a transform only */
    const under = put(root, 300, 200, 20, 20, "#ff0000");

    root.insertBefore(under, group);
    await readScreen();
    under.translateX = -185;
    under.translateY = -85;
    at = await readScreen();
    assertColor(at(125, 125), [0, 255, 255, 255], "what came under it");
    under.scale = 0;
    at = await readScreen();
    assertColor(at(125, 125), BLACK, "and went");
});

test("while the canvas changes", async (root) => {
    const canvas = put(root, 100, 100, 40, 40, "#ff0000"), other = put(root, 100, 100, 40, 40, "#0000ff");

    canvas.scale = 2;
    canvas.setLayout({ position: "absolute", left: 100, top: 100, width: 80, height: 40 });

    let at = await readScreen();

    /* From its new middle, 140 */
    assertColor(at(65, 120), RED, "a new size");
    assertColor(at(215, 120), RED, "a new size");
    assertColor(at(225, 120), WHITE, "a new size");
    assertColor(at(120, 120), BLUE, "the order is the same");
    canvas.bringToFront();
    at = await readScreen();
    assertColor(at(120, 120), RED, "in front");
    canvas.hide();
    at = await readScreen();
    assertColor(at(65, 120), WHITE, "hidden");
    canvas.show();
    canvas.removeFromParent();
    other.add(canvas);
    other.translateX = 100;
    at = await readScreen();
    /* 100 from its new parent, 100 with it */
    assertColor(at(270, 220), RED, "in another one that is moved");
    assertColor(at(110, 110), WHITE, "nothing is left");
    Assert.equal(canvas.scaleX, 2, "it keeps it");
});

test("dragged, and a window without a title bar", async (root) => {
    const canvas = put(root, 50, 50, 40, 40, "#ff0000"), got = [];

    for (const type of ["dragstart", "drag", "dragend"]) {
        canvas.addEventListener(type, (ev) => got.push(`${type} ${ev.layerX} ${ev.layerY}`));
    }

    canvas.windowDrag = true;
    canvas.scale = 2;
    canvas.translateX = 100;
    await readScreen();
    Assert.equal(window.dragsWindowAt(200, 40), true, "the window is dragged from where it shows");
    Assert.equal(window.dragsWindowAt(60, 60), false, "not from where it was");
    window.touch("start", 1, 170, 70);
    await frame(); await frame();
    window.touch("move", 1, 180, 80);
    await frame(); await frame();
    window.touch("end", 1, 180, 80);
    await frame(); await frame();
    /* 10 points of the window are 5 of its own */
    Assert.equal(got.join(), "dragstart 25 25,dragend 25 25", "in the canvas");
});
// }}}

/* The size of the window set by a "paint" listener asks for a frame while the canvases are gone through : not in the middle */
test("a frame that is asked during another", async (root) => {
    const other = put(root, 0, 200, 40, 40, "#ff0000"), holder = put(root, 100, 100, 200, 100);
    const painted = new Canvas(50, 50), ctx = painted.getContext("2d");
    let frames = -1;

    painted.position = "relative";
    painted.setLayout({ position: "absolute", left: 0, top: 0, width: 50, height: 50 });
    holder.add(painted);
    holder.translateX = 50;
    painted.addEventListener("paint", () => {
        const before = document.getFrameStats().frames;

        ctx.fillStyle = "#0000ff";
        ctx.fillRect(0, 0, 50, 50);

        if (frames === -1 && other.translateX > 0) {
            window.innerWidth = window.innerWidth;
            frames = document.getFrameStats().frames - before;
        }
    });
    await readScreen();
    other.translateX = 200;
    painted.requestPaint();
    await frame();

    /* Of the frame of the listener, then of the one that follows */
    for (let i = 0; i < 2; i++) {
        await frame();

        const screen = document.getScreenData();
        const at = (125 * window.devicePixelRatio * screen.width + 175 * window.devicePixelRatio) * 4;

        assertColor(Array.from(screen.data.slice(at, at + 4)), [0, 0, 255, 255], `the canvas is in its place, frame ${i}`);
    }

    Assert.equal(frames, 0, "no frame in the listener");

    const at = await readScreen();

    assertColor(at(220, 220), [255, 0, 0, 255], "the other one moved");
});

})();
