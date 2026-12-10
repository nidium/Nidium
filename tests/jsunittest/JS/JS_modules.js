/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// ES modules (Binding/JSModuleLoader.cpp). The tests are classic scripts, so everything goes through import() :
// the modules of ../ESM import each other statically.

// Runs an async function as a test. An exception of a resumed function has no caller : the debugger of the tests
// runner reports it as the failure of the test, and makes the function return 42 instead
function moduleTest(name, callback, timeout) {
    Tests.registerAsync(name, function(next) {
        callback().then((result) => {
            if (result !== 42) {
                next();
            }
        });
    }, timeout || 2000);
}

// Message of the error import() rejects with
function importError(specifier, options) {
    return import(specifier, options).then(() => "no error", (e) => String(e));
}

moduleTest("import() of a module", async function() {
    const math = await import("../ESM/math.js");

    Assert.equal(math.add(2, 3), 5);
    Assert.equal(new math.default(3, 4).length, 5);

    // Bindings are live
    const before = math.counter;
    Assert.equal(math.increment(), before + 1);
    Assert.equal(math.counter, before + 1);

    // One instance, evaluated once, whatever the way to name it
    Assert.strictEqual(await import("../ESM/math.js"), math);
    Assert.strictEqual(await import("../ESM/./sub/../math.js"), math);
    Assert.strictEqual(await import("../ESM/math"), math, "Without extension");
    Assert.strictEqual(await import(__dirname + "../ESM/math.js"), math, "Absolute path");
    Assert.equal(globalThis.__esmMathRuns, 1);

    // Frozen namespace
    Assert.throws(() => { "use strict"; math.add = null; });
});

moduleTest("import() is asynchronous", async function() {
    globalThis.__esmOrder = [];

    const promise = import("../ESM/order.js");
    globalThis.__esmOrder.push("after import()");
    await promise;

    Assert.equal(globalThis.__esmOrder.join(), "after import(),module");
    delete globalThis.__esmOrder;
});

moduleTest("Static imports, cycles and re-exports", async function() {
    const all = await import("../ESM/reexport.js");
    const math = await import("../ESM/math.js");

    Assert.strictEqual(all.add, math.add);
    Assert.strictEqual(all.Vector, math.default);
    Assert.equal(all.counter, math.counter);

    const cycle = await import("../ESM/cycle-a.js");
    Assert.equal(cycle.fromB(), "ba");
});

moduleTest("JSON modules", async function() {
    const all = await import("../ESM/reexport.js");
    Assert.equal(JSON.stringify(all.data), '{"name":"nidium","list":[1,2,3]}');

    const withAttribute = await import("../ESM/data.json", {with: {type: "json"}});
    Assert.strictEqual(withAttribute.default, all.data, "One instance");
    Assert.equal(Object.keys(withAttribute).join(), "default");

    // The extension is enough
    Assert.strictEqual((await import("../ESM/data.json")).default, all.data);

    Assert(/Unsupported type/.test(await importError("../ESM/math.js", {with: {type: "css"}})), "Unknown type");
});

moduleTest("Packages", async function() {
    const all = await import("../ESM/reexport.js");

    // "exports" of package.json, with conditions
    Assert.equal(all.pkgName, "pkg");
    Assert.equal(all.pkg.helper, "pkg/utils/helper");

    // From a sub directory : the "node_modules" and "modules" of the parents
    const deep = await import("../ESM/sub/deep.js");
    Assert.equal(deep.name, "pkg");
    Assert.equal(deep.feature, "pkg/feature", "Sub path of \"exports\"");
    Assert.equal(deep.helper, "pkg/utils/helper", "Pattern of \"exports\"");
    Assert.equal(deep.legacy, "@scope/legacy", "\"module\" field and scoped name");
    Assert.equal(deep.single, "modules/single.js", "A file of \"modules\"");
    Assert.equal(deep.dir, "dir/index.js", "A directory");
    Assert.equal(deep.noExtension, 42);

    Assert(/Cannot find the module "pkg\/private"/.test(await importError("pkg/private")), "Not exported, and not here");
    Assert(/Cannot find the module "unknown-package"/.test(await importError("unknown-package")));
});

