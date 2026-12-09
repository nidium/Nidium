/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.register("removeEventListener (with a callback)", function() {
    var target = new HTTP("http://127.0.0.1/");
    var calls = [];
    var a = () => calls.push("a");
    var b = () => calls.push("b");
    var c = () => calls.push("c");

    target.addEventListener("test", a);
    target.addEventListener("test", b);
    target.addEventListener("test", c);

    target.fireEvent("test", {});
    target.removeEventListener("test", a);
    target.fireEvent("test", {});
    target.removeEventListener("test", c);
    // Not registered
    target.removeEventListener("test", () => {});
    target.fireEvent("test", {});

    Assert.equal(calls.join(""), "abcbcb");
});

Tests.register("addEventListener (bound function)", function() {
    var target = new HTTP("http://127.0.0.1/");
    var self = {};

    target.addEventListener("test", function() { this.called = true; }.bind(self));
    target.fireEvent("test", {});

    Assert(self.called);
});

Tests.register("removeEventListener (while the event is fired)", function() {
    var target = new HTTP("http://127.0.0.1/");
    var calls = [];
    var a = () => { calls.push("a"); target.removeEventListener("test", b); };
    var b = () => calls.push("b");
    var c = () => { calls.push("c"); target.removeEventListener("test", c); };
    var d = () => calls.push("d");

    target.addEventListener("test", a);
    target.addEventListener("test", b);
    target.addEventListener("test", c);
    target.addEventListener("test", d);

    // |a| removes the next listener, |c| removes itself
    target.fireEvent("test", {});
    target.fireEvent("test", {});

    Assert.equal(calls.join(""), "acdad");
});

Tests.register("fireEvent (from a listener of the same event)", function() {
    var target = new HTTP("http://127.0.0.1/");
    var calls = [];
    var depth = 0;

    target.addEventListener("test", function() {
        calls.push("a" + depth);

        if (depth == 0) {
            depth++;
            // The listeners after this one are called by both
            target.fireEvent("test", {});
            depth--;
            target.removeEventListener("test", last);
        }
    });

    var last = () => calls.push("b" + depth);
    target.addEventListener("test", last);
    target.addEventListener("test", () => calls.push("c" + depth));

    target.fireEvent("test", {});

    Assert.equal(calls.join(" "), "a0 a1 b1 c1 c0");
});
