/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Globals of the web that the scripts written for it expect (see also tests/dom)

Tests.register("Global.self", function() {
    Assert.strictEqual(self, globalThis);
});

Tests.register("Global.atob and btoa", function() {
    Assert.equal(atob("SGVsbG8gTmlkaXVt"), "Hello Nidium");
    Assert.equal(atob(" SGVs bG8\n"), "Hello", "Spaces are skipped, the padding is optional");
    Assert.equal(atob(btoa("éÿ\u0000")), "éÿ\u0000", "Characters are bytes");
    Assert.equal(btoa("é"), "6Q==");
    Assert.equal(btoa(12), "MTI=");

    for (const fn of [() => btoa("€"), () => atob("a"), () => atob("ab!c")]) {
        let error = null;

        try {
            fn();
        } catch (e) {
            error = e;
        }

        Assert(error !== null, "An invalid string must throw");

        // The class only exists with the DOM of the frontend
        if (typeof DOMException != "undefined") {
            Assert(error instanceof DOMException && error.name == "InvalidCharacterError" && error.code == 5);
        }
    }
});

Tests.registerAsync("Global.queueMicrotask", function(next) {
    const order = [];

    setTimeout(() => order.push("timer"), 0);
    queueMicrotask(() => order.push("microtask 1"));
    Promise.resolve().then(() => order.push("promise"));
    queueMicrotask(() => order.push("microtask 2"));
    order.push("script");

    let thrown = false;
    try {
        queueMicrotask("not a function");
    } catch (e) {
        thrown = e instanceof TypeError;
    }
    Assert(thrown, "A TypeError for what isn't a function");

    setTimeout(() => {
        Assert.equal(order.join(), "script,microtask 1,promise,microtask 2,timer");
        next();
    }, 20);
}, 1000);

Tests.register("Global.structuredClone", function() {
    const source = { a: 1, list: [1, 2, { deep: true }], date: new Date(5), map: new Map([["k", "v"]]),
                     bytes: new Uint8Array([1, 2, 3]) };
    source.self = source;

    const copy = structuredClone(source);

    Assert(copy !== source && copy.list !== source.list);
    Assert.equal(copy.list[2].deep, true);
    Assert.equal(copy.date.getTime(), 5);
    Assert.equal(copy.map.get("k"), "v");
    Assert.equal(copy.bytes[2], 3);
    Assert.strictEqual(copy.self, copy, "Cycles are kept");

    let thrown = false;
    try {
        structuredClone({ fn() {} });
    } catch (e) {
        thrown = true;
    }
    Assert(thrown, "A function can't be cloned");
});

Tests.registerAsync("Global.performance", function(next) {
    const start = performance.now();

    Assert.equal(typeof start, "number");
    Assert(start >= 0 && start < 3600 * 1000, "Milliseconds since the process started");
    Assert(Math.abs(performance.timeOrigin + start - Date.now()) < 2000, "timeOrigin is the date it started at");

    setTimeout(() => {
        const elapsed = performance.now() - start;

        Assert(elapsed >= 45 && elapsed < 500, "50 ms later : " + elapsed);
        next();
    }, 50);
}, 1000);

Tests.register("process.env", function() {
    Assert.equal(typeof process.env, "object");
    Assert.equal(typeof process.env.PATH, "string");
    Assert(process.env.PATH.length > 0);
});

if (typeof requestAnimationFrame == "function") {
    Tests.registerAsync("Window.requestAnimationFrame and cancelAnimationFrame", function(next) {
        const order = [];
        const before = performance.now();

        const first = requestAnimationFrame((time) => {
            order.push("first");
            Assert.equal(typeof time, "number");
            // The clock of performance.now(), at the time the frame is displayed
            Assert(time > before - 50 && time < before + 500, "Time of the frame : " + time + " vs " + before);
            cancelAnimationFrame(third);
        });
        const second = requestAnimationFrame(() => order.push("second"));
        const third = requestAnimationFrame(() => order.push("third"));
        const fourth = requestAnimationFrame(() => {
            order.push("fourth");
            requestAnimationFrame(() => {
                order.push("next frame");
                Assert.equal(order.join(), "first,fourth,next frame");
                next();
            });
        });

        Assert(first > 0 && second == first + 1 && fourth == third + 1, "Ids");
        cancelAnimationFrame(second);
        cancelAnimationFrame(123456);
    }, 2000);

    Tests.registerAsync("Window.MessageChannel and reportError", function(next) {
        const channel = new MessageChannel();
        const sent = { n: 1 };
        let received = null;

        channel.port1.onmessage = (ev) => {
            received = ev.data;
        };
        channel.port2.postMessage(sent);
        Assert(received === null, "Delivered by a task");

        setTimeout(() => {
            Assert(received !== sent && received.n == 1, "A copy of the message");
            Assert.equal(typeof reportError, "function");
            Assert.equal(typeof navigator.userAgent, "string");
            next();
        }, 30);
    }, 1000);
}
