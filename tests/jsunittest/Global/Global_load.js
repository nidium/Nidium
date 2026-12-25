/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import OS from "OS";

// load() runs a classic script in the global scope
Tests.register("Global.load",  function() {
	load('Global/dummy.js');
	Assert.equal(dummyFilename(), __dirname + 'dummy.js');
});

// (git makes a file of the link on Windows, unless it's allowed to make some)
if (OS.platform != "windows") {
	Tests.register("Global.load symlink",  function() {
		load('Global/dummy_symlink.js');
		Assert.equal(dummyFilename(), __dirname + 'dummy_symlink.js');
	});
}

Tests.registerAsync("Global.import (utf8)", function(next) {
    import("./utf8.js").then(function(m) {
        Assert.strictEqual(m.default, "héllo → \u{1F419}");
        next();
    });
});

Tests.register("Global.require doesn't exist", function() {
    Assert.strictEqual(typeof require, "undefined");
});
