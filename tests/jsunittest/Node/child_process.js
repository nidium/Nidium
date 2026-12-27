/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import { exec, execFile, execFileSync, execSync, spawn, spawnSync } from "node:child_process";
import OS from "OS";

const windows = OS.platform == "windows";

if (OS.platform != "ios") {
    Tests.registerAsync("Node.child_process.exec()", function(next) {
        exec("echo out&& echo err>&2&& exit 3", (error, stdout, stderr) => {
            Assert.strictEqual(error.code, 3);
            Assert.strictEqual(stdout.trim(), "out");
            Assert.strictEqual(stderr.trim(), "err");
            next();
        });
    }, 5000);

    Tests.registerAsync("Node.child_process.spawn(), its input and its output", function(next) {
        const child = spawn(windows ? "findstr" : "cat", windows ? ["x"] : []), order = [];
        let out = "";

        Assert(child.pid > 0);
        child.stdout.setEncoding("utf8");
        child.stdout.on("data", (chunk) => out += chunk);
        child.on("spawn", () => order.push("spawn"));
        child.on("exit", (code) => order.push("exit " + code));
        child.on("close", (code) => {
            Assert.strictEqual(out.replace(/\r/g, ""), "x1\nx2\n");
            Assert.strictEqual(order.join(), "spawn,exit 0");
            Assert.strictEqual(child.exitCode, 0);
            next();
        });
        child.stdin.write("x1\n");
        child.stdin.end("x2\n");
    }, 5000);

    Tests.registerAsync("Node.child_process.spawn(), a program that isn't there", function(next) {
        spawn("nidium-not-there", ["a"]).on("error", (error) => {
            Assert.strictEqual(error.code, "ENOENT");
            Assert.strictEqual(error.syscall, "spawn nidium-not-there");
            Assert.strictEqual(error.path, "nidium-not-there");
            next();
        });
    }, 5000);

    Tests.registerAsync("Node.child_process, kill() and timeout", function(next) {
        const command = windows ? ["ping", ["-n", "30", "127.0.0.1"]] : ["sleep", ["30"]];
        const child = spawn(...command);

        child.on("exit", (code, signal) => {
            Assert.strictEqual(code, null);
            Assert.strictEqual(signal, "SIGTERM");
            execFile(...command, { timeout: 50 }, (error) => {
                Assert.strictEqual(error.killed, true);
                next();
            });
        });
        Assert.strictEqual(child.kill(), true);
    }, 5000);

    Tests.register("Node.child_process, the ones that wait", function() {
        Assert.strictEqual(execSync("echo a", { encoding: "utf8" }).trim(), "a");

        const result = spawnSync(windows ? "findstr" : "cat", windows ? ["y"] : [], { input: "yes\n" });

        Assert.strictEqual(result.status, 0);
        Assert.strictEqual(result.stdout.toString().trim(), "yes");
        try {
            execFileSync("nidium-not-there");
            Assert(false, "didn't throw");
        } catch (error) {
            Assert.strictEqual(error.code, "ENOENT");
        }
    });

    Tests.register("Node.child_process, env and cwd", function() {
        const out = execSync(windows ? "echo %NIDIUM_A%& cd" : "echo $NIDIUM_A; pwd",
            { env: { ...process.env, NIDIUM_A: "one" }, cwd: windows ? "C:\\" : "/", encoding: "utf8" });

        Assert.strictEqual(out.replace(/\r/g, "").trim(), windows ? "one\nC:\\" : "one\n/");
    });
}
