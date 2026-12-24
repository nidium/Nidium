/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Animate() : the easings, the canvases (whose values are native) and the objects of the application

(function() {

function near(actual, expected, msg, by = 0.001) {
    Assert(Math.abs(actual - expected) <= by, `${msg} : expected ${expected} but got ${actual}`);
}

const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));

function test(name, fn, timeout = 5000) {
    Tests.registerAsync("Animate " + name, async (next) => {
        const root = new Canvas(200, 200);

        root.position = "absolute";
        document.canvas.add(root);

        try {
            await fn(root);
        } finally {
            root.removeFromParent();
        }

        next();
    }, timeout);
}

function box(root, left = 0) {
    const canvas = new Canvas(10, 10);

    canvas.position = "absolute";
    canvas.left = left;
    canvas.top = 0;
    root.add(canvas);

    return canvas;
}

/* What shows : where the layout of the last frame put it */
const shown = (canvas) => canvas.layoutLeft;

test("easings", async () => {
    const { ease } = Animate;

    for (const name in ease) {
        near(ease[name](0), 0, `${name} at 0`);
        near(ease[name](1), 1, `${name} at 1`);
    }

    near(ease.inQuad(0.5), 0.25, "inQuad");
    near(ease.outCubic(0.5), 0.875, "outCubic");
    near(ease.inOutQuart(0.25), 0.03125, "inOutQuart");
    near(ease.inOutSine(0.5), 0.5, "inOutSine");
    near(ease.outBounce(0.5), 0.765625, "outBounce");
    Assert(ease.outBack(0.7) > 1, "outBack goes past its end");
    Assert(ease.outElastic(0.1) > 1, "outElastic goes past its end");
    /* The values of the browsers for ease-in-out, and ease */
    near(ease.inOut(0.25), 0.1292, "inOut");
    near(Animate.bezier(0.25, 0.1, 0.25, 1)(0.5), 0.8024, "ease of CSS");
    near(Animate.steps(4)(0.6), 0.5, "steps");
    near(Animate.steps(4, true)(0.6), 0.75, "steps, at the start");
    Assert(Animate.spring({ stiffness: 200, damping: 5 })(0.1) > 1, "a spring goes past its end");
    near(Animate.spring({ stiffness: 100, damping: 20 })(1), 1, "a critical spring");
    near(Animate.spring({ stiffness: 100, damping: 60 })(1), 1, "a spring with a lot of damping");

    for (const wrong of [() => Animate.bezier(2, 0, 0, 1), () => Animate.steps(0), () => Animate.spring({ stiffness: 0 })]) {
        Assert.throws(wrong, "what isn't an easing");
    }
});

test("a canvas", async (root) => {
    const canvas = box(root, 10);

    await frame(); await frame();

    const move = Animate(200, Animate.ease.linear, () => {
        canvas.left += 100;
        Assert.equal(canvas.left, 110, "read in the block");
        canvas.left += 50;
        canvas.opacity = 0;
        canvas.width = 30;
        canvas.cursor = "pointer";
    });

    Assert.equal(canvas.left, 160, "its end, at once");
    Assert.equal(canvas.opacity, 0, "its end, at once");
    Assert.equal(canvas.cursor, "pointer", "what isn't animated is set");
    Assert.equal(move.playing, true, "playing");

    const seen = [];

    while (move.playing) {
        await frame();
        seen.push(shown(canvas));
    }

    Assert.equal(await move.finished, true, "finished");
    await frame();
    near(shown(canvas), 160, "at its end");
    Assert.equal(canvas.left, 160, "at its end");
    Assert.equal(canvas.width, 30, "at its end");
    Assert(seen.some((x) => x > 20 && x < 150), `in between : ${seen}`);
    Assert(seen.every((x, i) => i === 0 || x >= seen[i - 1]), `it only goes forward : ${seen}`);
});

test("what is set takes over", async (root) => {
    const canvas = box(root);
    const move = Animate(1000, () => { canvas.left = 100; });

    await frame(); await frame();
    canvas.left = 7;
    Assert.equal(canvas.left, 7, "set outside of a block");
    Assert.equal(await move.finished, false, "nothing is left to it");
    await frame(); await frame();
    near(shown(canvas), 7, "it stays there");
});

test("an animation takes over another, from what shows", async (root) => {
    const canvas = box(root);
    const first = Animate(200, Animate.ease.linear, () => { canvas.left = 100; });

    while (shown(canvas) < 30) {
        await frame();
    }

    const at = shown(canvas), second = Animate(200, Animate.ease.linear, () => { canvas.left = 0; });

    await frame(); await frame();
    Assert(Math.abs(shown(canvas) - at) < 30, `from ${at}, not from 100 : ${shown(canvas)}`);
    Assert.equal(await first.finished, false, "the first one has nothing left");
    Assert.equal(await second.finished, true, "the second one");
    Assert.equal(canvas.left, 0, "the last one wins");
});

