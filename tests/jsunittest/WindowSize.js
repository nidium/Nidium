/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The "resize" event and window.screenSize (issue 65).

    This runs in an application without the DOM (unittests.nml), the one that was never told that
    its window had been resized until 2026-12-31 : one with the DOM has an event of its own, fired
    after the layout of the next frame by Embed/dom/display.js.

    The suites share one window, so each test puts its size back.
*/

const kWidth = window.innerWidth;
const kHeight = window.innerHeight;

Tests.register("Window.screenSize", function() {
    const size = window.screenSize;

    Assert.equal(typeof size, "object");
    Assert.equal(typeof size.width, "number");
    Assert.equal(typeof size.height, "number");
    Assert(size.width > 0, `width ${size.width}`);
    Assert(size.height > 0, `height ${size.height}`);
    /* Points of the display, whole ones */
    Assert.equal(size.width, Math.round(size.width));
    Assert.equal(size.height, Math.round(size.height));
});

Tests.register("Window.screenSize is the display, not the window", function() {
    const before = window.screenSize;

    try {
        window.setSize(kWidth - 40, kHeight - 30);

        const after = window.screenSize;

        Assert.equal(after.width, before.width);
        Assert.equal(after.height, before.height);
        /* And the window did change, so the test says something */
        Assert.equal(window.innerWidth, kWidth - 40);
    } finally {
        window.setSize(kWidth, kHeight);
    }
});

Tests.register("Window resize event", function() {
    const seen = [];
    const listener = (event) => seen.push(event);

    window.addEventListener("resize", listener);

    try {
        window.setSize(kWidth - 40, kHeight - 30);

        /* setSize() fires it itself : not at the next frame */
        Assert.equal(seen.length, 1, "one event");
        Assert.equal(seen[0].type, "resize");
        Assert.equal(seen[0].width, kWidth - 40);
        Assert.equal(seen[0].height, kHeight - 30);
        /* The window answers with the new size while the listener runs */
        Assert.equal(window.innerWidth, kWidth - 40);
        Assert.equal(window.innerHeight, kHeight - 30);

        /* Asking for the size it has is no resize */
        window.setSize(kWidth - 40, kHeight - 30);
        Assert.equal(seen.length, 1, "the size it has fires nothing");
    } finally {
        window.removeEventListener("resize", listener);
        window.setSize(kWidth, kHeight);
    }
});

Tests.register("Window onresize", function() {
    let fired = 0;

    window.onresize = function() {
        fired++;
    };

    try {
        window.setSize(kWidth - 20, kHeight);
        Assert.equal(fired, 1);
    } finally {
        window.onresize = null;
        window.setSize(kWidth, kHeight);
    }
});

Tests.registerAsync("Window resize event, an edge dragged by the user", function(next) {
    const steps = [[kWidth - 20, kHeight - 10], [kWidth - 40, kHeight - 20]];
    const wanted = steps.map(([w, h]) => `${w}x${h}`).join(" ");
    const seen = [];
    const listener = (event) => seen.push(`${event.width}x${event.height}`);
    let waited = 0;

    const done = function() {
        window.removeEventListener("resize", listener);
        window.setSize(kWidth, kHeight);

        Assert.equal(seen.join(" "), wanted);

        next();
    };

    window.addEventListener("resize", listener);

    /* The system tells these sizes one at a time, as it does while an edge is dragged */
    window.resizeByUser(steps.flat());

    /* Nothing yet : the first one comes at the next tick */
    Assert.equal(seen.length, 0, "told inside the call");

    const wait = function() {
        /* 2 seconds, so a failure is a failure and not a suite that never ends */
        if (seen.length < steps.length && ++waited < 40) {
            setTimeout(wait, 50);
        } else {
            done();
        }
    };

    setTimeout(wait, 50);
});
