/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// A native module linked into the application (NIDIUM_JS_MODULE(), nidium_module()) : hello.cpp,
// imported by its name. With the frontend built with it,
//   cmake --preset release -DNIDIUM_MODULES=$PWD/tests/jsunittest/Modules && cmake --build --preset release
// the tests use it ; without, they check what a name that isn't linked gives.
// (A property of Object.prototype of the name of a module, before it's first asked for, isn't the module)
Object.prototype.hello = { polluted: true };

const [linked, polluted] = (() => {
    try {
        return [true, nativeModule("hello").polluted === true];
    } catch (e) {
        return [false, false];
    } finally {
        delete Object.prototype.hello;
    }
})();

if (!linked) {
    Tests.register("Modules.linked, a name that isn't linked", function() {
        try {
            nativeModule("hello");
            Assert(false, "nativeModule() of a name that isn't linked throws");
        } catch (e) {
            Assert(String(e).indexOf("No native module \"hello\" is linked") >= 0, String(e));
            Assert(String(e).indexOf("(linked : ") >= 0, "it says what is linked");
        }
    });
} else {
    Tests.register("Modules.linked, not what Object.prototype has", function() {
        Assert.strictEqual(polluted, false);
    });

    Tests.registerAsync("Modules.linked, imported by its name", function(next) {
        import("hello").then(function(module) {
            var h = new module.hello("hello");

            Assert.equal(h.cwd().replace(/\/$/, ""), process.cwd().replace(/\\/g, "/"), "A class of nidium called by the module");
            Assert.equal(module.default.hello, module.hello, "The object it registered is the default export");
            Assert.equal(nativeModule("hello"), module.default, "nativeModule() gives the same exports : once per context");
            Assert(new (nativeModule("hello").hello)("again") instanceof module.hello, "its class is the same one");
            next();
        });
    });

    Tests.registerAsync("Modules.linked, in a Thread", function(next) {
        var thread = new Thread(function() {
            return typeof nativeModule("hello").hello;
        });

        thread.oncomplete = function(event) {
            Assert.equal(event.data, "function");
            next();
        };
        thread.start();
    });
}
