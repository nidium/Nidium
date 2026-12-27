/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import fs from "node:fs";
import fsp from "node:fs/promises";
import os from "node:os";
import path from "node:path";
import { Buffer } from "node:buffer";
import { pipeline } from "node:stream/promises";

const windows = os.platform() == "win32";

// Each test has a directory, removed when it ends
function inDirectory(name, test) {
    Tests.registerAsync("Node.fs, " + name, async function(next) {
        const dir = fs.mkdtempSync(path.join(os.tmpdir(), "nidium-fs-"));

        try {
            await test(dir, (...names) => path.join(dir, ...names));
        } finally {
            fs.rmSync(dir, { recursive: true, force: true });
        }
        Assert.strictEqual(fs.existsSync(dir), false);
        next();
    }, 8000);
}

const later = (fn) => new Promise((resolve, reject) => fn((error, value) => (error ? reject(error) : resolve(value))));

async function fails(code, fn) {
    try {
        await fn();
    } catch (error) {
        Assert.strictEqual(error.code, code, String(error));
        return error;
    }
    Assert(false, "didn't fail with " + code);
}

inDirectory("files: sync, callbacks and promises", async function(dir, at) {
    fs.writeFileSync(at("a"), "h\u00e9");
    fs.appendFileSync(at("a"), Buffer.from("!"));
    Assert.strictEqual(fs.readFileSync(at("a"), "utf8"), "h\u00e9!");
    Assert(Buffer.isBuffer(fs.readFileSync(at("a"))));

    await later((cb) => fs.writeFile(at("b"), "two", cb));
    Assert.strictEqual(await later((cb) => fs.readFile(at("b"), "utf8", cb)), "two");

    await fsp.writeFile(at("c"), "three");
    Assert.strictEqual(await fsp.readFile(at("c"), { encoding: "utf8" }), "three");
    await fsp.writeFile(at("d"), (function*() { yield "in "; yield "pieces"; })());
    Assert.strictEqual(fs.readFileSync(at("d"), "latin1"), "in pieces");

    fs.renameSync(at("c"), at("e"));
    await fsp.copyFile(at("e"), at("f"));
    fs.unlinkSync(at("e"));
    Assert.deepEqual(fs.readdirSync(dir).sort(), ["a", "b", "d", "f"]);
    Assert.strictEqual(fs.statSync(at("f")).size, 5);
});

inDirectory("the errors of Node.js", async function(dir, at) {
    const error = await fails("ENOENT", () => fs.readFileSync(at("no")));

    Assert.strictEqual(error.message, "ENOENT: no such file or directory, open '" + at("no") + "'");
    Assert.strictEqual(error.syscall, "open");
    Assert.strictEqual(error.path, at("no"));
    Assert(error.errno < 0);
    await fails("ENOENT", () => fsp.stat(at("no")));
    await fails("ENOENT", () => later((cb) => fs.readdir(at("no"), cb)));
    await fails("EEXIST", () => fs.mkdirSync(dir));
    await fails("ERR_INVALID_ARG_TYPE", () => fs.readFileSync({}));
    await fails("ERR_INVALID_ARG_TYPE", () => fs.readFile(at("no")));
    Assert.strictEqual(fs.statSync(at("no"), { throwIfNoEntry: false }), undefined);
    Assert.strictEqual(fs.existsSync(at("no")), false);
});

inDirectory("directories", async function(dir, at) {
    Assert.strictEqual(fs.mkdirSync(at("x", "y", "z"), { recursive: true }), at("x"));
    await fails("ENOTEMPTY", () => fs.rmdirSync(at("x")));
    fs.writeFileSync(at("x", "y", "f"), "");
    Assert.deepEqual(fs.readdirSync(dir, { recursive: true }).sort(),
        ["x", path.join("x", "y"), path.join("x", "y", "f"), path.join("x", "y", "z")]);

    const entries = fs.readdirSync(at("x", "y"), { withFileTypes: true }).sort((a, b) => (a.name < b.name ? -1 : 1));

    Assert.strictEqual(entries.map((e) => e.name + e.isFile() + e.isDirectory()).join(), "ftruefalse,zfalsetrue");
    fs.cpSync(at("x"), at("copy"), { recursive: true });
    Assert.strictEqual(fs.existsSync(at("copy", "y", "f")), true);

    const found = [];
    for await (const entry of await fsp.opendir(at("x"))) {
        found.push(entry.name);
    }
    Assert.strictEqual(found.join(), "y");
    await fsp.rm(at("copy"), { recursive: true });
    Assert.strictEqual(fs.existsSync(at("copy")), false);
});

