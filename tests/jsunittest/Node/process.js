/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import process, { nextTick } from "node:process";

Tests.register("Node.process, the global one", function() {
    Assert.strictEqual(process, globalThis.process);
    Assert(process.pid > 0 && process.ppid >= 0);
    Assert(["darwin", "linux", "win32", "ios"].includes(process.platform), process.platform);
    Assert(["arm64", "x64"].includes(process.arch), process.arch);
    Assert(process.uptime() > 0);
    Assert(process.memoryUsage().rss > 0);
    Assert(process.memoryUsage.rss() > 0);
    Assert(process.cpuUsage().user >= 0);
    // What packages look at to know if they run in Node.js
    Assert.strictEqual(process.versions.node, undefined);
    Assert.strictEqual(typeof process.versions.v8, "string");
});

Tests.register("Node.process.hrtime()", function() {
    const start = process.hrtime(), big = process.hrtime.bigint();
    const [seconds, nanoseconds] = process.hrtime(start);

    Assert.strictEqual(seconds, 0);
    Assert(nanoseconds >= 0 && nanoseconds < 1e9);
    Assert(process.hrtime.bigint() >= big);
});

Tests.registerAsync("Node.process.nextTick(), before the promises and the timers", function(next) {
    const order = [];

    setTimeout(() => {
        order.length = 0;
        setTimeout(() => {
            Assert.strictEqual(order.join(), "sync,tick 1,tick 2,promise");
            next();
        }, 5);
        Promise.resolve().then(() => order.push("promise"));
        nextTick((a) => { order.push("tick " + a); nextTick(() => order.push("tick 2")); }, 1);
        order.push("sync");
    }, 0);
}, 2000);

Tests.register("Node.process.chdir()", function() {
    const before = process.cwd();

    process.chdir("..");
    Assert.notEqual(process.cwd(), before);
    process.chdir(before);
    Assert.strictEqual(process.cwd(), before);
    try {
        process.chdir("/not/there");
        Assert(false, "didn't throw");
    } catch (e) {
        Assert.strictEqual(e.code, "ENOENT");
    }
});

Tests.register("Node.process.env", function() {
    process.env.NIDIUM_TEST_ENV = 12;
    Assert.strictEqual(process.env.NIDIUM_TEST_ENV, "12");
    delete process.env.NIDIUM_TEST_ENV;
    Assert.strictEqual(process.env.NIDIUM_TEST_ENV, undefined);
});

Tests.register("Node.process, events", function() {
    let told = 0;
    const listener = () => told++;

    process.on("nidium-test", listener);
    process.emit("nidium-test");
    process.off("nidium-test", listener);
    process.emit("nidium-test");
    Assert.strictEqual(told, 1);
});
