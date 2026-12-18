import { test } from "node:test";
import assert from "node:assert/strict";

import nidium from "../index.js";

test("what nidium gives stays an import", () => {
    const plugin = nidium({ nativeModules: ["greeter"] });
    const resolve = (source) => plugin.resolveId.handler(source);

    assert.deepEqual(resolve("OS"), { id: "OS", external: true });
    assert.deepEqual(resolve("greeter"), { id: "greeter", external: true }, "a native module linked into the application");
    assert.equal(resolve("vue"), null, "a package of npm is bundled");
    assert.equal(nidium().resolveId.handler("greeter"), null, "only the modules it's told of");
});
