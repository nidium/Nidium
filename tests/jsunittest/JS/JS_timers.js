/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    A timer waits for the frame : the frontend runs one ahead of the timers in the same turn of
    the loop (the frame is a timer itself on Linux, a wake-up callback elsewhere; ape_timers_process()
    comes after both), so a timer is late by whatever the frame costs. Measured on Linux on
    2026-12-30: 0.14 ms late with nothing drawn, 5 ms with a frame of 3.5 ms, and 52 ms with one of
    16.5 ms, which is where "more than 16ms" comes from. Not vsync, though issue 22 and this file
    said so for ten years: the loop draws 120 frames a second on a 59.95 Hz screen, and
    __GL_SYNC_TO_VBLANK=0 changes none of it.
    See : https://github.com/nidium/Nidium/issues/22
*/
const TIMEOUT_THRESHOLD = 16*8;

/* kTimerNestingClamp and kTimerClampMs of src/Binding/JSGlobal.cpp */
const TIMER_NESTING_CLAMP = 5;
const TIMER_CLAMP_MS      = 4;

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


/*
    The delays of a chain, on performance.now(), which reads the clock the scheduler reads
    (JSGlobal::TimeSinceOrigin -> Utils::GetTick -> monotonic_time_ns, what ape_timers_process()
    samples). The two tests above measure with Date.now(), whole milliseconds, which is too coarse
    to see any of this.

    A timer made by a timer is one level deeper, and past the fifth a delay under 4 ms becomes 4 ms,
    as in a browser, so that a setTimeout(f, 0) calling itself doesn't keep the loop busy. A chain of
    setTimeout(0) has that signature: the first five run as soon as the loop gets to them (0.00 to
    1.87 ms measured), the ones after 4 ms apart (4.06 to 4.24 ms). Both halves are asserted, because
    each holds something different in place:
      - that no minimum delay comes back. JSGlobal.cpp made every delay at least 8 ms, in both
        products, from the first commit of 2016 until 2026-12-19.
      - that the clamp which stops the loop spinning stays.
*/
Tests.registerAsync("Global.setTimeout, the delays of a chain", function(next) {
    const chain = TIMER_NESTING_CLAMP + 7, delays = [];

    (function step() {
        const armed = performance.now();

        setTimeout(function() {
            delays.push(performance.now() - armed);

            if (delays.length < chain) {
                step();
                return;
            }

            console.log(`delays=${delays.map((d) => d.toFixed(2)).join(" ")}ms`);

            const soonest = Math.min(...delays.slice(0, TIMER_NESTING_CLAMP));
            Assert(soonest < TIMER_CLAMP_MS,
                    `none of the first ${TIMER_NESTING_CLAMP} timers ran before the clamp of ${TIMER_CLAMP_MS}ms `
                    + `(soonest ${soonest.toFixed(2)}ms): a minimum delay is back`);

            /* Late is allowed, a machine that does something else stops for a while; early is not */
            const nested = delays.slice(TIMER_NESTING_CLAMP);
            const early = nested.filter((d) => d < TIMER_CLAMP_MS - 0.5);
            Assert.equal(early.length, 0,
                    `${early.length} of the nested timers ran before the ${TIMER_CLAMP_MS}ms clamp `
                    + `(${nested.map((d) => d.toFixed(2)).join(" ")}ms): a timer that makes the next one at 0 `
                    + `can keep the loop busy`);
            next();
        }, 0);
    })();
}, 4000);
