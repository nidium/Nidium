/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import EventEmitter, { once, on } from "node:events";

Tests.register("Node.events, order, once and prepend", function() {
    const e = new EventEmitter(), calls = [];

    e.on("a", (x) => calls.push("1" + x));
    e.once("a", (x) => calls.push("2" + x));
    e.prependListener("a", (x) => calls.push("0" + x));
    Assert.strictEqual(e.emit("a", "x"), true);
    Assert.strictEqual(e.emit("a", "y"), true);
    Assert.strictEqual(e.emit("b"), false);
    Assert.strictEqual(calls.join(), "0x,1x,2x,0y,1y");
    Assert.strictEqual(e.listenerCount("a"), 2);
    e.removeAllListeners("a");
    Assert.deepEqual(e.eventNames(), []);
});

Tests.register("Node.events, a listener removed while it's emitted still runs", function() {
    const e = new EventEmitter(), calls = [];
    const second = () => calls.push(2);

    e.on("a", () => { calls.push(1); e.off("a", second); });
    e.on("a", second);
    e.emit("a");
    e.emit("a");
    Assert.strictEqual(calls.join(), "1,2,1");
});

Tests.register("Node.events, error without a listener throws", function() {
    const e = new EventEmitter(), error = new Error("boom");

    try {
        e.emit("error", error);
        Assert(false, "didn't throw");
    } catch (thrown) {
        Assert.strictEqual(thrown, error);
    }
});

Tests.register("Node.events, a class of before |class|", function() {
    function Old() { EventEmitter.call(this); }
    Object.setPrototypeOf(Old.prototype, EventEmitter.prototype);

    const old = new Old();
    let told = 0;

    old.on("a", () => told++);
    old.emit("a");
    Assert.strictEqual(told, 1);
});

Tests.registerAsync("Node.events.once() and on()", async function(next) {
    const e = new EventEmitter();

    setTimeout(() => e.emit("a", 1, 2), 1);
    Assert.deepEqual(await once(e, "a"), [1, 2]);
    setTimeout(() => { e.emit("b", 1); e.emit("b", 2); }, 1);

    let sum = 0;
    for await (const [value] of on(e, "b")) {
        sum += value;
        if (value == 2) break;
    }
    Assert.strictEqual(sum, 3);
    Assert.strictEqual(e.listenerCount("b"), 0);
    next();
}, 2000);
