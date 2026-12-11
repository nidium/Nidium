/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import OS from "OS";

// A native module : a shared library made with NIDIUM_JS_REGISTER_MODULE()
Tests.registerAsync("Modules.libHello", function(next) {
    import("./libhello" + (OS.platform == "mac" ? ".dylib" : ".so")).then(function(lh) {
        var h = new lh.hello("hello");
        var ret = h.foobar(666);
        Assert.equal(ret, undefined);
        next();
    });
});

