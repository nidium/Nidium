/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.register("window.__nidium__", function() {
    const nidium = window.__nidium__;

    Assert.equal(typeof nidium, "object");
    /* The bare global and the property of the window are the same object */
    Assert.equal(nidium, globalThis.__nidium__);

    Assert.equal(typeof nidium.version, "string");
    Assert.notEqual(nidium.version.indexOf("."), -1, nidium.version);

    /* The commit it was built from (NIDIUM_BUILD, src/CMakeLists.txt) */
    Assert.equal(typeof nidium.build, "string");
    Assert.equal(nidium.build.length, 40, nidium.build);
    /* revision is the same value, and is documented as such */
    Assert.equal(nidium.revision, nidium.build);

    /* What navigator.language reads */
    Assert.equal(nidium.language, navigator.language);
});

Tests.register("window.__nidium__ is read only", function() {
    const nidium = window.__nidium__;

    for (const name of ["version", "build", "revision", "language"]) {
        const before = nidium[name];

        /* The suites are modules, so they are strict : an assignment throws */
        Assert.throws(() => { nidium[name] = "changed"; }, name);
        Assert.equal(nidium[name], before, name);

        const prop = Object.getOwnPropertyDescriptor(nidium, name);
        Assert.equal(prop.writable, false, name);
        Assert.equal(prop.configurable, false, name);
        Assert.equal(prop.enumerable, true, name);
    }
});

Tests.register("window.__nidium__.profile", function() {
    const profile = window.__nidium__.profile;

    Assert.equal(typeof profile, "object");
    Assert.equal(typeof profile.enabled, "boolean");
    Assert.equal(typeof profile.begin, "function");
    Assert.equal(typeof profile.end, "function");

    /* Without NIDIUM_NATIVE_PROFILE nothing is timed, and the two are still callable */
    profile.begin("a test");
    profile.end();
});