moduleTest("CommonJS packages", async function() {
    const all = await import("../ESM/commonjs.js");

    // What the file exports is the default export, its properties are exports too
    Assert.equal(all.lib.value, 1);
    Assert.equal(all.value, 1);
    Assert.equal(all.twice(21), 42);
    Assert.equal(all.dep, "dep", "require() of the file is relative to it");
    Assert.equal(all.sub(), "sub", "Sub path of \"exports\", a function as exports");
    Assert.strictEqual(all.ns.default, all.lib);
    Assert.equal(all.lib.default, "the default property");
    Assert.equal(Object.keys(all.ns).sort().join(), "default,dep,twice,value", "Only the names that can be exported");

    // The same object for require(), which looks in the node_modules of the parent directories
    Assert.equal(require("../ESM/sub/require-parent.js"), "1sub");
});

moduleTest("import.meta, strict mode and require()", async function() {
    const m = await import("../ESM/meta.js");

    Assert.equal(m.meta.filename, __dirname.replace(/JS\/$/, "ESM/meta.js"));
    Assert.equal(m.meta.url, "file://" + m.meta.filename);
    Assert.equal(m.meta.dirname + "/meta.js", m.meta.filename);
    Assert.strictEqual(m.isStrict, true);
    Assert.equal(m.required.kind, "commonjs", "require() is relative to the module");
});

moduleTest("Top-level await", async function() {
    const m = await import("../ESM/tla.js");

    Assert.equal(m.default, 42);
});

moduleTest("Errors of import()", async function() {
    // What a module throws is caught by nobody, which the tests runner takes for a failure
    Tests.expectUncaught = true;
    const thrown = await importError("../ESM/throws.js");
    Tests.expectUncaught = false;

    Assert.equal(thrown, "Error: thrown by a module");
    // The same error again : the module is not evaluated twice
    Assert.equal(await importError("../ESM/throws.js"), "Error: thrown by a module");

    Assert(/^SyntaxError/.test(await importError("../ESM/syntax.js")), "Syntax error");

    const missing = await importError("../ESM/missing-import.js");
    Assert(/Cannot find the module ".\/does-not-exist.js" imported from .*missing-import.js$/.test(missing), missing);

    const noExport = await importError("../ESM/missing-export.js");
    Assert(/doesn't provide an export named: 'nope'/.test(noExport), noExport);

    Assert(/Cannot find the module/.test(await importError("../ESM/none.js")));
    Assert(/Cannot find the module/.test(await importError("")));
});

moduleTest("Modules of a thread", async function() {
    const result = await new Promise(function(resolve) {
        const thread = new Thread(function() {
            import("./nothing.js").then(() => this.send("no error"), (e) => this.send(String(e)));
        });

        thread.onmessage = (e) => resolve(e.data);
        thread.start();
    });

    Assert.equal(result, "Error: Modules can't be imported from a thread");
});

moduleTest("Modules over HTTP", async function() {
    const base = "http://" + TESTS_SERVER_HOST + ":" + TESTS_SERVER_PORT + "/http/";

    // Fetched together, once
    const both = await Promise.all([import(base + "module-main.js"), import(base + "module-main.js")]);
    Assert.strictEqual(both[0], both[1]);

    // Its import is relative to its location
    Assert.equal(both[0].default, 42);
    Assert.equal(both[0].url, base + "module-main.js");
    Assert.equal((await import(base + "module-dep.js")).value, 41);

    const notFound = await importError(base + "module-none.js");
    Assert(/Failed to fetch the module .*module-none.js \(HTTP 404\)/.test(notFound), notFound);

    // The error of an import of an import
    const broken = await importError(base + "module-broken.js");
    Assert(/Failed to fetch the module .*module-not-found.js \(HTTP 404\)/.test(broken), broken);

    const refused = await importError("http://127.0.0.1:1/module.js");
    Assert(/Failed to fetch the module http:\/\/127.0.0.1:1\/module.js$/.test(refused), refused);
}, 5000);