inDirectory("descriptors", async function(dir, at) {
    const fd = fs.openSync(at("a"), "w+");

    Assert.strictEqual(fs.writeSync(fd, "0123456789"), 10);
    fs.writeSync(fd, Buffer.from("AB"), 0, 2, 3);

    const bytes = Buffer.alloc(4);

    Assert.strictEqual(fs.readSync(fd, bytes, 0, 4, 2), 4);
    Assert.strictEqual(bytes.toString(), "2AB5");
    fs.ftruncateSync(fd, 3);
    Assert.strictEqual(fs.fstatSync(fd).size, 3);
    fs.closeSync(fd);
    await fails("EBADF", () => fs.closeSync(fd));

    const handle = await fsp.open(at("a"), "a+");

    await handle.writeFile("\nline 2\nline 3");
    await handle.close();

    const lines = [];
    for await (const line of (await fsp.open(at("a"))).readLines()) {
        lines.push(line);
    }
    Assert.strictEqual(lines.join("|"), "012|line 2|line 3");
});

inDirectory("dates, numbers of stat()", async function(dir, at) {
    fs.writeFileSync(at("a"), "");
    fs.utimesSync(at("a"), 1000, 2000.5);

    const stats = fs.statSync(at("a")), big = fs.statSync(at("a"), { bigint: true });

    Assert.strictEqual(stats.mtimeMs, 2000500);
    Assert.strictEqual(stats.mtime.getTime(), 2000500);
    Assert.strictEqual(big.mtimeNs, 2000500000000n);
    Assert.strictEqual(stats.isFile() && !stats.isDirectory(), true);
});

if (!windows) {                                 // (symbolic links need a right there)
    inDirectory("links and modes", async function(dir, at) {
        fs.writeFileSync(at("a"), "a");
        fs.symlinkSync("a", at("link"));
        Assert.strictEqual(fs.readlinkSync(at("link")), "a");
        Assert.strictEqual(fs.lstatSync(at("link")).isSymbolicLink(), true);
        Assert.strictEqual(fs.realpathSync(at("link")), path.join(fs.realpathSync(dir), "a"));
        fs.chmodSync(at("a"), 0o640);
        Assert.strictEqual(fs.statSync(at("a")).mode & 0o777, 0o640);
        fs.linkSync(at("a"), at("hard"));
        Assert.strictEqual(fs.statSync(at("a")).nlink, 2);
    });
}

inDirectory("streams", async function(dir, at) {
    const data = Buffer.alloc(300000, "0123456789");

    fs.writeFileSync(at("a"), data);
    await pipeline(fs.createReadStream(at("a")), fs.createWriteStream(at("b")));
    Assert.strictEqual(fs.readFileSync(at("b")).equals(data), true);

    let part = "";
    for await (const chunk of fs.createReadStream(at("a"), { start: 3, end: 7, encoding: "utf8" })) {
        part += chunk;
    }
    Assert.strictEqual(part, "34567");

    await fails("ENOENT", async () => {
        for await (const _ of fs.createReadStream(at("no"))) { /* nothing */ }
    });
});

// The server has no directory of its own
if (globalThis.Canvas) {
    Tests.register("Node.fs, the locations of nidium", function() {
        fs.writeFileSync("private://node-fs.txt", "x");
        Assert.strictEqual(fs.readFileSync("private://node-fs.txt", "utf8"), "x");
        Assert.strictEqual(path.isAbsolute(fs.realpathSync("private://node-fs.txt")), true);
        fs.unlinkSync("private://node-fs.txt");
        Assert.strictEqual(fs.existsSync("private://node-fs.txt"), false);
    });
}

inDirectory("a path as a Buffer", async function(dir, at) {
    fs.writeFileSync(at("a"), "");

    const [entry] = fs.readdirSync(Buffer.from(dir), { withFileTypes: true, recursive: true });

    Assert.strictEqual(entry.name, "a");
    Assert.strictEqual(entry.parentPath.toString(), dir);
    Assert.strictEqual(Buffer.isBuffer(fs.readdirSync(dir, "buffer")[0]), true);
});

inDirectory("watch()", async function(dir, at) {
    await new Promise((resolve) => setTimeout(resolve, 100));

    const watcher = fs.watch(dir);
    const name = await new Promise((resolve) => {
        watcher.on("change", (type, found) => resolve(found));
        setTimeout(() => fs.writeFileSync(at("new"), "x"), 100);
    });

    watcher.close();
    // Which file it was isn't said on iOS
    Assert.strictEqual(name, os.platform() == "ios" ? null : "new");
});

inDirectory("a lot at the same time", async function(dir, at) {
    await Promise.all(Array.from({ length: 200 }, async (_, i) => {
        await fsp.writeFile(at("f" + i), String(i));
        Assert.strictEqual(await fsp.readFile(at("f" + i), "utf8"), String(i));
    }));
    Assert.strictEqual(fs.readdirSync(dir).length, 200);
});
