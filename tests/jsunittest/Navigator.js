/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.register("navigator.language", function() {
    // A tag of BCP 47 : "fr-FR", "zh-Hans-CN", "en"
    Assert(/^[a-z]{2,3}(-[A-Za-z0-9]+)*$/.test(navigator.language), navigator.language);
    Assert.deepEqual(navigator.languages, [navigator.language]);
    Assert.equal(navigator.language, new Intl.Locale(navigator.language).toString());
});

Tests.register("navigator.platform", function() {
    const names = { darwin: "MacIntel", win32: "Win32", linux: "Linux x86_64", ios: "iPhone" };

    Assert.equal(navigator.platform, names[process.platform]);
    Assert.equal(navigator.maxTouchPoints, process.platform == "ios" ? 5 : 0);
});
