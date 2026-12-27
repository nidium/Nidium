/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

import OS from "OS";

// A native module : a shared library made with NIDIUM_JS_REGISTER_MODULE() (hello.cpp), which
// is linked with the executable when it's imported. Not in the list of suites : build it first,
//   cmake --build --preset release --target hello-module
//   nidium-server unittests.js --file Modules/Modules_libHello.js
//   nidium unittests.nml --frontend --file=Modules/Modules_libHello.js
Tests.registerAsync("Modules.libHello", function(next) {
    import("./libhello" + (OS.platform == "mac" ? ".dylib" : ".so")).then(function(lh) {
        var h = new lh.hello("hello");
        var ret = h.foobar(666);
        Assert.equal(ret, undefined);
        Assert.equal(h.cwd().replace(/\/$/, ""), process.cwd().replace(/\\/g, "/"), "A class of nidium called by the module");
        h.keep(function() { return 42; });
        Assert.equal(h.call(), 42, "A function kept by the module (a JSHeap)");
        next();
    });
});

