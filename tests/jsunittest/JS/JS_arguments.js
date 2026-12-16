/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Unexpected values given to native functions : they must throw, or be converted.

Tests.registerAsync("Non-ASCII file names", function(next) {
    var name = "File/été →.js";
    var file = new File(name, {encoding: "utf8"});

    file.openSync("w+");
    file.writeSync("export default import.meta.filename;");
    file.closeSync();

    Assert.equal(File.readSync(name, {encoding: "utf8"}), "export default import.meta.filename;");

    import("../" + name).then(function(m) {
        file.rm();
        Assert(m.default.endsWith("été →.js"), "Invalid import.meta.filename");
        next();
    }, function(e) {
        file.rm();
        throw e;
    });
});

Tests.registerAsync("Non-ASCII error messages", function(next) {
    import("./inexistent-é→.js").then(function() {
        throw new Error("No error");
    }, function(error) {
        Assert(error && error.message.includes("inexistent-é→.js"), "Unexpected error : " + error);
        next();
    });
});

Tests.register("Structured clone of functions", function() {
    var clone = function(val) {
        return Debug.unserialize(Debug.serialize(val));
    };

    Assert.equal(clone(function(a) { return a + "é"; })("1"), "1é");
    Assert.throws(function() { clone((function() {}).bind(null)); });
    Assert.throws(function() { clone({foo: new Proxy(function() {}, {})}); });
});

Tests.register("Structured clone (corrupted data)", function() {
    // A function is only cloned when it's the value itself
    var all = [
        Debug.serialize(function() { return 1; }),
        Debug.serialize({a: [1, "\u00e9", new Map([[1, {c: 2}]])], b: "c"})
    ];

    all.forEach(function(data) {
        // The size of the data is any number of bytes
        for (var i = 0; i + 4 <= data.byteLength; i++) {
            [0, 1, 0x7fffffff, 0xfffffff0, 0xffffffff].forEach(function(value) {
                var copy = data.slice(0);
                new DataView(copy).setUint32(i, value, true);
                try {
                    Debug.unserialize(copy);
                } catch (e) {
                    // Either is fine, as long as it doesn't crash
                }
            });
        }
    });
});

Tests.register("Timers with an invalid delay", function() {
    [setTimeout, setInterval].forEach(function(fn) {
        Assert.throws(function() {
            fn(function() {}, Symbol());
        });
    });
});

Tests.register("console with non string values", function() {
    console.write({toString: function() { console.log("nested"); return ""; }});
    console.log({toString: function() { console.log("nested"); return "log"; }});
    Assert.throws(function() { console.write(Symbol()); });
});

Tests.register("Event handler getter that throws", function() {
    var target = new HTTP("http://127.0.0.1/"), called = false;

    Object.defineProperty(target, "ontest", {get: function() { throw new Error("expected"); }});
    target.addEventListener("test", function() { called = true; });
    // What the getter throws is reported : not a failure of this test
    Tests.expectUncaught = true;
    try {
        target.fireEvent("test", {});
    } finally {
        Tests.expectUncaught = false;
    }
    Assert(called, "Other listeners must be called");
});