test("a spring keeps the speed of what it takes over", async (root) => {
    const canvas = box(root), object = { x: 0 };

    Animate(400, Animate.ease.linear, (o) => { canvas.left = 200; o.x = 200; }, object);

    while (shown(canvas) < 60) {
        await frame();
    }

    let most = 0, mostOfObject = 0;
    const from = shown(canvas), spring = Animate.spring({ stiffness: 100, damping: 20 });
    /* Back to where it is : only its speed moves it */
    const back = Animate(spring, (o) => { canvas.left = from - 1; o.x = from - 1; }, object);

    while (back.playing) {
        await frame();
        most = Math.max(most, shown(canvas));
        mostOfObject = Math.max(mostOfObject, object.x);
    }

    Assert(most > from + 8, `carried past ${from} : ${most}`);
    Assert(mostOfObject > from + 8, `an object too, past ${from} : ${mostOfObject}`);
    near(object.x, from - 1, "the object, at its end");
});

test("stop, finish, pause", async (root) => {
    const canvas = box(root);
    let move = Animate(300, Animate.ease.linear, () => { canvas.left = 100; });

    while (shown(canvas) < 20) {
        await frame();
    }

    move.pause();
    Assert.equal(move.playing, false, "paused");
    /* What was laid out is the frame before */
    await frame();

    const at = shown(canvas);

    await frame(); await frame(); await frame();
    near(shown(canvas), at, "it waits");
    move.resume();
    await frame(); await frame(); await frame();
    Assert(shown(canvas) > at && shown(canvas) < at + 40, `it goes on from ${at} : ${shown(canvas)}`);
    move.stop();
    Assert.equal(await move.finished, false, "stopped");
    near(canvas.left, shown(canvas), "it stays where it was", 6);
    move.finish();
    Assert(canvas.left < 100, "nothing once it's over");

    move = Animate({ duration: 300, loop: true }, () => { canvas.left = 100; });
    move.finish();
    Assert.equal(canvas.left, 100, "finish(), of one without end too");
    Assert.equal(await move.finished, true, "finished");
});

test("loop and reverse", async (root) => {
    const canvas = box(root), object = { x: 0 };
    const move = Animate({ duration: 60, loop: 2, reverse: true, ease: Animate.ease.linear }, (o) => {
        canvas.left = 100;
        Assert.equal(canvas.left, 100, "in the block");
        o.x = 100;
    }, object);

    Assert.equal(canvas.left, 0, "it ends where it starts");

    const start = performance.now();
    let most = 0;

    while (move.playing) {
        await frame();
        most = Math.max(most, object.x);
    }

    const took = performance.now() - start;

    Assert(took > 200 && took < 400, `two times there and back, 240 ms : ${took}`);
    Assert(most > 50, "it went there");
    Assert.equal(object.x, 0, "and back");
    await frame();
    near(shown(canvas), 0, "and back");
    Assert.equal(await move.finished, true, "finished");
});

test("delay and speed", async (root) => {
    const canvas = box(root, 5), start = performance.now();
    const move = Animate({ duration: 200, delay: 200, speed: 2 }, () => { canvas.left = 100; });

    await frame(); await frame();
    near(shown(canvas), 5, "it waits");
    await move.finished;

    const took = performance.now() - start;

    Assert(took > 170 && took < 330, `400 ms, two times faster : ${took}`);
});

test("objects of the application", async () => {
    const player = { x: 0, width: "10px", name: "a", move(by) { this.x += by; } }, other = { x: 5 };
    const move = Animate(100, (p, o) => {
        p.width += 20;
        p.name = "b";
        p.move(40);
        [p.x, o.x] = [o.x, p.x];
    }, player, other);

    Assert.equal(player.x, 0, "they change with the frames");
    Assert.equal(player.name, "b", "what isn't a number is set");
    await move.finished;
    Assert.equal(player.x, 5, "exchanged");
    Assert.equal(other.x, 40, "exchanged");
    Assert.equal(player.width, "30px", "with its unit");
});

