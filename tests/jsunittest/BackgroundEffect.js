/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// What is drawn behind a canvas : canvas.backgroundEffect and the "effect" of a BoxStyle. Pixels are read on the window.

(function() {

const WHITE = [255, 255, 255, 255], BLACK = [0, 0, 0, 255], GRAY = [128, 128, 128, 255];
const RED = [255, 0, 0, 255], GREEN = [0, 255, 0, 255], CYAN = [0, 255, 255, 255];

function assertColor(actual, expected, msg, near = 3) {
    for (let i = 0; i < 4; i++) {
        Assert(Math.abs(actual[i] - expected[i]) <= near, `${msg} : expected ${expected} but got ${actual}`);
    }
}

const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));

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

function place(parent, x, y, width, height, style) {
    const canvas = new Canvas();

    canvas.setLayout({ position: "absolute", left: x, top: y, width, height });
    parent.add(canvas);

    if (style !== undefined) {
        canvas.setBox(new BoxStyle(style));
    }

    return canvas;
}

/* A test on a window that is white at the left of 200, black at its right */
function test(name, fn) {
    Tests.registerAsync(name, (next) => {
        const current = Tests.currentTest;
        const root = new Canvas();

        root.setLayout({ position: "absolute", left: 0, top: 0, width: 400, height: 300 });
        root.setBox(new BoxStyle({ background: "#ffffff" }));
        document.canvas.add(root);
        root.dark = place(root, 200, 0, 200, 300, { background: "#000000" });

        fn(root).then(() => {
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

function throws(options, message) {
    let error = null;

    try {
        new BackgroundEffect(options);
    } catch (e) {
        error = e;
    }

    Assert(error !== null && error.message.includes(message), `${JSON.stringify(options)} : ${error && error.message}`);
}

/* The middle of the glass is flat, its rim brings what is further in ; the edge is lit */
test("BackgroundEffect liquid-glass", async (root) => {
    const glass = place(root, 120, 50, 120, 120);

    glass.getContext("2d");
    glass.backgroundEffect = new BackgroundEffect({ filter: "liquid-glass(depth 96px, shine 0, dispersion 0)", radius: 60 });

    /* The window is black from 200 on, the glass goes from 120 to 240 */
    let at = await readScreen();

    assertColor(at(175, 110), WHITE, "the middle");
    assertColor(at(206, 110), BLACK, "the middle, past the line");
    assertColor(at(237, 110), WHITE, "the rim, bent");
    assertColor(at(236, 54), BLACK, "out of its corners");
    assertColor(at(260, 110), BLACK, "next to it");

    /* No depth, no light : what is there */
    glass.backgroundEffect.setUniform("depth", 0);
    at = await readScreen();
    assertColor(at(237, 110), BLACK, "without depth");
    assertColor(at(140, 110), WHITE, "without depth, at the left");

    glass.backgroundEffect.setUniform("shine", 1);
    at = await readScreen();
    Assert(at(220, 110)[0] > 5, "the light");
    assertColor(at(260, 110), BLACK, "no light next to it");

    /* After the filters, wherever it's written */
    glass.backgroundEffect = new BackgroundEffect({ filter: "Liquid-Glass(depth 0px, shine 0%) invert()", radius: 0 });
    at = await readScreen();
    assertColor(at(180, 110), BLACK, "inverted");
    assertColor(at(220, 110), WHITE, "inverted, at the right");
});

Tests.register("BackgroundEffect liquid-glass, its parameters", () => {
    const fails = (filter, more) => {
        try {
            new BackgroundEffect({ filter, ...more });
        } catch (error) {
            return true;
        }

        return false;
    };

    for (const filter of ["liquid-glass()", "blur(2px) liquid-glass( depth 10px , bevel 0 )", "liquid-glass(shine 50%) saturate(2)"]) {
        Assert(!fails(filter), filter);
    }

    for (const filter of ["liquid-glass", "liquid-glass(10px)", "liquid-glass(depth 10)", "liquid-glass(depth -1px)", "liquid-glass(shine 1px)",
                          "liquid-glass(width 1px)", "liquid-glass(depth 1px,)", "liquid-glass(depth 1px bevel 1px)", "liquid-glass(depth 10%)",
                          "liquid-glass(depth 1px", "frozen-glass()"]) {
        Assert(fails(filter), filter);
    }

    Assert(fails("liquid-glass()", { shader: "half4 main(float2 at) { return half4(1); }" }), "two shaders");
    Assert(fails("liquid-glass()", { uniforms: { corner: 1 } }), "what nidium gives");
    Assert(!fails("liquid-glass()", { uniforms: { depth: 20 } }), "a uniform");
});

Tests.register("BackgroundEffect options", () => {
    throws(undefined, "an object is expected");
    throws({ filter: "blur(2em)" }, "not a filter");
    throws({ filter: "drop-shadow(1px 1px red)" }, "not a filter");
    throws({ filter: "" }, "not a filter");
    throws({ shader: "half4 main(float2 at) {\n  return nope;\n}" }, "error: 2:");
    throws({ shader: "half4 main(float2 at) { return half4(0); }", uniforms: { a: 1 } }, "no uniform a");
    throws({ shader: "uniform float2 a; half4 main(float2 at) { return half4(a.x); }", uniforms: { a: [1, 2, 3] } }, "2 number");
    throws({ shader: "uniform shader other; half4 main(float2 at) { return other.eval(at); }" }, "backdrop");

    for (const filter of ["none", "blur(0)", "blur()", "BLUR(4px)  contrast(50%)", "hue-rotate(0.5turn) sepia(1) opacity(.5)"]) {
        new BackgroundEffect({ filter });
    }

    const canvas = new Canvas(), effect = new BackgroundEffect({ blur: 2 });

    Assert.equal(canvas.backgroundEffect, null);
    canvas.backgroundEffect = effect;
    Assert.equal(canvas.backgroundEffect, effect);
    canvas.backgroundEffect = null;
    Assert.equal(canvas.backgroundEffect, null);

    let refused = false;

    try { canvas.backgroundEffect = { blur: 2 }; } catch { refused = true; }

    Assert(refused, "something else isn't one");

    refused = false;

    try { effect.setUniform("nope", 1); } catch { refused = true; }

    Assert(refused, "a uniform it doesn't have");
});

test("BackgroundEffect filters", async (root) => {
    /* Canvases without context */
    place(root, 150, 10, 100, 60).backgroundEffect = new BackgroundEffect({ blur: 20 });
    place(root, 150, 80, 100, 60).backgroundEffect = new BackgroundEffect({ filter: "invert(100%)", radius: 20 });
    place(root, 150, 150, 100, 60, { radius: "50%", effect: new BackgroundEffect({ filter: "invert(1)" }) });
    place(root, 10, 220, 60, 60, { background: "#ff0000" });
    place(root, 10, 220, 60, 60).backgroundEffect = new BackgroundEffect({ filter: "hue-rotate(180deg) brightness(0)" });

    /* Around it */
    const around = place(root, 100, 235, 20, 10);

    around.backgroundEffect = new BackgroundEffect({
        spread: 15, shader: "half4 main(float2 at) { return at.x < 0 ? half4(1, 0, 0, 1) : at.x < resolution.x ? half4(0, 1, 0, 1) : half4(0, 0, 0, 1); }"
    });

    const at = await readScreen();

    assertColor(at(90, 240), RED, "before the canvas, around it");
    assertColor(at(110, 225), GREEN, "over it");
    assertColor(at(130, 255), BLACK, "after it");
    assertColor(at(83, 240), WHITE, "farther");

    const left = at(152, 40)[0], middle = at(200, 40)[0], right = at(248, 40)[0];

    Assert(left > middle + 60 && middle > right + 60, `a blur : ${left}, ${middle}, ${right}`);
    assertColor(at(200, 40), GRAY, "the middle of a blur", 8);
    assertColor(at(149, 40), WHITE, "before it");
    assertColor(at(251, 40), BLACK, "after it");
    assertColor(at(180, 110), BLACK, "inverted white");
    assertColor(at(220, 110), WHITE, "inverted black");
    assertColor(at(152, 82), WHITE, "its round corner");
    assertColor(at(180, 180), BLACK, "behind a box");
    assertColor(at(153, 153), WHITE, "in the corners of the box");
    assertColor(at(40, 250), BLACK, "two functions");
});

test("BackgroundEffect shaders", async (root) => {
    const flat = new BackgroundEffect({
        shader: "uniform half4 color; uniform int2 on; half4 main(float2 at) { return on.y == 1 && at.x < resolution.x / 2 ? color : half4(0, 0, 0, 0); }",
        uniforms: { color: "#00ff00", on: [0, 1] }
    });
    const moved = new BackgroundEffect({ shader: "half4 main(float2 at) { return backdrop.eval(at + float2(50, 0)); }" });

    place(root, 10, 10, 100, 60).backgroundEffect = flat;
    place(root, 120, 80, 60, 60).backgroundEffect = moved;
    /* Over what is blurred, for a shader that doesn't read it */
    place(root, 10, 150, 100, 60).backgroundEffect = new BackgroundEffect({
        filter: "invert(1)", shader: "half4 main(float2 at) { return at.y < 30 ? half4(1, 0, 0, 1) : half4(0); }"
    });

    let at = await readScreen();

    assertColor(at(30, 40), GREEN, "a shader");
    assertColor(at(90, 40), WHITE, "where it's transparent");
    assertColor(at(125, 110), WHITE, "read elsewhere");
    assertColor(at(60, 160), RED, "over the filter");
    assertColor(at(60, 200), BLACK, "the filter");

    flat.setUniform("color", [1, 0, 0, 1]);
    at = await readScreen();
    assertColor(at(30, 40), RED, "another uniform");
});

test("BackgroundEffect follows what is under, and only that", async (root) => {
    const glass = place(root, 150, 50, 100, 100), over = place(root, 160, 60, 20, 20, { background: "#ff0000" });
    const count = () => document.getFrameStats().backdrops;

    glass.backgroundEffect = new BackgroundEffect({ filter: "blur(6px) invert(1)" });

    let at = await readScreen();

    assertColor(at(160, 120), BLACK, "white inverted");

    /* Drawn over it, then next to it : what it kept is used */
    let before = count();

    for (let i = 0; i < 10; i++) {
        over.setLayoutLength(3, 160 + i);
        await frame();
    }

    over.setLayoutLength(3, 20);
    await readScreen();
    Assert.equal(count() - before, 0, "nothing changed under it");

    /* Under it, through a part of it only */
    const under = new Canvas();

    under.setLayout({ position: "absolute", left: 140, top: 110, width: 30, height: 30 });
    under.setBox(new BoxStyle({ background: "#ff0000" }));
    root.insertBefore(under, glass);
    before = count();
    at = await readScreen();
    Assert(count() > before, "made again");
    assertColor(at(152, 125), CYAN, "what came under it", 40);
    assertColor(at(145, 125), RED, "out of it");

    under.removeFromParent();
    at = await readScreen();
    assertColor(at(152, 125), BLACK, "and went");
});

test("BackgroundEffect over another one, clipped, translucent", async (root) => {
    const clip = place(root, 150, 10, 60, 60);
    const invert = { filter: "invert(1)" };

    clip.overflow = false;
    place(clip, 0, 0, 100, 60).backgroundEffect = new BackgroundEffect(invert);
    place(root, 10, 100, 100, 60).backgroundEffect = new BackgroundEffect(invert);
    place(root, 60, 100, 100, 60).backgroundEffect = new BackgroundEffect(invert);

    const half = place(root, 10, 200, 100, 60);

    half.backgroundEffect = new BackgroundEffect(invert);
    half.opacity = 0.5;

    let at = await readScreen();

    assertColor(at(205, 40), WHITE, "in the clip");
    assertColor(at(220, 40), BLACK, "out of it");
    assertColor(at(30, 130), BLACK, "once");
    assertColor(at(80, 130), WHITE, "twice");
    assertColor(at(140, 130), BLACK, "the second one");
    assertColor(at(60, 230), GRAY, "half of it", 4);

    half.backgroundEffect = null;
    at = await readScreen();
    assertColor(at(60, 230), WHITE, "removed");
});

/* Where an effect reads is looked for in blocks of the list of the canvases (Context::frame()) : here in the middle of the fifth one */
test("BackgroundEffect after hundreds of canvases", async (root) => {
    const tiles = [];

    for (let i = 0; i < 300; i++) {
        tiles.push(place(root, (i % 20) * 10, Math.floor(i / 20) * 10, 10, 10, { background: "#ffffff" }));
    }

    const glass = place(root, 100, 100, 40, 40);
    const count = () => document.getFrameStats().backdrops;

    glass.backgroundEffect = new BackgroundEffect({ filter: "invert(1)" });

    let at = await readScreen();

    assertColor(at(115, 115), BLACK, "white inverted");

    for (const [index, under, message] of [[0, false, "the first tile, elsewhere"], [299, false, "the last one, elsewhere"],
                                           [10 * 20 + 11, true, "a tile under it"], [13 * 20 + 13, true, "the last one under it"]]) {
        const before = count();

        tiles[index].setBox(new BoxStyle({ background: "#ff0000" }));
        at = await readScreen();
        Assert.equal(count() > before, under, message);
    }

    assertColor(at(115, 105), CYAN, "what it shows of one");
    assertColor(at(135, 135), CYAN, "and of the other");
    assertColor(at(5, 5), RED, "out of it");
});

/* A frame doesn't go through the canvases when nothing told it of a change (Context::isAtRest()) */
test("A window at rest shows what changes", async (root) => {
    const under = place(root, 60, 200, 40, 40, { background: "#ff0000" });
    const box = place(root, 10, 10, 40, 40, { background: "#ff0000" }), drawn = place(root, 60, 10, 40, 40);
    const scrolled = place(root, 110, 10, 40, 40);
    const gl = place(root, 10, 60, 40, 40), behind = place(root, 60, 60, 40, 40), hidden = place(root, 110, 60, 40, 40, { background: "#ff0000" });
    const ctx = drawn.getContext("2d"), webgl = gl.getContext("webgl");
    const effect = new BackgroundEffect({ shader: "uniform float4 color; half4 main(float2 at) { return half4(color); }", uniforms: { color: [1, 0, 0, 1] } });
    const fill = (color) => { ctx.fillStyle = color; ctx.fillRect(0, 0, 40, 40); };
    const clear = (...color) => { webgl.clearColor(...color); webgl.clear(webgl.COLOR_BUFFER_BIT); };

    /* What it scrolls is higher than it is */
    place(scrolled, 0, 0, 40, 20, { background: "#ff0000" });
    place(scrolled, 0, 20, 40, 100, { background: "#00ff00" });
    scrolled.overflow = false;
    behind.backgroundEffect = effect;
    hidden.hide();
    /* (they have their size) */
    await frame();
    await frame();
    fill("#ff0000");
    clear(1, 0, 0, 1);

    const steps = [
        ["what a script draws", () => fill("#00ff00"), [80, 30], RED, GREEN],
        ["WebGL", () => clear(0, 1, 0, 1), [30, 80], RED, GREEN],
        ["a uniform", () => effect.setUniform("color", [0, 1, 0, 1]), [80, 80], RED, GREEN],
        ["another box", () => box.setBox(new BoxStyle({ background: "#00ff00" })), [30, 30], RED, GREEN],
        ["scrolled", () => { scrolled.scrollTop = 20; }, [120, 15], RED, GREEN],
        ["shown", () => hidden.show(), [130, 80], WHITE, RED],
        ["the opacity", () => { hidden.opacity = 0; }, [130, 80], RED, WHITE],
        ["a transform", () => { box.translateY = 150; }, [30, 180], WHITE, GREEN],
        ["the layout", () => drawn.setLayoutLength(0, 200), [80, 220], RED, GREEN],
        ["the order", () => under.bringToFront(), [80, 220], GREEN, RED],
        ["removed", () => gl.removeFromParent(), [30, 80], GREEN, WHITE]
    ];

    for (const [message, change, [x, y], before, after] of steps) {
        let at = await readScreen();

        assertColor(at(x, y), before, `${message}, before`);
        change();
        at = await readScreen();
        assertColor(at(x, y), after, message);
    }
});

/* What takes several frames is finished, and then nothing goes on */
test("A window that comes to rest finishes what it started", async (root) => {
    const holder = place(root, 0, 0, 400, 300), before = window.cacheUsage;
    const images = () => window.cacheUsage - before;
    /* 30 shadows that are kept as images, of 400 by 400 pixels at least */
    const side = 400 / window.devicePixelRatio, size = 30 * 400 * 400 * 4;

    for (let i = 0; i < 30; i++) {
        place(holder, (i % 10) * 10, Math.floor(i / 10) * 20, side, side, { background: "#ffffff", shadows: [{ color: "#000000", blur: 8, y: 2 }] });
    }

    await wait(300);
    Assert(images() > size * .9, `the images of the shadows are made at rest : ${images()} of ${size}`);

    holder.hide();
    await wait(300);

    /* With OpenGL, Skia keeps the textures it's given back for the next ones : only what is held stays over a lower budget */
    const limit = window.cacheBudget;

    window.cacheBudget = 8 * 1024 * 1024;
    await frame();
    window.cacheBudget = limit;
    Assert(images() < size / 2, `and given back once they are hidden : ${images()} of ${size}`);

    const { frames, walked } = document.getFrameStats();

    for (let i = 0; i < 20; i++) {
        await frame();
    }

    const after = document.getFrameStats();

    Assert(after.frames - frames >= 19, "frames go on");

    /* (it goes through them at each frame, to compare) */
    if (!(await import("node:process")).default.env.NIDIUM_VERIFY_REDRAW) {
        Assert(after.walked - walked <= 1, `nothing goes through the canvases anymore : ${after.walked - walked}`);
    }
});

})();
