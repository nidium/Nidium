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
