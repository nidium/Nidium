/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import * as bare from "fs";
import fs, { readFileSync } from "node:fs";

const names = ["os", "process", "path", "path/posix", "path/win32", "child_process", "events", "fs", "fs/promises",
               "buffer", "string_decoder", "stream", "stream/promises", "zlib"];

Tests.registerAsync("Node.modules, with node: and without", function(next) {
    Promise.all(names.map(async (name) => {
        const [one, two] = await Promise.all([import(name), import("node:" + name)]);

        Assert.strictEqual(one.default, two.default, name);
        Assert(Object.keys(one).length > 1, name + " has named exports");
    })).then(() => next());
}, 5000);

Tests.register("Node.modules, named exports are the ones of the default", function() {
    Assert.strictEqual(bare.default, fs);
    Assert.strictEqual(readFileSync, fs.readFileSync);
});

Tests.registerAsync("Node.modules, nothing of the inside is given", async function(next) {
    Assert.strictEqual(fs.internals, undefined);
    Assert.strictEqual((await import("node:buffer")).viewOf, undefined);
    for (const name of ["internal/errors", "node:internal/errors", "node:bootstrap"]) {
        Assert.strictEqual(await import(name).then(() => "imported", () => "refused"), "refused", name);
    }
    next();
}, 2000);

// ES modules only
Tests.register("Node.modules, no require() nor module for an application", function() {
    for (const name of ["require", "module", "exports", "Buffer"]) {
        Assert.strictEqual(typeof globalThis[name], "undefined", name);
    }
    Assert.strictEqual(typeof require, "undefined");
    Assert.strictEqual(typeof module, "undefined");
    Assert.strictEqual((0, eval)("typeof require"), "undefined");
    Assert.strictEqual(new Function("return typeof require")(), "undefined");
});

Tests.registerAsync("Node.modules, one that isn't there", function(next) {
    import("node:nothing").then(() => Assert(false, "imported"), (error) => {
        Assert(String(error).includes("node:nothing"), String(error));
        next();
    });
}, 2000);
