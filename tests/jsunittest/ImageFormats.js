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

})();
