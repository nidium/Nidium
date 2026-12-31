import { test } from "node:test";
import assert from "node:assert/strict";

import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

import nidium from "../index.js";

/* The Vite of the target applications (tests/dom/setup.sh) */
const VITE = fileURLToPath(new URL("../../../tests/dom/apps/node_modules/vite/dist/node/index.js", import.meta.url));

test("what nidium gives stays an import", () => {
    const plugin = nidium({ nativeModules: ["greeter"] });
    const resolve = (source) => plugin.resolveId.handler(source);

    assert.deepEqual(resolve("DB"), { id: "DB", external: true });
    assert.deepEqual(resolve("greeter"), { id: "greeter", external: true }, "a native module linked into the application");
    assert.equal(resolve("vue"), null, "a package of npm is bundled");
    assert.equal(nidium().resolveId.handler("greeter"), null, "only the modules it's told of");
});

test("a require() of what nidium gives is an import, in a build", () => {
    const resolve = (command, kind, source = "stream") => {
        const plugin = nidium();

        plugin.configResolved({ command, plugins: [] });

        const found = plugin.resolveId.handler(source, "/node_modules/old/index.js", { kind });

        return typeof found == "string" ? plugin.load(found) : found;
    };

    assert.match(resolve("build", "require-call"), /import \* as all from "stream";\nmodule\.exports = all\.default;/);
    assert.match(resolve("build", "require-call", "node:events"), /from "node:events";\nmodule\.exports = all\.default;/);
    assert.match(resolve("build", "require-call", "DB"), /from "DB";\nmodule\.exports = \{ \.\.\.all \};/);
    assert.deepEqual(resolve("build", "import-statement"), { id: "stream", external: true });
    assert.deepEqual(resolve("build", undefined), { id: "stream", external: true }, "Rollup says no kind");
    assert.deepEqual(resolve("serve", "require-call"), { id: "stream", external: true }, "Vite does it for its server");
    assert.equal(resolve("build", "require-call", "vue"), null);
});

test("a CommonJS package built by Vite", { skip: !existsSync(VITE) && "tests/dom/setup.sh wasn't run" }, async () => {
    const root = mkdtempSync(path.join(tmpdir(), "nidium-required-"));
    const old = path.join(root, "node_modules/old");

    try {
        mkdirSync(old, { recursive: true });
        writeFileSync(path.join(old, "package.json"), '{ "name": "old", "version": "1.0.0", "main": "index.js" }');
        writeFileSync(path.join(old, "index.js"), 'class Bus extends require("events") {}\nexports.found = [Bus, require("stream").Duplex];\n');
        writeFileSync(path.join(root, "main.js"), 'import { found } from "old";\nconsole.log(found);\n');
        writeFileSync(path.join(root, "index.html"), '<html><body><script type="module" src="/main.js"></script></body></html>');

        const { build } = await import(VITE);

        await build({ root, configFile: false, logLevel: "error", plugins: [nidium()], build: { minify: false } });

        const assets = path.join(root, "dist/assets");
        const code = readdirSync(assets).map((file) => readFileSync(path.join(assets, file), "utf8")).join("\n");

        assert.match(code, /^import .* from "events";$/m);
        assert.match(code, /^import .* from "stream";$/m);
        assert.doesNotMatch(code, /Calling `require` for|__require\(/);
    } finally {
        rmSync(root, { recursive: true, force: true });
    }
});
