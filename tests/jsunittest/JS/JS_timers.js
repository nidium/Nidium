/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Nidium frontend can have at most 16ms of delay for the timers because of vsync
// Under some condition it can even be up to 50ms
// See : https://github.com/nidium/Nidium/issues/22
const TIMEOUT_THRESHOLD = 16*8;

Tests.registerAsync("Global.setTimeout", function(next) {
    var tries = 0;

    (function measure() {
        var start = Date.now();
        setTimeout(function() {
            var duration = Date.now() - start;
            console.log(`diff=${duration - 500}ms`);
            Assert(duration > 499, `setTimeout ran too early (${duration}ms instead of 500ms)`);

            /* Late once : a machine that does something else (the ones of the CI) stops for a while */
            if (duration >= 500 + TIMEOUT_THRESHOLD && ++tries < 3) {
                measure();
                return;
            }

            Assert(duration < 500 + TIMEOUT_THRESHOLD,
                    `setTimeout did not run at the expected time (${duration}ms instead of 500ms)`);
            next();
        }, 500);
    })();
}, 4000);


Tests.registerAsync("Global.setInterval", function(next) {
    const speed = 100, diffs = [];

    var t = Date.now();
    var i = setInterval(function() {
        const now = Date.now();

        diffs.push(Math.abs((now - t) - speed));
        t = now;

        if (diffs.length < 10) {
            return;
        }

        /* Before what can throw : the interval would go on in the tests after this one */
        clearInterval(i);
        console.log(`diffs=${diffs.join(" ")}ms`);

        /* One can be late : a machine that does something else (the ones of the CI) stops for a while */
        const late = diffs.filter((diff) => diff >= TIMEOUT_THRESHOLD);
        Assert.equal(late.length <= 1, true,
                `Set interval has more than ${TIMEOUT_THRESHOLD} of delay ${late.length} times (${diffs.join(" ")}ms)`);
        next();
    }, speed);
}, 4000);


Tests.registerAsync("Global.setTimeout (clear)", function(next) {
    var t = setTimeout(function() {
        throw new Error("Timeout should have been cleared");
    }, 100);

    setTimeout(function() {
        clearTimeout(t);
    }, 20);

    setTimeout(function() {
        next();
    }, 100 + TIMEOUT_THRESHOLD);

}, 1000);

Tests.registerAsync("setImmediate", function(next) {
    setImmediate(function() {
        next();
    });
}, 1000);  

Tests.registerAsync("Timers order when they are late", function(next) {
    var calls = [];

    [30, 10, 20, 10].forEach(function(delay, i) {
        setTimeout(function() {
            calls.push(delay + ":" + i);
        }, delay);
    });

    var end = Date.now() + 60;
    while (Date.now() < end);

    setTimeout(function() {
        Assert.equal(calls.join(" "), "10:1 10:3 20:2 30:0");
        next();
    }, 50);
}, 2000);

Tests.registerAsync("setImmediate - in the order of the calls", function(next) {
    var calls = [];

    setImmediate(() => {
        calls.push(1);
        // After the ones that wait already
        setImmediate(() => {
            Assert.equal(calls.join(" "), "1 2 3");
            next();
        });
    });
    setImmediate(() => calls.push(2));
    setImmediate(() => calls.push(3));
}, 1000);

// The loop slept with one that waited : about 8 a second
Tests.registerAsync("setImmediate - one made by another doesn't wait", function(next) {
    var count = 0;

    (function again() {
        if (++count == 200) {
            next();
        } else {
            setImmediate(again);
        }
    })();
}, 1000);

// What V8 runs between two turns of the loop (the end of a compilation) : a timer made there was up to 1 s late
// (there is no WebAssembly on iOS, without JIT)
if (typeof WebAssembly != "undefined") Tests.registerAsync("setTimeout - after WebAssembly.compile()", async function(next) {
    const wasm = new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0]);
    let latest = 0;

    for (let i = 0; i < 5; i++) {
        await WebAssembly.compile(wasm);
        const start = Date.now();
        await new Promise((resolve) => setTimeout(resolve, 1));
        latest = Math.max(latest, Date.now() - start);
    }

    Assert.equal(latest < 300, true, latest + " ms");
    next();
}, 6000);
