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

if (typeof requestAnimationFrame == "function" && typeof window.resizeByUser == "function") {
    /*
        While the user drags an edge of the window the loop waits, and frames run from where the
        system tells the size. The tick that was waiting then goes on with the time it was
        given before the drag : the callbacks got a time in the past, by as long as the drag lasted.
    */
    Tests.registerAsync("Window.requestAnimationFrame: the time never goes back, after a resize by the user", function(next) {
        const width = window.innerWidth, height = window.innerHeight;
        const times = [];

        const frame = (time) => {
            times.push(time);

            if (times.length == 10) {
                const sizes = [];

                for (let i = 0; i < 60; i++) {
                    sizes.push(width + 4 + (i % 8), height + 2 + (i % 5));
                }

                // The size it had, in the end
                window.resizeByUser(sizes.concat([width, height]));
            }

            if (times.length < 90) {
                requestAnimationFrame(frame);
                return;
            }

            const back = times.findIndex((value, i) => i > 0 && value < times[i - 1]);

            Assert(times.length - new Set(times).size < 70, "Frames ran while the window was resized : " + times.length);
            Assert(back == -1, "The time of a frame goes back : " + (back == -1 ? "" : `${times[back - 1]} then ${times[back]}, frame ${back}`));
            Assert.equal(window.innerWidth, width);
            next();
        };

        requestAnimationFrame(frame);
    }, 5000);
}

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

Tests.register("URL", function() {
    const url = new URL("../a/b?x=1&y=2#h", "https://user:pw@Example.COM:8080/base/dir/file");

    Assert.equal(url.href, "https://user:pw@example.com:8080/base/a/b?x=1&y=2#h");
    Assert.equal(url.origin, "https://example.com:8080");
    Assert.equal(url.protocol + url.username + url.password + url.hostname + url.port, "https:userpwexample.com8080");
    Assert.equal(url.pathname + url.search + url.hash, "/base/a/b?x=1&y=2#h");

    url.port = "443";
    url.hash = "";
    url.pathname = "/a b";
    Assert.equal(String(url), "https://user:pw@example.com/a%20b?x=1&y=2", "The default port isn't kept");
    Assert.equal(JSON.stringify({url}), '{"url":"https://user:pw@example.com/a%20b?x=1&y=2"}');

    url.protocol = "not valid";
    Assert.equal(url.protocol, "https:", "An invalid value is ignored");

    // The parameters and the URL follow each other
    const params = url.searchParams;

    Assert.strictEqual(params, url.searchParams);
    params.append("z", "a b&c");
    Assert.equal(url.search, "?x=1&y=2&z=a+b%26c");
    url.search = "?only=1";
    Assert.equal(params.get("only"), "1");
    Assert.equal(params.has("x"), false);

    Assert.equal(new URL("file:///tmp/a/../b.txt").pathname, "/tmp/b.txt");
    Assert.equal(new URL("http://EXAMPLE.org/é").href, "http://example.org/%C3%A9");

    Assert.equal(URL.canParse("nope"), false);
    Assert.equal(URL.canParse("nope", "http://example.org"), true);
    Assert.strictEqual(URL.parse("nope"), null);

    let thrown = false;
    try {
        new URL("nope");
    } catch (e) {
        thrown = e instanceof TypeError;
    }
    Assert(thrown, "An invalid URL is a TypeError");
});

Tests.register("URLSearchParams", function() {
    const params = new URLSearchParams("?a=1&b=%C3%A9+%2B&a=2&c");

    Assert.equal(params.size, 4);
    Assert.equal(params.get("a"), "1");
    Assert.equal(params.getAll("a").join(), "1,2");
    Assert.equal(params.get("b"), "é +");
    Assert.equal(params.get("c"), "");
    Assert.strictEqual(params.get("none"), null);

    params.set("a", "3");
    params.delete("c");
    params.append("z", "~!'()* ");
    Assert.equal(params.toString(), "a=3&b=%C3%A9+%2B&z=%7E%21%27%28%29*+");

    params.sort();
    Assert.equal([...params.keys()].join(), "a,b,z");
    Assert.equal([...params].length, 3);

    Assert.equal(new URLSearchParams({ a: "1", b: "x y" }).toString(), "a=1&b=x+y");
    Assert.equal(new URLSearchParams([["a", "1"], ["a", "2"]]).toString(), "a=1&a=2");
    Assert.equal(Object.prototype.toString.call(params), "[object URLSearchParams]");
});

Tests.register("TextEncoder and TextDecoder", function() {
    const text = "héllo € 😀";
    const bytes = new TextEncoder().encode(text);

    Assert(bytes instanceof Uint8Array);
    Assert.equal(bytes.length, 15);
    Assert.equal(new TextDecoder().decode(bytes), text);
    Assert.equal(new TextDecoder().decode(bytes.buffer), text, "An ArrayBuffer");
    Assert.equal(new TextEncoder().encode("\ud800").join(), "239,191,189", "A lone surrogate is U+FFFD");

    // A character is never cut
    const into = new TextEncoder().encodeInto("a€b", new Uint8Array(3));
    Assert.equal(into.read + "," + into.written, "1,1");

    // Characters cut between two calls
    const decoder = new TextDecoder();
    let streamed = "";
    for (let i = 0; i < bytes.length; i++) {
        streamed += decoder.decode(bytes.subarray(i, i + 1), { stream: true });
    }
    Assert.equal(streamed + decoder.decode(), text);

    Assert.equal(new TextDecoder().decode(new Uint8Array([0xff, 0x41, 0xe2, 0x82])), "�A�");
    Assert.equal(new TextDecoder().decode(new Uint8Array([0xef, 0xbb, 0xbf, 0x41])), "A", "The BOM is removed");
    Assert.equal(new TextDecoder("utf8", { ignoreBOM: true }).decode(new Uint8Array([0xef, 0xbb, 0xbf, 0x41])), "﻿A");

    let error = null;
    try {
        new TextDecoder("utf-8", { fatal: true }).decode(new Uint8Array([0xff]));
    } catch (e) {
        error = e;
    }
    Assert(error instanceof TypeError, "fatal");

    error = null;
    try {
        new TextDecoder("latin1");
    } catch (e) {
        error = e;
    }
    Assert(error instanceof RangeError, "Only UTF-8");
});
