/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.registerAsync("Image.src", function(next) {
    var img = new Image();
    Assert(img.width == 0);
    Assert(img.height == 0);
    Assert(img.src == "");

    img.addEventListener("load", function() {
        // XXX : Should be tested in another test ?
        Assert(this.width == 32);
        Assert(this.height == 32);
        //Assert(this.src != "");

        next();
    });

    img.addEventListener("error", function(ev) {
        throw new Error("Error happened during image loading : " + ev.error);
    });

    img.src = HTTP_TEST_URL + "/image";
}, 2000);

Tests.registerAsync("Image.src (onload property)", function(next) {
    var img = new Image();

    img.onload = function() {
        next();
    };

    img.onerror = function(ev) {
        throw new Error("Error happened during image loading : " + ev.error);
    };

    img.src = HTTP_TEST_URL + "/image";
}, 2000);

Tests.registerAsync("Image.src (non existent file)", function(next) {
    var img = new Image();

    img.addEventListener("load", function() {
        throw new Error("Got load event but image loaded is invalid");
    });

    img.addEventListener("error", function(ev) {
        next();
    });

    img.src = HTTP_TEST_URL + "/this_file_does_not_exists.png";
}, 2000);

Tests.registerAsync("Image.src (invalid file)", function(next) {
    var img = new Image();

    img.addEventListener("load", function() {
        throw new Error("Got load event but image loaded is invalid");
    });

    img.addEventListener("error", function(ev) {
        next();
    });

    img.src = HTTP_TEST_URL + "/hello";
}, 2000);

// What a src does to the one before it (each a bug until 2026-12-20)
(function() {
    var png = __dirname + "images/colors.png", jpg = __dirname + "images/colors.jpg";

    Tests.registerAsync("Image.src set from its load listener loads", function(next) {
        var img = new Image(), loads = 0;

        img.onload = function() {
            if (++loads == 1) {
                // The stream that ended was deleted after this listener : the one of this src
                img.src = jpg;
                return;
            }
            Assert.equal(loads, 2);
            next();
        };
        img.onerror = function(ev) {
            throw new Error("Error : " + ev.error);
        };
        img.src = png;
    }, 3000);

    Tests.registerAsync("Image.src changed while loading : only the last one loads", function(next) {
        var img = new Image(), loads = 0;

        img.onload = function() {
            loads++;
        };
        img.src = HTTP_TEST_URL + "/image";
        img.src = png;

        setTimeout(function() {
            // The first load ended late and gave its picture instead
            Assert.equal(loads, 1, "load events");
            Assert.equal(img.src.indexOf("colors.png") != -1, true, "src : " + img.src);
            next();
        }, 1500);
    }, 3000);

    Tests.registerAsync("Image.src : an invalid path, then another src", function(next) {
        var img = new Image(), thrown = false;

        try {
            // Out of the directory of the application : no stream is made for it
            img.src = "/etc/hosts";
        } catch (e) {
            thrown = true;
        }
        Assert.equal(thrown, true, "an invalid path throws");

        // The path of the invalid one was deleted again here : a double free
        img.onload = function() {
            next();
        };
        img.src = png;
    }, 3000);

    Tests.registerAsync("Image.src : a second picture replaces the first", function(next) {
        var img = new Image(), loads = 0, first = 0;

        img.onload = function() {
            if (++loads == 1) {
                first = img.width;
                img.src = jpg;
                return;
            }
            Assert.equal(img.width, first, "the same picture as a JPEG");
            next();
        };
        img.src = png;
    }, 3000);
})();
