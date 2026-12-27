/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import os from "node:os";
import OS from "OS";
import process from "node:process";

Tests.register("Node.os", function() {
    const windows = OS.platform == "windows";

    Assert.strictEqual(os.platform(), process.platform);
    Assert.strictEqual(os.EOL, windows ? "\r\n" : "\n");
    Assert.strictEqual(os.arch(), process.arch);
    Assert(os.hostname().length > 0);
    Assert(os.homedir().length > 0);
    Assert(!/.[/\\]$/.test(os.tmpdir()), os.tmpdir());
    Assert(os.totalmem() > os.freemem() && os.freemem() > 0);
    Assert(os.uptime() > 0);
    Assert.strictEqual(os.cpus().length > 0, true);
    Assert(os.cpus()[0].times.idle >= 0);
    Assert.strictEqual(os.loadavg().length, 3);
    Assert(["BE", "LE"].includes(os.endianness()));
    Assert(os.availableParallelism() >= 1);
    if (OS.platform != "ios") {                   // (the simulator has no user)
        Assert.strictEqual(os.userInfo().homedir.length > 0, true);
    }
    Assert.strictEqual(os.constants.signals.SIGKILL, 9);
    Assert.strictEqual(typeof os.networkInterfaces(), "object");
});
