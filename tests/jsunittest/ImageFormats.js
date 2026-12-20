/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// The formats an Image decodes, from files (no tests server) : images/ has the same
// picture in each one, 32 by 32, its left half (220, 40, 40) and its right half (40, 60, 220).
// On Linux the decoders are libraries nidium is built with (libpng, libjpeg-turbo, libwebp).

(function() {

// What a lossy format gives is close to the color, not the color
const FORMATS = [
    ["PNG", "colors.png", 1],
    ["JPEG", "colors.jpg", 12],
    ["WebP (lossless)", "colors.webp", 1],
    ["WebP (lossy)", "colors-lossy.webp", 12]
];

function near(actual, expected, tolerance, msg) {
    for (var i = 0; i < 3; i++) {
        Assert(Math.abs(actual[i] - expected[i]) <= tolerance,
            msg + " : expected " + expected + " but got " + Array.from(actual));
    }
}

FORMATS.forEach(function([name, file, tolerance]) {
    Tests.registerAsync("Image decodes " + name, function(next) {
        var img = new Image();

        img.onerror = function(ev) {
            throw new Error(name + " isn't decoded : " + ev.error);
        };
        img.onload = function() {
            Assert.equal(img.width, 32);
            Assert.equal(img.height, 32);

            // A surface of 32 pixels, whatever the display is
            var canvas = new Canvas(32, 32);
            var ctx = canvas.getContext("2d", { surfaceSize: { width: 32, height: 32 } });
            ctx.drawImage(img, 0, 0, 32, 32);

            near(ctx.getImageData(8, 16, 1, 1).data, [220, 40, 40], tolerance, name + ", left half");
            near(ctx.getImageData(24, 16, 1, 1).data, [40, 60, 220], tolerance, name + ", right half");
            next();
        };
        img.src = "images/" + file;
    }, 2000);
});

// A picture is decoded on a worker before its "load", and waits to be drawn within a share of
// window.cacheBudget (Image.cpp, DecodedAhead) : over it the oldest goes, and is decoded when drawn.
// Six pictures of 1 MB under the smallest budget (2 MB of them wait), drawn once all are loaded.
Tests.registerAsync("Image decoded ahead, more than wait for their draw", function(next) {
    var budget = window.cacheBudget, colors = [], images = [], loaded = 0;

    window.cacheBudget = 1; // its minimum, 8 MB

    for (var i = 0; i < 6; i++) {
        var color = [40 * i, 255 - 40 * i, (90 * i) % 256];
        var canvas = new Canvas(512, 512);
        var ctx = canvas.getContext("2d", { surfaceSize: { width: 512, height: 512 } });

        ctx.fillStyle = "rgb(" + color.join(",") + ")";
        ctx.fillRect(0, 0, 512, 512);

        var base64 = canvas.toDataURL().split(",")[1], binary = atob(base64);
        var bytes = new Uint8Array(binary.length);

        for (var j = 0; j < binary.length; j++) {
            bytes[j] = binary.charCodeAt(j);
        }

        var img = new Image();

        colors.push(color);
        images.push(img);
        img.onerror = function(ev) {
            window.cacheBudget = budget;
            throw new Error("Not decoded : " + ev.error);
        };
        img.onload = function() {
            if (++loaded < 6) {
                return;
            }

            try {
                var target = new Canvas(8, 8);
                var tctx = target.getContext("2d", { surfaceSize: { width: 8, height: 8 } });

                images.forEach(function(picture, index) {
                    Assert.equal(picture.width, 512);
                    tctx.drawImage(picture, 0, 0, 8, 8);
                    near(tctx.getImageData(4, 4, 1, 1).data, colors[index], 1, "picture " + index);
                });
            } finally {
                window.cacheBudget = budget;
            }
            next();
        };
        img.src = bytes.buffer;
    }
}, 4000);

})();