test("the colors of objects", async () => {
    const shape = { fill: "#ff0000", line: "rgba(0, 0, 255, 0)", short: "#0f0", name: "red" }, seen = [];
    let read;
    const move = Animate(100, Animate.ease.linear, (s) => {
        s.fill = "#00ff00";
        s.fill = "#0000ff";
        read = s.fill;
        s.line = "rgb(255 0 0 / 100%)";
        s.short = "#000000";
        s.name = "blue";
    }, shape);

    Assert.equal(read, "#0000ff", "read as it was written");
    Assert.equal(shape.fill, "#ff0000", "it changes with the frames");
    Assert.equal(shape.name, "blue", "a name isn't animated");

    while (move.playing) {
        await new Promise(requestAnimationFrame);
        seen.push(shape.fill, shape.line);
    }

    const parts = seen.filter((color) => color.startsWith("rgba")).map((color) => color.match(/[\d.]+/g).map(Number))
        .filter((color) => color[3] > 0);

    Assert(parts.length > 4, "colors in between");
    Assert(parts.every(([r, g, b, a]) => a === 1 ? g === 0 && Math.abs(r + b - 255) <= 1 : g === 0 && b === 0 && r === 255),
           `red to blue, and red that appears : ${JSON.stringify(parts)}`);
    Assert.equal(shape.fill, "#0000ff", "its end, as it was written");
    Assert.equal(shape.short, "#000000", "a short one");

    await Animate({ duration: 40, loop: 2, reverse: true }, (s) => { s.fill = "#ffffff"; }, shape).finished;
    Assert.equal(shape.fill, "#0000ff", "back where it was");

    const first = Animate(200, Animate.ease.linear, (s) => { s.fill = "#ffffff"; }, shape);

    await new Promise((done) => setTimeout(done, 60));

    const second = Animate(60, (s) => { s.fill = "#000000"; }, shape);

    Assert.equal(await first.finished, false, "another one took it");
    await second.finished;
    Assert.equal(shape.fill, "#000000", "taken over");
});

test("a value", async () => {
    const seen = [];
    const move = Animate.value(10, 20, { duration: 80, ease: (t) => t * t }, (v) => seen.push(v));

    await move.finished;
    near(seen[0], 10, "the first");
    Assert.equal(seen[seen.length - 1], 20, "the last");
    Assert(seen.length > 3, "one a frame");
});

test("one after the other, and what throws", async (root) => {
    const canvas = box(root);

    await Animate(40, () => { canvas.left = 50; }).finished;
    await Animate(40, () => { canvas.left += 50; }).finished;
    Assert.equal(canvas.left, 100, "twice");

    Assert.throws(() => Animate(100, () => { canvas.left = 5; throw new Error("no"); }), "the error of the block");
    canvas.top = 9;
    Assert.equal(canvas.left, 5, "what was set before is");
    await frame(); await frame();
    near(shown(canvas), 5, "at once");
    Assert.equal(await Animate(1000, () => {}).finished, true, "nothing to animate : over");

    for (const wrong of [() => Animate(), () => Animate(-1, () => {}), () => Animate({ loop: 0 }, () => {}),
        () => Animate({ speed: 0 }, () => {}), () => Animate({ ease: "linear" }, () => {}), () => Animate(1, () => {}, 5)]) {
        Assert.throws(wrong, "what isn't an option");
    }
});

test("a canvas that goes, a percentage, a layout", async (root) => {
    const canvas = box(root);
    let gone = box(root);
    const move = Animate(150, () => { gone.left = 100; canvas.width = "50%"; });

    /* From points to a percentage : nothing in between */
    Assert.equal(canvas.width, "50.00%", "set at once");
    gone.removeFromParent();
    gone = null;
    Assert.equal(await move.finished, true, "it ends whatever becomes of the canvas");

    const wide = Animate(100, Animate.ease.outBack, () => { canvas.width = "100%"; canvas.height = 0; });

    await wide.finished;
    /* It's told before the layout of its last frame, which the callbacks of this frame don't have yet */
    await frame(); await frame();
    near(canvas.layoutWidth, 200, "a percentage to another");
    Assert.equal(canvas.height, 0, "a size never goes under 0");

    const left = Animate(5000, () => { canvas.left = 100; });

    canvas.setLayout({ position: "absolute", left: 3, width: 10, height: 10 });
    Assert.equal(await left.finished, false, "setLayout() decides");
    await frame(); await frame();
    near(shown(canvas), 3, "setLayout()");
});

test("nothing runs once it's over", async (root) => {
    const canvas = box(root);
    const atRest = async () => {
        await new Promise((resolve) => setTimeout(resolve, 200));

        const before = document.getFrameStats().frames;

        await new Promise((resolve) => setTimeout(resolve, 400));
        return document.getFrameStats().frames - before;
    };
    /* Something else of the suite can still run frames, on a slow machine */
    const before = await atRest();

    await Animate(50, () => { canvas.left = 50; }).finished;

    const after = await atRest();

    Assert(after < before + 12, `${after} frames at rest, ${before} before the animation`);
});

})();
