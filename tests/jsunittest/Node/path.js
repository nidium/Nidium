/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import path, { posix, win32 } from "node:path";
import OS from "OS";

Tests.register("Node.path, the one of the platform", function() {
    Assert.strictEqual(path, OS.platform == "windows" ? win32 : posix);
    Assert.strictEqual(posix.posix, posix);
    Assert.strictEqual(posix.win32, win32);
});

Tests.register("Node.path.posix", function() {
    Assert.strictEqual(posix.join("/a", "../b", "./c", "", "d/.."), "/b/c");
    Assert.strictEqual(posix.normalize("/foo/bar//baz/asdf/quux/.."), "/foo/bar/baz/asdf");
    Assert.strictEqual(posix.resolve("/foo", "bar", "/baz", "x"), "/baz/x");
    Assert.strictEqual(posix.relative("/data/a/b", "/data/c"), "../../c");
    Assert.strictEqual(posix.basename("/x/index.html", ".html"), "index");
    Assert.strictEqual(posix.dirname("/a/b/c"), "/a/b");
    Assert.strictEqual(posix.extname("a.b.c"), ".c");
    Assert.strictEqual(posix.extname(".profile"), "");
    Assert.strictEqual(posix.isAbsolute("a"), false);
    Assert.deepEqual(posix.parse("/home/u/f.txt"), { root: "/", dir: "/home/u", base: "f.txt", ext: ".txt", name: "f" });
    Assert.strictEqual(posix.format({ dir: "/a", name: "b", ext: "txt" }), "/a/b.txt");
});

Tests.register("Node.path.win32", function() {
    Assert.strictEqual(win32.join("C:\\a", "..", "b"), "C:\\b");
    Assert.strictEqual(win32.resolve("C:\\a", "D:\\b", "c"), "D:\\b\\c");
    Assert.strictEqual(win32.relative("C:\\a\\b", "C:\\a\\c"), "..\\c");
    Assert.strictEqual(win32.normalize("C:////temp\\\\/\\/foo"), "C:\\temp\\foo");
    Assert.strictEqual(win32.parse("C:\\p\\f.txt").root, "C:\\");
});

Tests.register("Node.path, the errors of Node.js", function() {
    try {
        path.join(1);
        Assert(false, "didn't throw");
    } catch (e) {
        Assert(e instanceof TypeError);
        Assert.strictEqual(e.code, "ERR_INVALID_ARG_TYPE");
        Assert.strictEqual(e.message, 'The "path" argument must be of type string. Received type number (1)');
    }
});
