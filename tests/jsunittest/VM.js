/*
   Copyright 2017 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
globalThis.VM_TEST_GLOBAL_VAR = true;

import VM from "VM";

Tests.register("VM.run", function() {
    VM.run("1 + 1");
});

// Code that has no file of its own : reading them was a crash when no directory could be told
Tests.register("VM.run (__dirname and __filename without a file)", function() {
    for (const options of [{}, {scope: {}}, {filename: "not a file"}]) {
        Assert(["string", "undefined"].includes(VM.run("typeof __dirname", options)));
        Assert(["string", "undefined"].includes(VM.run("typeof __filename", options)));
    }

    Assert(["string", "undefined"].includes(new Function("return typeof __dirname")()));
    Assert.equal(typeof __dirname, "string");
});

Tests.register("VM.run (capture args from current env)", function() {
    VM.run("Assert(VM_TEST_GLOBAL_VAR, 'VM_TEST_GLOBAL_VAR should be defined')");
});

Tests.register("VM.run (with scope)", function() {
    var scope = {x: 1};
    VM.run("x++", {scope: scope});
    Assert.equal(scope.x, 2);
});

Tests.register("VM.run (with sandbox)", function() {
    var sandbox = {x: 1};

    VM.run("x++", {sandbox: sandbox});

    Assert.equal(sandbox.x, 2);
});

Tests.register("VM.run (sandbox capture unqualifed args)", function() {
    var sandbox = {};

    VM.run("x = 15", {sandbox: sandbox});

    Assert.equal(sandbox.x, 15);
});

Tests.register("VM.run (utf8)", function() {
    Assert.strictEqual(VM.run("'héllo →'"), "h\u00e9llo \u2192");
});

Tests.register("VM.run (sandbox is isolated)", function() {
    var sandbox = {x: 1};

    Assert.throws(function() {
        VM.run("VM_TEST_GLOBAL_VAR", {sandbox: sandbox});
    });

    VM.run("var y = x + 1; (function() { x = 10 })()", {sandbox: sandbox});

    Assert.equal(sandbox.x, 10);
    Assert.equal(sandbox.y, 2);
    Assert.equal(typeof y, "undefined");
});
