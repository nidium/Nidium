/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.registerAsync("Promise", function(next) {
    var order = [];

    setTimeout(function() {
        // Jobs are executed before the next timer
        Assert.equal(order.join(","), "sync,job");
        next();
    }, 0);

    Promise.resolve().then(() => order.push("job"));
    order.push("sync");
}, 1000);

Tests.registerAsync("async/await", function(next) {
    const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

    (async function() {
        await sleep(20);

        // try/catch can't be used : the debugger of the tests runner considers that
        // an exception thrown by the resumed function is not caught
        const caught = await Promise.reject(new Error("rejected"))
                                    .catch((e) => e.message === "rejected");

        Assert(caught, "The rejection should have been caught");
        next();
    })();
}, 1000);

/*
    The timeout of Atomics.waitAsync() is a delayed task of V8 that settles a promise : the loop is woken up at its
    time (LoopPlatform), and the jobs run after the task (they waited for the next call into JS)
*/
Tests.registerAsync("Atomics.waitAsync timeout, on time", function(next) {
    const i32 = new Int32Array(new SharedArrayBuffer(4));
    let left = 3;

    function wait() {
        const start = Date.now();

        Atomics.waitAsync(i32, 0, 0, 50).value.then((result) => {
            const took = Date.now() - start;

            Assert.equal(result, "timed-out");
            Assert(took >= 49 && took < 150, "A wait of 50 ms took " + took + " ms");

            if (--left) {
                wait();
            } else {
                next();
            }
        });
    }

    wait();
}, 3000);
