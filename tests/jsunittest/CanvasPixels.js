/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Check the colors of some pixels, unlike Canvas.js which needs reference screenshots.

import OS from "OS";

(function() {

const TRANSPARENT = [0, 0, 0, 0], BLACK = [0, 0, 0, 255], WHITE = [255, 255, 255, 255];
const RED = [255, 0, 0, 255], GREEN = [0, 255, 0, 255], BLUE = [0, 0, 255, 255];

// Pixels are read in device pixels, everything else is in logical ones
const RATIO = window.devicePixelRatio;

function create(width, height) {
    return new Canvas(width || 100, height || 100).getContext("2d");
}

function pixel(ctx, x, y) {
    return Array.from(ctx.getImageData(x * RATIO, y * RATIO, 1, 1).data);
}

function assertColor(actual, expected, msg) {
    for (var i = 0; i < 4; i++) {
        Assert(Math.abs(actual[i] - expected[i]) <= 3,
            msg + " : expected " + expected + " but got " + actual);
    }
}

function assertPixel(ctx, x, y, expected, msg) {
    assertColor(pixel(ctx, x, y), expected, (msg || "pixel") + " at " + x + "x" + y);
}

// Size of the area that isn't transparent
function inkBounds(ctx, width, height) {
    var w = width * RATIO, h = height * RATIO, data = ctx.getImageData(0, 0, w, h).data;
    var b = {left: w, top: h, right: 0, bottom: 0};
    for (var y = 0; y < h; y++) {
        for (var x = 0; x < w; x++) {
            if (data[(y * w + x) * 4 + 3] > 64) {
                b.left = Math.min(b.left, x); b.right = Math.max(b.right, x);
                b.top = Math.min(b.top, y); b.bottom = Math.max(b.bottom, y);
            }
        }
    }
    for (var i in b) b[i] /= RATIO;
    return b;
}

// Load an image from a list of rows of [r, g, b]
function loadImage(rows, callback) {
    var width = rows[0].length, height = rows.length, stride = (width * 3 + 3) & ~3;
    var bmp = new DataView(new ArrayBuffer(54 + stride * height));

    bmp.setUint16(0, 0x424D);
    bmp.setUint32(2, bmp.byteLength, true);
    bmp.setUint32(10, 54, true);
    bmp.setUint32(14, 40, true);
    bmp.setInt32(18, width, true);
    bmp.setInt32(22, height, true);
    bmp.setUint16(26, 1, true);
    bmp.setUint16(28, 24, true);
    rows.forEach(function(row, y) {
        row.forEach(function(color, x) {
            for (var c = 0; c < 3; c++) {
                bmp.setUint8(54 + (height - 1 - y) * stride + x * 3 + c, color[2 - c]);
            }
        });
    });

    var file = new File("canvas_pixels_test.bmp");
    file.openSync("w+");
    file.writeSync(bmp.buffer);
    file.closeSync();

    var img = new Image();
    img.onload = function() {
        file.rm();
        callback(img);
    };
    img.onerror = function(ev) {
        throw new Error("Failed to load the image : " + ev.error);
    };
    img.src = "canvas_pixels_test.bmp";
}

// Call |callback| with a function that returns the color of a pixel of the window
function readScreen(callback) {
    // The first call only enables the readback
    document.getScreenData();
    setTimeout(function() {
        var screen = document.getScreenData();
        callback(function(x, y) {
            var i = (y * RATIO * screen.width + x * RATIO) * 4;
            return Array.from(screen.data.slice(i, i + 4));
        });
    }, 150);
}

Tests.register("Canvas2D rectangles", function() {
    var ctx = create();

    assertPixel(ctx, 50, 50, TRANSPARENT, "new canvas");
    ctx.fillStyle = "red";
    ctx.fillRect(10, 10, 80, 80);
    ctx.clearRect(20, 20, 20, 20);
    ctx.strokeStyle = "blue";
    ctx.lineWidth = 4;
    ctx.strokeRect(50, 50, 20, 20);

    assertPixel(ctx, 5, 5, TRANSPARENT);
    assertPixel(ctx, 15, 15, RED);
    assertPixel(ctx, 30, 30, TRANSPARENT);
    assertPixel(ctx, 50, 60, BLUE);
    assertPixel(ctx, 60, 60, RED);
});

Tests.register("Canvas2D globalCompositeOperation", function() {
    var ctx = create();

    Assert.equal(ctx.globalCompositeOperation, "source-over");

    [["lighten", [200, 100, 50, 255]], ["darken", [100, 50, 25, 255]], ["multiply", [78, 20, 5, 255]]].forEach(function(test) {
        ctx.globalCompositeOperation = "source-over";
        ctx.fillStyle = "rgb(200, 50, 25)";
        ctx.fillRect(0, 0, 50, 50);
        ctx.globalCompositeOperation = test[0];
        Assert.equal(ctx.globalCompositeOperation, test[0]);
        ctx.globalCompositeOperation = "unknown";
        Assert.equal(ctx.globalCompositeOperation, test[0], "a name it doesn't know");
        ctx.fillStyle = "rgb(100, 100, 50)";
        ctx.fillRect(0, 0, 50, 50);
        assertPixel(ctx, 20, 20, test[1], test[0]);
    });

    ctx.save();
    ctx.globalCompositeOperation = "copy";
    ctx.restore();
    Assert.equal(ctx.globalCompositeOperation, "multiply");
});

Tests.register("Canvas2D fillStyle that isn't one", function() {
    var ctx = create(), gradient = ctx.createLinearGradient(0, 0, 100, 0);

    gradient.addColorStop(0, "red");
    gradient.addColorStop(1, "red");
    ctx.fillStyle = gradient;
    ctx.fillStyle = undefined;
    ctx.fillStyle = {};
    Assert(ctx.fillStyle === gradient, "the one it had");
    ctx.fillRect(0, 0, 20, 20);
    assertPixel(ctx, 10, 10, RED);
});

// The size was compared with the one in pixels : on a display with a ratio of 2, twice the size changed nothing
Tests.registerAsync("WebGL canvas made as big as its pixels were", function(next) {
    var canvas = new Canvas(40, 30), gl = canvas.getContext("webgl");

    if (gl.drawingBufferWidth === undefined) {
        // The WebGL of 2016 doesn't tell
        next();
        return;
    }

    document.canvas.add(canvas);
    requestAnimationFrame(function() {
        Assert.equal(gl.drawingBufferWidth, 40 * RATIO);
        canvas.width = 40 * RATIO;
        canvas.height = 30 * RATIO;

        requestAnimationFrame(function() {
            requestAnimationFrame(function() {
                Assert.equal(gl.drawingBufferWidth, 40 * RATIO * RATIO);
                Assert.equal(gl.drawingBufferHeight, 30 * RATIO * RATIO);
                canvas.removeFromParent();
                next();
            });
        });
    });
}, 5000);

Tests.register("Canvas2D save/restore", function() {
    var ctx = create();

    ctx.fillStyle = "red";
    ctx.save();
    ctx.fillStyle = "blue";
    ctx.shadowColor = "black";
    ctx.shadowBlur = 4;
    ctx.shadowOffsetX = 40;
    ctx.translate(50, 50);
    ctx.beginPath();
    ctx.rect(0, 0, 10, 10);
    ctx.clip();
    ctx.restore();

    ctx.fillRect(0, 0, 20, 20);
    assertPixel(ctx, 10, 10, RED);
    assertPixel(ctx, 25, 10, TRANSPARENT, "shadow");
});

Tests.register("Canvas2D shadows", function() {
    var ctx = create();

    ctx.fillStyle = "red";
    ctx.shadowColor = "blue";
    ctx.shadowBlur = 2;
    ctx.shadowOffsetX = 30;
    ctx.fillRect(10, 10, 20, 20);
    assertPixel(ctx, 20, 20, RED);
    assertPixel(ctx, 50, 20, BLUE, "shadow");
});

Tests.register("Canvas2D shadows (units, and a transformation)", function() {
    var ctx = create();

    // The offset is in units of the canvas, whatever the transformation
    ctx.scale(2, 2);
    ctx.fillStyle = "red";
    ctx.shadowColor = "blue";
    ctx.shadowBlur = 1;
    ctx.shadowOffsetX = 40;
    ctx.fillRect(5, 5, 10, 10);
    assertPixel(ctx, 20, 20, RED);
    assertPixel(ctx, 60, 20, BLUE, "shadow");
    assertPixel(ctx, 85, 20, TRANSPARENT, "after the shadow");
});

Tests.register("Canvas2D font of another system", function() {
    var ctx = create();

    // Columns stay aligned with a monospaced font the system doesn't have
    ["Consolas", "DejaVu Sans Mono", "Fira Code"].forEach(function(family) {
        ctx.font = "20px " + family;
        Assert(Math.abs(ctx.measureText("iiiiiiii").width - ctx.measureText("MMMMMMMM").width) < 0.5, family);
    });
});

Tests.register("Canvas2D drawImage (Canvas, its units)", function() {
    var canvas = new Canvas(40, 40), source = canvas.getContext("2d"), ctx = create();

    source.fillStyle = "red";
    source.fillRect(0, 0, 40, 40);
    source.fillStyle = "blue";
    source.fillRect(20, 0, 20, 40);

    // Its size is the one it has as a canvas, not the one of its pixels
    ctx.drawImage(canvas, 10, 10);
    assertPixel(ctx, 12, 12, RED, "left half");
    assertPixel(ctx, 28, 48, RED, "left half");
    assertPixel(ctx, 32, 12, BLUE, "right half");
    assertPixel(ctx, 48, 48, BLUE, "right half");
    assertPixel(ctx, 52, 20, TRANSPARENT, "on its right");
    assertPixel(ctx, 20, 52, TRANSPARENT, "under it");

    // And so is what is taken of it
    ctx = create();
    ctx.drawImage(canvas, 20, 0, 20, 40, 0, 0, 50, 50);
    assertPixel(ctx, 2, 2, BLUE, "a part");
    assertPixel(ctx, 48, 48, BLUE, "a part");
    assertPixel(ctx, 55, 20, TRANSPARENT, "out of the part");
});

Tests.register("WebGL viewport (framebuffer)", function() {
    var canvas = new Canvas(64, 64), gl = canvas.getContext("webgl");

    function program(fragment) {
        var program = gl.createProgram();

        [[gl.VERTEX_SHADER, "attribute vec2 p; varying vec2 at; void main() { at = p * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }"],
         [gl.FRAGMENT_SHADER, "precision mediump float; varying vec2 at; uniform sampler2D picture; void main() { " + fragment + " }"]
        ].forEach(function(source) {
            var shader = gl.createShader(source[0]);
            gl.shaderSource(shader, source[1]);
            gl.compileShader(shader);
            gl.attachShader(program, shader);
        });

        gl.bindAttribLocation(program, 0, "p");
        gl.linkProgram(program);
        return program;
    }

    function draw(program) {
        gl.useProgram(program);
        gl.clear(gl.COLOR_BUFFER_BIT);
        gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    }

    // The bottom left square of |size| is red, nothing else (the canvas, 64 units, seen from the bottom)
    function check(size, msg) {
        var ctx = create();
        ctx.drawImage(canvas, 0, 0, 64, 64);
        assertPixel(ctx, size - 3, 64 - size + 3, RED, "inside, " + msg);
        assertPixel(ctx, size + 3, 60, TRANSPARENT, "on its right, " + msg);
        assertPixel(ctx, 3, 64 - size - 3, TRANSPARENT, "above, " + msg);
    }

    var red = program("gl_FragColor = vec4(1.0, 0.0, 0.0, 1.0);"), show = program("gl_FragColor = texture2D(picture, at);");
    gl.clearColor(0, 0, 0, 0);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);

    var texture = gl.createTexture(), framebuffer = gl.createFramebuffer();
    gl.bindTexture(gl.TEXTURE_2D, texture);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 64, 64, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, texture, 0);

    // In a texture : its pixels
    gl.viewport(0, 0, 32, 32);
    draw(red);
    // The same one in the canvas, once the framebuffer is left : its units
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    draw(red);
    check(32, "in the canvas");
    gl.viewport(0, 0, 64, 64);
    draw(show);
    check(32, "in the texture");

    // Given before the framebuffer is bound
    gl.viewport(0, 0, 16, 16);
    gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
    draw(red);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, 64, 64);
    draw(show);
    check(16, "in the texture, given before");
    Assert.equal(gl.getError(), 0);
});

Tests.register("Canvas2D paths", function() {
    var ctx = create();

    ctx.beginPath();
    ctx.arc(50, 50, 40, 0, Math.PI * 2, false);
    ctx.fill();
    assertPixel(ctx, 50, 50, BLACK);
    assertPixel(ctx, 13, 50, BLACK);
    assertPixel(ctx, 15, 15, TRANSPARENT);
    Assert(ctx.isPointInPath(50 * RATIO, 50 * RATIO));
    Assert(!ctx.isPointInPath(15 * RATIO, 15 * RATIO));

    ctx = create();
    ctx.lineWidth = 6;
    ctx.beginPath();
    ctx.moveTo(10, 20);
    ctx.arcTo(80, 20, 80, 90, 30);
    ctx.lineTo(80, 90);
    ctx.stroke();
    assertPixel(ctx, 30, 20, BLACK, "start of arcTo");
    assertPixel(ctx, 71, 29, BLACK, "middle of arcTo");
    assertPixel(ctx, 80, 70, BLACK, "end of arcTo");
    assertPixel(ctx, 80, 20, TRANSPARENT, "corner of arcTo");
});

Tests.register("Canvas2D clip", function() {
    var ctx = create();

    ctx.save();
    ctx.translate(10, 0);
    ctx.beginPath();
    ctx.rect(20, 20, 40, 40);
    ctx.clip();
    ctx.fillRect(-10, 0, 100, 100);
    ctx.restore();
    ctx.fillStyle = "red";
    ctx.fillRect(90, 90, 10, 10);

    assertPixel(ctx, 25, 40, TRANSPARENT, "left of the clip");
    assertPixel(ctx, 35, 25, BLACK, "inside the clip");
    assertPixel(ctx, 65, 55, BLACK, "inside the clip");
    assertPixel(ctx, 75, 40, TRANSPARENT, "right of the clip");
    assertPixel(ctx, 95, 95, RED, "after restore()");
});

Tests.register("Canvas2D transformations", function() {
    var ctx = create();

    ctx.transform(2, 0, 0, 2, 10, 10);
    ctx.fillRect(0, 0, 10, 10);
    assertPixel(ctx, 28, 28, BLACK);
    assertPixel(ctx, 32, 32, TRANSPARENT);

    ctx.iTransform(2, 0, 0, 2, 10, 10);
    ctx.fillStyle = "red";
    ctx.fillRect(50, 50, 10, 10);
    assertPixel(ctx, 55, 55, RED, "after iTransform");
    assertPixel(ctx, 65, 65, TRANSPARENT, "after iTransform");
});

Tests.register("Canvas2D globalAlpha & composition", function() {
    var ctx = create();

    ctx.globalAlpha = 0.5;
    ctx.fillStyle = "red";
    ctx.fillRect(0, 0, 50, 50);
    assertPixel(ctx, 25, 25, [255, 0, 0, 127]);

    ctx.globalAlpha = 1;
    ctx.globalCompositeOperation = "destination-over";
    ctx.fillStyle = "blue";
    ctx.fillRect(0, 0, 100, 100);
    assertPixel(ctx, 25, 25, [127, 0, 128, 255]);
    assertPixel(ctx, 75, 75, BLUE);
});

Tests.register("Canvas2D gradients", function() {
    var ctx = create();
    var gradient = ctx.createLinearGradient(0, 0, 100, 0);

    gradient.addColorStop(0, "red");
    gradient.addColorStop(1, "blue");
    ctx.fillStyle = gradient;
    ctx.fillRect(0, 0, 100, 50);
    ctx.beginPath();
    ctx.rect(0, 50, 100, 50);
    ctx.fill();

    [25, 75].forEach(function(y) {
        assertPixel(ctx, 0, y, RED);
        assertPixel(ctx, 50, y, [127, 0, 127, 255]);
        assertPixel(ctx, 99, y, BLUE);
    });
});

Tests.register("Canvas2D text", function() {
    var width, left = create(200, 100);

    left.fontSize = 20;
    left.fillText("Nidium", 100, 50);
    left = inkBounds(left, 200, 100);

    ["center", "right"].forEach(function(align) {
        ["fillText", "strokeText"].forEach(function(method) {
            var ctx = create(200, 100);
            ctx.fontSize = 20;
            ctx.textAlign = align;
            ctx[method]("Nidium", 100, 50);
            width = ctx.measureText("Nidium").width;
            var shift = left.left - inkBounds(ctx, 200, 100).left;
            Assert(Math.abs(shift - (align == "center" ? width / 2 : width)) < 1.5,
                method + " " + align + " : moved by " + shift + ", width is " + width);
        });
    });

    Assert(left.bottom > 45 && left.bottom < 53, "Unexpected baseline " + left.bottom);
});

Tests.register("Canvas2D breakText", function() {
    var ctx = create();
    ctx.fontSize = 14;

    var lines = ctx.breakText("héhé été naïve déjà", 40).lines;
    Assert(lines.length > 1, "Text should be on several lines");
    Assert.equal(lines.join(""), "héhé été naïve déjà");
});

// A word that went past the width stayed on its line until 2026-12-20
Tests.register("Canvas2D breakText, no line wider than the width", function() {
    var ctx = create();
    ctx.fontSize = 13;

    var text = "Edit greeting.nc (the count stays), the nss of index.nml, or app.js (a reload). Hellos: 0";
    [400, 300, 120, 60].forEach(function(width) {
        var lines = ctx.breakText(text, width).lines;
        Assert.equal(lines.join(""), text, "nothing lost at " + width);
        lines.forEach(function(line) {
            Assert(ctx.measureText(line.trim()).width <= width, width + " : \"" + line + "\" is too wide");
        });
    });
    // A word longer than the width stays on its line
    var lines = ctx.breakText("a unbreakablewordthatislong b", 40).lines;
    Assert.equal(lines.length, 3);
    Assert.equal(lines[1].trim(), "unbreakablewordthatislong");
});

Tests.register("Canvas2D drawImage (Canvas)", function() {
    var canvas = new Canvas(20, 20), source = canvas.getContext("2d"), ctx = create();

    source.fillStyle = "red";
    source.fillRect(0, 0, 20, 20);
    ctx.drawImage(canvas, 10, 10, 50, 50);
    assertPixel(ctx, 30, 30, RED);
    assertPixel(ctx, 70, 70, TRANSPARENT);
});

Tests.register("Canvas2D arc & arcTo (fractional coordinates)", function() {
    var ctx = create();

    // In a scaled canvas the coordinates are all below 1
    ctx.scale(100, 100);
    ctx.beginPath();
    ctx.arc(0.5, 0.5, 0.4, 0, Math.PI * 2, false);
    ctx.fill();
    assertPixel(ctx, 50, 50, BLACK);
    assertPixel(ctx, 13, 50, BLACK);
    assertPixel(ctx, 87, 50, BLACK);
    assertPixel(ctx, 4, 4, TRANSPARENT);

    ctx = create();
    ctx.scale(100, 100);
    ctx.beginPath();
    ctx.moveTo(0.1, 0.1);
    ctx.arcTo(0.9, 0.1, 0.9, 0.9, 0.4);
    ctx.lineTo(0.9, 0.9);
    ctx.lineTo(0.1, 0.9);
    ctx.fill();
    assertPixel(ctx, 50, 50, BLACK);
    // The corner is rounded
    assertPixel(ctx, 88, 12, TRANSPARENT);
});

Tests.register("Canvas2D fillText (fractional coordinates)", function() {
    var a = create(200, 100), b = create(200, 100);

    a.fontSize = b.fontSize = 40;
    a.fillText("Nidium", 20, 50);
    b.fillText("Nidium", 20.5, 50.5);

    // In logical pixels
    var ba = inkBounds(a, 200, 100), bb = inkBounds(b, 200, 100);

    if (RATIO == 2) {
        // Half a logical pixel is a device pixel
        Assert.equal(bb.top - ba.top, 0.5, "text not moved down by half a pixel");
        Assert.equal(bb.left - ba.left, 0.5, "text not moved right by half a pixel");
    }
});

Tests.register("Canvas2D putImageData", function() {
    var ctx = create();
    var img = ctx.createImageData(20, 20);

    for (var i = 0; i < img.data.length; i += 4) {
        img.data[i]     = 255;
        img.data[i + 3] = 255;
    }

    ctx.putImageData(img, 0, 0);
    assertPixel(ctx, 4, 4, RED);
    assertPixel(ctx, 40, 40, TRANSPARENT);

    Assert.throws(function() { ctx.putImageData({width: 4000, height: 4000, data: img.data}, 0, 0); });
});

Tests.register("Canvas2D getImageData (invalid size)", function() {
    var ctx = create();

    Assert.throws(function() { ctx.getImageData(0, 0, -5, 3); });
    Assert.throws(function() { ctx.getImageData(0, 0, 0, 3); });
});

Tests.registerAsync("Canvas2D drawImage & patterns", function(next) {
    var R = [255, 0, 0], B = [0, 0, 255];

    loadImage([[R, R, B, B], [R, R, B, B], [R, R, B, B], [R, R, B, B]], function(img) {
        var ctx = create();
        ctx.imageSmoothingEnabled = false;
        ctx.drawImage(img, 0, 0, 40, 40);
        ctx.drawImage(img, 2, 0, 2, 4, 50, 0, 40, 40);
        assertPixel(ctx, 10, 20, RED);
        assertPixel(ctx, 30, 20, BLUE);
        assertPixel(ctx, 55, 20, BLUE, "part of an image");

        ctx = create();
        ctx.imageSmoothingEnabled = false;
        ctx.scale(5, 5);
        ctx.fillStyle = ctx.createPattern(img, "repeat-x");
        ctx.fillRect(0, 0, 20, 20);
        assertPixel(ctx, 5, 10, RED, "repeat-x");
        assertPixel(ctx, 15, 10, BLUE, "repeat-x");
        assertPixel(ctx, 85, 10, RED, "repeat-x");
        assertPixel(ctx, 5, 50, TRANSPARENT, "repeat-x");

        ctx = create();
        ctx.shadowColor = "lime";
        ctx.shadowBlur = 1;
        ctx.shadowOffsetX = 50;
        ctx.drawImage(img, 0, 0, 40, 40);
        assertPixel(ctx, 20, 10, pixel(ctx, 20, 30), "image with a shadow");
        assertPixel(ctx, 70, 20, GREEN, "shadow of an image");
        next();
    });
}, 2000);

Tests.registerAsync("WebGL texImage2D (Image)", function(next) {
    var R = [255, 0, 0], G = [0, 255, 0], B = [0, 0, 255];

    // Higher than large, with a distinct color at the top and at the bottom
    loadImage([[R, R], [G, G], [G, G], [G, G], [G, G], [B, B]], function(img) {
        var canvases = [false, true].map(function(flip, i) {
            var canvas = new Canvas(60, 60), gl = canvas.getContext("webgl");
            var program = gl.createProgram();
            var shader = function(type, source) {
                var shader = gl.createShader(type);
                gl.shaderSource(shader, source);
                gl.compileShader(shader);
                gl.attachShader(program, shader);
            };

            canvas.position = "absolute";
            canvas.left = 10 + i * 100;
            canvas.top = 10;
            document.canvas.add(canvas);

            gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
            gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, flip);
            gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, img);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
            // Its size isn't a power of two : WebGL 1 only draws such a texture when it isn't repeated
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

            // Skia uses another GL context, which must not disturb this one
            var ctx = create();
            ctx.fillRect(0, 0, 10, 10);
            assertPixel(ctx, 5, 5, BLACK);

            shader(gl.VERTEX_SHADER, "attribute vec2 pos; varying vec2 coord;" +
                "void main() { coord = pos * 0.5 + 0.5; gl_Position = vec4(pos, 0.0, 1.0); }");
            shader(gl.FRAGMENT_SHADER, "precision mediump float; uniform sampler2D tex; varying vec2 coord;" +
                "void main() { gl_FragColor = texture2D(tex, coord); }");
            gl.linkProgram(program);
            gl.useProgram(program);

            gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
            gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
            gl.enableVertexAttribArray(gl.getAttribLocation(program, "pos"));
            gl.vertexAttribPointer(gl.getAttribLocation(program, "pos"), 2, gl.FLOAT, false, 0, 0);
            gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
            Assert.equal(gl.getError(), 0, "Unexpected GL error");

            return canvas;
        });

        readScreen(function(screen) {
            canvases.forEach(function(canvas) { canvas.removeFromParent(); });

            // The first row of a texture is at the bottom
            assertColor(screen(40, 65), RED, "bottom");
            assertColor(screen(40, 40), GREEN, "middle");
            assertColor(screen(40, 15), BLUE, "top");
            assertColor(screen(140, 65), BLUE, "bottom, flipped");
            assertColor(screen(140, 40), GREEN, "middle, flipped");
            assertColor(screen(140, 15), RED, "top, flipped");
            next();
        });
    });
}, 3000);

// Draw a texture (or a point) on the whole canvas
function createWebGL(left, fragment, vertex) {
    var canvas = new Canvas(60, 60), gl = canvas.getContext("webgl");
    var program = gl.createProgram();

    canvas.position = "absolute";
    canvas.left = left;
    canvas.top = 10;
    document.canvas.add(canvas);

    [[gl.VERTEX_SHADER, vertex || "attribute vec2 pos; varying vec2 coord;" +
        "void main() { coord = pos * 0.5 + 0.5; gl_Position = vec4(pos, 0.0, 1.0); }"],
     [gl.FRAGMENT_SHADER, fragment || "precision mediump float; uniform sampler2D tex; varying vec2 coord;" +
        "void main() { gl_FragColor = texture2D(tex, coord); }"]].forEach(function(source) {
        var shader = gl.createShader(source[0]);
        gl.shaderSource(shader, source[1]);
        gl.compileShader(shader);
        gl.attachShader(program, shader);
    });
    gl.linkProgram(program);
    gl.useProgram(program);

    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(gl.getAttribLocation(program, "pos"));
    gl.vertexAttribPointer(gl.getAttribLocation(program, "pos"), 2, gl.FLOAT, false, 0, 0);

    var texture = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, texture);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);

    return {canvas: canvas, gl: gl, texture: texture, program: program};
}

Tests.registerAsync("WebGL texture formats", function(next) {
    // The canvas is opaque : show the alpha of the texture in the blue channel
    var fragment = "precision mediump float; uniform sampler2D tex; varying vec2 coord;" +
        "void main() { vec4 c = texture2D(tex, coord); gl_FragColor = vec4(c.r, c.g, c.a, 1.0); }";
    var formats = [
        ["LUMINANCE", [128], [128, 128, 255, 255]],
        ["ALPHA", [128], [0, 0, 128, 255]],
        ["LUMINANCE_ALPHA", [128, 64], [128, 128, 64, 255]],
        ["RGB", [10, 20, 30], [10, 20, 255, 255]],
        ["RGBA", [10, 20, 30, 40], [10, 20, 40, 255]]
    ];
    var canvases = formats.map(function(format, i) {
        var ctx = createWebGL(10 + i * 70, fragment), gl = ctx.gl;

        gl.texImage2D(gl.TEXTURE_2D, 0, gl[format[0]], 1, 1, 0, gl[format[0]],
            gl.UNSIGNED_BYTE, new Uint8Array(format[1]));
        gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
        Assert.equal(gl.getError(), 0, format[0] + " : unexpected GL error");
        return ctx.canvas;
    });

    readScreen(function(screen) {
        canvases.forEach(function(canvas) { canvas.removeFromParent(); });
        formats.forEach(function(format, i) {
            assertColor(screen(40 + i * 70, 40), format[2], format[0]);
        });
        next();
    });
}, 3000);

Tests.registerAsync("WebGL points & lines", function(next) {
    var ctx = createWebGL(10, "precision mediump float;" +
        "void main() { gl_FragColor = vec4(gl_PointCoord.x < 0.5 ? 1.0 : 0.0, 0.0, 1.0, 1.0); }",
        "attribute vec2 pos; void main() { gl_PointSize = 40.0; gl_Position = vec4(pos * 0.0, 0.0, 1.0); }");
    var gl = ctx.gl;

    gl.drawArrays(gl.POINTS, 0, 1);
    gl.lineWidth(4);
    gl.drawArrays(gl.LINES, 0, 2);
    Assert.equal(gl.getError(), 0, "Unexpected GL error");

    readScreen(function(screen) {
        ctx.canvas.removeFromParent();

        assertColor(screen(40 - 14 / RATIO, 40), [255, 0, 255, 255], "left of the point");
        assertColor(screen(40 + 14 / RATIO, 40), BLUE, "right of the point");
        next();
    });
}, 3000);

Tests.registerAsync("WebGL render to texture", function(next) {
    var ctx = createWebGL(10), gl = ctx.gl;

    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 4, 4, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    gl.bindFramebuffer(gl.FRAMEBUFFER, gl.createFramebuffer());
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, ctx.texture, 0);
    gl.clearColor(0, 1, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    Assert.equal(gl.getError(), 0, "Unexpected GL error");

    readScreen(function(screen) {
        ctx.canvas.removeFromParent();
        assertColor(screen(40, 40), GREEN, "texture");
        next();
    });
}, 3000);

// Each context has its own state, depth buffer and antialiased surface
Tests.registerAsync("WebGL contexts", function(next) {
    var vertex = "attribute vec2 pos; uniform float z;" +
        "void main() { gl_Position = vec4(pos, z, 1.0); }";
    var fragment = "precision mediump float; uniform vec4 color;" +
        "void main() { gl_FragColor = color; }";
    var first = createWebGL(10, fragment, vertex);
    var second = createWebGL(110, fragment, vertex);
    var resized = createWebGL(210, fragment, vertex);
    var translucent = createWebGL(310, fragment, vertex);
    var canvases = [first, second, resized, translucent].map(function(ctx) { return ctx.canvas; });

    var draw = function(ctx, z, color, count) {
        var gl = ctx.gl;
        gl.uniform1f(gl.getUniformLocation(ctx.program, "z"), z);
        gl.uniform4fv(gl.getUniformLocation(ctx.program, "color"), new Float32Array(color));
        gl.drawArrays(gl.TRIANGLE_STRIP, 0, count || 4);
    };

    // Calls to the two contexts, in turn
    first.gl.enable(first.gl.DEPTH_TEST);
    second.gl.clearColor(0, 0, 1, 1);
    first.gl.clearColor(1, 1, 1, 1);
    second.gl.clear(second.gl.COLOR_BUFFER_BIT);
    first.gl.clear(first.gl.COLOR_BUFFER_BIT | first.gl.DEPTH_BUFFER_BIT);
    // A triangle : the bottom left half
    draw(second, 0, [1, 0, 0, 1], 3);
    draw(first, 0, [0, 1, 0, 1]);
    // Behind
    draw(first, 0.5, [1, 0, 0, 1]);
    Assert.equal(first.gl.getParameter(first.gl.DEPTH_TEST), true);
    Assert.equal(second.gl.getParameter(second.gl.DEPTH_TEST), false);

    // The new size is the one of the next frame : what was drawn is lost
    draw(resized, 0, [1, 0, 0, 1]);
    resized.canvas.width = 80;

    draw(translucent, 0, [0, 0, 1, 1]);
    translucent.canvas.opacity = 0.5;

    [first, second, resized, translucent].forEach(function(ctx, i) {
        Assert.equal(ctx.gl.getError(), 0, "Unexpected GL error in the context " + i);
    });

    var frames = 0;
    (function frame() {
        if (++frames < 3) {
            requestAnimationFrame(frame);
            return;
        }

        resized.gl.viewport(0, 0, 80, 60);
        draw(resized, 0, [0, 1, 0, 1], 3);
        Assert.equal(resized.gl.getError(), 0, "Unexpected GL error once resized");
        check();
    })();

    var check = () => readScreen(function(screen) {
        canvases.forEach(function(canvas) { canvas.removeFromParent(); });

        assertColor(screen(40, 40), GREEN, "depth test");
        assertColor(screen(120, 60), RED, "triangle");
        assertColor(screen(160, 20), BLUE, "out of the triangle");

        // The edge goes through the middle of these pixels : some of their samples are covered
        for (var i = 10; i < 50; i += 10) {
            var color = screen(110 + i, 10 + i);
            Assert(color[0] > 40 && color[0] < 215 && color[2] > 40 && color[2] < 215,
                "The edge of the triangle isn't antialiased : " + color);
        }

        assertColor(screen(220, 60), GREEN, "resized, triangle");
        assertColor(screen(285, 15), WHITE, "resized, cleared by the new size");
        assertColor(screen(285, 60), WHITE, "resized, out of the triangle");
        // Three pixels under the edge : one pixel under it has samples out of the triangle on a display of one pixel per point
        assertColor(screen(214, 16), GREEN, "resized, top of the triangle");
        assertColor(screen(340, 40), [127, 127, 255, 255], "opacity");
        next();
    });
}, 3000);

Tests.register("WebGL getParameter", function() {
    var gl = new Canvas(10, 10).getContext("webgl");

    ["RED_BITS", "GREEN_BITS", "BLUE_BITS", "ALPHA_BITS"].forEach(function(name) {
        Assert.equal(gl.getParameter(gl[name]), 8, name);
    });
    // Minimum values of the specification
    var minimums = {DEPTH_BITS: 16, MAX_TEXTURE_SIZE: 64, MAX_VERTEX_ATTRIBS: 8,
        MAX_VERTEX_UNIFORM_VECTORS: 128, MAX_FRAGMENT_UNIFORM_VECTORS: 16, MAX_VARYING_VECTORS: 8,
        MAX_TEXTURE_IMAGE_UNITS: 8, MAX_COMBINED_TEXTURE_IMAGE_UNITS: 8, MAX_RENDERBUFFER_SIZE: 1};
    for (var name in minimums) {
        Assert(gl.getParameter(gl[name]) >= minimums[name], name + " : " + gl.getParameter(gl[name]));
    }
    ["ALIASED_POINT_SIZE_RANGE", "ALIASED_LINE_WIDTH_RANGE"].forEach(function(name) {
        Assert(gl.getParameter(gl[name])[1] >= 1, name);
    });
    Assert.equal(gl.getError(), 0, "Unexpected GL error");
});

// Message of the exception a call throws
// What follows is the binding generated from the IDL (the builds with ANGLE) : the one of the OpenGL builds
// has neither the context attributes nor what reads a context back
function generatedWebGL() {
    return typeof WebGLRenderingContext.prototype.readPixels == "function";
}

function readGL(gl, x, y) {
    var pixel = new Uint8Array(4);

    gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);

    return Array.from(pixel);
}

Tests.registerAsync("WebGL context attributes", function(next) {
    if (!generatedWebGL()) {
        next();
        return;
    }

    // The defaults of the web
    var gl = new Canvas(10, 10).getContext("webgl"), has = gl.getContextAttributes();

    Assert.equal([has.alpha, has.depth, has.stencil, has.antialias, has.premultipliedAlpha].join(),
        "true,true,false,true,true");
    Assert.equal(gl.getParameter(gl.ALPHA_BITS), 8);
    Assert.equal(gl.getParameter(gl.STENCIL_BITS), 0, "No stencil buffer unless it's asked for");
    Assert(gl.getParameter(gl.DEPTH_BITS) >= 16);
    Assert(gl.getParameter(gl.SAMPLES) > 1, "Antialiasing");

    gl = new Canvas(10, 10).getContext("webgl", { alpha: false, depth: false, stencil: true, antialias: false });
    has = gl.getContextAttributes();
    Assert.equal([has.alpha, has.depth, has.stencil, has.antialias].join(), "false,false,true,false");
    Assert.equal(gl.getParameter(gl.ALPHA_BITS), 0);
    // Mesa has no stencil buffer without a depth buffer, they are one : the context then has both
    var depthBits = gl.getParameter(gl.DEPTH_BITS);
    Assert(depthBits == 0 || (OS.platform == "linux" && depthBits == 24), "A depth buffer of " + depthBits + " bits nobody asked for");
    Assert.equal(gl.getParameter(gl.STENCIL_BITS), 8);
    Assert.equal(gl.getParameter(gl.SAMPLES), 0);
    assertColor(readGL(gl, 2, 2), [0, 0, 0, 255], "Without alpha a buffer starts opaque");

    // Without alpha what is drawn is opaque, also when the first clear doesn't write the alpha (with
    // antialiasing ANGLE left the alpha of the samples at zero)
    [true, false].forEach(function(antialias) {
        var gl = new Canvas(10, 10).getContext("webgl", { alpha: false, antialias: antialias });

        gl.colorMask(true, true, true, false);
        gl.clearColor(0, 1, 0, 0);
        gl.clear(gl.COLOR_BUFFER_BIT);
        assertColor(readGL(gl, 2, 2), [0, 255, 0, 255], "alpha: false, antialias: " + antialias);
        Assert.equal(gl.getParameter(gl.COLOR_WRITEMASK).join(), "true,true,true,false");
        Assert.equal(gl.getError(), 0);
    });

    // A drawing buffer starts with a depth of one and a stencil of zero : what is drawn first passes the
    // tests without a clear (ANGLE made a depth of zero, so nothing did), also after a resize, which
    // leaves the state of the application alone
    ["webgl", "webgl2"].forEach(function(type) {
        [true, false].forEach(function(antialias) {
            var canvas = new Canvas(10, 10);
            var gl = canvas.getContext(type, { antialias: antialias, stencil: true, surfaceSize: { width: 10, height: 10 } });
            var what = type + ", antialias: " + antialias;
            var program = gl.createProgram();

            [[gl.VERTEX_SHADER, "attribute vec4 position; void main() { gl_Position = position; }"],
             [gl.FRAGMENT_SHADER, "void main() { gl_FragColor = vec4(0.0, 1.0, 0.0, 1.0); }"]].forEach(function(source) {
                var shader = gl.createShader(source[0]);

                gl.shaderSource(shader, source[1]);
                gl.compileShader(shader);
                gl.attachShader(program, shader);
            });
            gl.bindAttribLocation(program, 0, "position");
            gl.linkProgram(program);
            gl.useProgram(program);
            gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
            gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
            gl.enableVertexAttribArray(0);
            gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);

            gl.enable(gl.DEPTH_TEST);
            gl.enable(gl.STENCIL_TEST);
            gl.stencilFunc(gl.EQUAL, 0, 0xff);
            gl.drawArrays(gl.TRIANGLES, 0, 3);
            assertColor(readGL(gl, 2, 2), [0, 255, 0, 255], "Drawn without a clear, " + what);

            gl.depthMask(false);
            gl.stencilMask(0x0f);
            gl.clearDepth(0.25);
            gl.clearStencil(3);
            gl.enable(gl.SCISSOR_TEST);
            gl.scissor(0, 0, 1, 1);
            canvas.setSurfaceSize(12, 10);
            assertColor(readGL(gl, 2, 2), [0, 0, 0, 0], "Another buffer, empty, " + what);
            gl.drawArrays(gl.TRIANGLES, 0, 3);
            assertColor(readGL(gl, 0, 0), [0, 255, 0, 255], "Drawn in the buffer of another size, " + what);
            assertColor(readGL(gl, 2, 2), [0, 0, 0, 0], "The scissor is the one of the application, " + what);
            Assert.equal([gl.getParameter(gl.DEPTH_WRITEMASK), gl.getParameter(gl.STENCIL_WRITEMASK),
                          gl.getParameter(gl.STENCIL_BACK_WRITEMASK), gl.getParameter(gl.DEPTH_CLEAR_VALUE),
                          gl.getParameter(gl.STENCIL_CLEAR_VALUE), gl.isEnabled(gl.SCISSOR_TEST)].join(),
                         "false,15,15,0.25,3,true", "The state is left as it was, " + what);
            Assert.equal(gl.getError(), 0);
        });
    });

    // On the window, over white : opaque without alpha, and colors that aren't multiplied by their alpha
    var back = new Canvas(200, 60), ctx = back.getContext("2d"), canvases = [back];

    back.position = "absolute";
    back.left = 10;
    back.top = 10;
    document.canvas.add(back);
    ctx.fillStyle = "#ffffff";
    ctx.fillRect(0, 0, 200, 60);

    [[{ alpha: false }, [1, 0, 0, 0], [255, 0, 0, 255]],
     [{ premultipliedAlpha: false }, [0.5, 0, 0, 0.5], [191, 128, 128, 255]],
     [{}, [0.5, 0, 0, 0.5], [255, 128, 128, 255]]].forEach(function(test, i) {
        var canvas = new Canvas(60, 60), gl = canvas.getContext("webgl", test[0]);

        canvas.position = "absolute";
        canvas.left = 10 + i * 70;
        canvas.top = 10;
        document.canvas.add(canvas);
        canvases.push(canvas);

        gl.clearColor(test[1][0], test[1][1], test[1][2], test[1][3]);
        gl.clear(gl.COLOR_BUFFER_BIT);
    });

    readScreen(function(screen) {
        canvases.forEach(function(canvas) { canvas.removeFromParent(); });
        assertColor(screen(40, 40), [255, 0, 0, 255], "alpha: false is opaque");
        assertColor(screen(110, 40), [191, 128, 128, 255], "premultipliedAlpha: false");
        assertColor(screen(180, 40), [255, 128, 128, 255], "premultiplied");
        next();
    });
}, 3000);

Tests.registerAsync("Canvas.toDataURL, and a WebGL canvas drawn on a 2D one", function(next) {
    // What a data: URL has : the bytes of a PNG, which an Image takes as an ArrayBuffer
    function bytesOf(url) {
        Assert.equal(url.slice(0, 22), "data:image/png;base64,");

        var binary = atob(url.slice(22)), bytes = new Uint8Array(binary.length);

        for (var i = 0; i < binary.length; i++) {
            bytes[i] = binary.charCodeAt(i);
        }

        Assert.equal(Array.from(bytes.slice(0, 4)).join(), "137,80,78,71", "A PNG");

        return bytes.buffer;
    }

    function load(buffer, callback) {
        var img = new Image();

        img.onload = function() { callback(img); };
        img.onerror = function(ev) { callback(null); };
        img.src = buffer;
    }

    Assert.equal(new Canvas(10, 10).toDataURL(), "data:,", "Nothing to read without a context");

    // A 2D canvas : red, with a blue square at its top left
    var flatCanvas = new Canvas(20, 10), flat = flatCanvas.getContext("2d");

    flat.fillStyle = "#ff0000";
    flat.fillRect(0, 0, 20, 10);
    flat.fillStyle = "#0000ff";
    flat.fillRect(0, 0, 5, 5);

    // A WebGL one : half transparent green, with an opaque blue square at its bottom left
    var canvas = new Canvas(20, 10), gl = canvas.getContext("webgl"), target = create(40, 10);

    gl.clearColor(0, 0.5, 0, 0.5);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.enable(gl.SCISSOR_TEST);
    gl.scissor(0, 0, 5 * RATIO, 5 * RATIO);
    gl.clearColor(0, 0, 1, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);

    target.fillStyle = "#ffffff";
    target.fillRect(0, 0, 40, 10);
    target.drawImage(canvas, 0, 0, 20, 10);
    assertPixel(target, 2, 8, [0, 0, 255, 255], "The bottom of the drawing buffer is the bottom of the picture");
    assertPixel(target, 2, 2, [128, 255, 128, 255], "Its colors are multiplied by their alpha");
    assertPixel(target, 30, 5, [255, 255, 255, 255], "Nothing out of the picture");
    Assert.equal(gl.getError(), 0);

    if (generatedWebGL()) {
        // (the binding of 2016 has no isEnabled())
        Assert.equal(gl.isEnabled(gl.SCISSOR_TEST), true, "The state of the context is left as it is");
    }

    var urls = [flatCanvas.toDataURL(), canvas.toDataURL()];

    load(bytesOf(urls[1]), function(fromGL) {
        load(bytesOf(urls[0]), function(from2D) {
            load(new Uint8Array([1, 2, 3, 4]).buffer, function(broken) {
                Assert(fromGL && from2D, "The pictures are loaded");
                Assert.strictEqual(broken, null, "Bytes that aren't a picture : an error event");
                Assert.equal(fromGL.width + "x" + fromGL.height, 20 * RATIO + "x" + 10 * RATIO);

                var back = create(60, 10);

                back.fillStyle = "#ffffff";
                back.fillRect(0, 0, 60, 10);
                back.drawImage(fromGL, 0, 0, 20, 10);
                assertPixel(back, 2, 8, [0, 0, 255, 255], "WebGL canvas, as a PNG");
                assertPixel(back, 12, 2, [128, 255, 128, 255], "The PNG has its alpha");

                back.drawImage(from2D, 30, 0, 20, 10);
                assertPixel(back, 32, 2, [0, 0, 255, 255], "2D canvas, as a PNG");
                assertPixel(back, 45, 8, [255, 0, 0, 255], "2D canvas, as a PNG");

                next();
            });
        });
    });
}, 4000);

Tests.registerAsync("WebGL drawing buffer that isn't preserved", function(next) {
    if (!generatedWebGL()) {
        next();
        return;
    }

    // A canvas of nidium keeps what was drawn in it ; preserveDrawingBuffer: false is the web : what was
    // drawn is shown, and the buffer the application has after that is a new one
    var canvases = [], contexts = [];

    Assert.equal(new Canvas(10, 10).getContext("webgl").getContextAttributes().preserveDrawingBuffer, true);

    [["webgl", { preserveDrawingBuffer: false }], ["webgl2", { preserveDrawingBuffer: false, alpha: false }],
     ["webgl", {}]].forEach(function(test, i) {
        var canvas = new Canvas(40, 40), gl = canvas.getContext(test[0], test[1]);

        canvas.position = "absolute";
        canvas.left = 10 + i * 50;
        canvas.top = 10;
        document.canvas.add(canvas);
        canvases.push(canvas);
        contexts.push(gl);

        Assert.equal(gl.getContextAttributes().preserveDrawingBuffer, i == 2);
        gl.clearColor(1, 0, 0, 1);
        gl.clearDepth(0.5);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        assertColor(readGL(gl, 2, 2), [255, 0, 0, 255], "What was drawn is there until it's shown");
    });

    function done(error) {
        canvases.forEach(function(canvas) { canvas.removeFromParent(); });

        if (error) {
            throw error;
        }

        next();
    }

    readScreen(function(screen) {
        try {
            [0, 1, 2].forEach(function(i) {
                assertColor(screen(30 + i * 50, 30), [255, 0, 0, 255], "What was drawn is shown, canvas " + i);
            });

            assertColor(readGL(contexts[0], 2, 2), [0, 0, 0, 0], "Shown : another buffer, empty");
            assertColor(readGL(contexts[1], 2, 2), [0, 0, 0, 255], "Shown : another buffer, opaque without alpha");
            assertColor(readGL(contexts[2], 2, 2), [255, 0, 0, 255], "A buffer that is preserved");
            Assert.equal(Array.from(contexts[0].getParameter(contexts[0].COLOR_CLEAR_VALUE)).join(), "1,0,0,1",
                         "The state of the application is left as it is");
            Assert.equal(contexts[0].getParameter(contexts[0].DEPTH_CLEAR_VALUE), 0.5);

            // What only reads changes nothing of what is shown ; what draws a part shows that part alone
            var gl = contexts[1];

            gl.enable(gl.SCISSOR_TEST);
            gl.scissor(0, 0, Math.ceil(2 * RATIO), Math.ceil(2 * RATIO)); // 2 points
            gl.clearColor(0, 1, 0, 1);
            gl.clear(gl.COLOR_BUFFER_BIT);
            Assert.equal(gl.getError(), 0);
        } catch (e) {
            done(e);
            return;
        }

        readScreen(function(screen) {
            try {
                assertColor(screen(30, 30), [255, 0, 0, 255], "Nothing was drawn : what is shown stays");
                assertColor(screen(80, 30), [0, 0, 0, 255], "A part was drawn : the rest is empty");
                assertColor(screen(61, 48), [0, 255, 0, 255], "A part was drawn : the part");
                assertColor(readGL(contexts[1], 1, 1), [0, 0, 0, 255], "And the buffer is empty again");
            } catch (e) {
                done(e);
                return;
            }

            // What draws nothing is sent to the GPU all the same : a sync object ends
            var gl = contexts[1], sync = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0);

            readScreen(function() {
                try {
                    Assert.equal(gl.getSyncParameter(sync, gl.SYNC_STATUS), gl.SIGNALED, "A sync object, nothing drawn");
                } catch (e) {
                    done(e);
                    return;
                }

                done();
            });
        });
    });
}, 4000);

Tests.register("WebGL drawing buffer and size of the canvas", function() {
    if (!generatedWebGL()) {
        return;
    }

    // A canvas with its own surface (what a <canvas> is) : a new size changes nothing of the state
    var canvas = new Canvas(10, 10);
    var gl = canvas.getContext("webgl", { surfaceSize: { width: 40, height: 20 } }), framebuffer = gl.createFramebuffer();

    Assert.equal(gl.getParameter(gl.VIEWPORT).join(), "0,0,40,20");
    Assert.equal(gl.drawingBufferWidth + "x" + gl.drawingBufferHeight, "40x20");

    gl.viewport(1, 2, 3, 4);
    gl.clearColor(1, 0, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.enable(gl.SCISSOR_TEST);
    gl.enable(gl.CULL_FACE);
    gl.frontFace(gl.CW);
    gl.colorMask(true, false, true, true);

    canvas.setSurfaceSize(64, 32);
    Assert.equal(gl.drawingBufferWidth + "x" + gl.drawingBufferHeight, "64x32");
    Assert.equal(gl.getParameter(gl.VIEWPORT).join(), "1,2,3,4", "The viewport is the one of the application");
    Assert.equal(Array.from(gl.getParameter(gl.COLOR_CLEAR_VALUE)).join(), "1,0,0,1");
    Assert.equal(gl.isEnabled(gl.SCISSOR_TEST) && gl.isEnabled(gl.CULL_FACE), true);
    Assert.equal(gl.getParameter(gl.FRONT_FACE), gl.CW);
    Assert.equal(gl.getParameter(gl.COLOR_WRITEMASK).join(), "true,false,true,true");
    assertColor(readGL(gl, 5, 5), [0, 0, 0, 0], "A new buffer is empty");

    gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
    canvas.setSurfaceSize(16, 16);
    Assert.strictEqual(gl.getParameter(gl.FRAMEBUFFER_BINDING), framebuffer, "The framebuffer stays bound");
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);

    // More than the GPU can draw : a smaller buffer, not the end of the process
    canvas.setSurfaceSize(100000, 50000);
    Assert(gl.drawingBufferWidth <= gl.getParameter(gl.MAX_VIEWPORT_DIMS)[0], "width " + gl.drawingBufferWidth);
    Assert(gl.drawingBufferWidth * gl.drawingBufferHeight <= 64 * 1024 * 1024, "area");
    Assert(Math.abs(gl.drawingBufferWidth / gl.drawingBufferHeight - 2) < 0.01, "Same proportions");
    gl.disable(gl.SCISSOR_TEST);
    gl.colorMask(true, true, true, true);
    gl.clear(gl.COLOR_BUFFER_BIT);
    assertColor(readGL(gl, 0, 0), [255, 0, 0, 255]);
    canvas.setSurfaceSize(8, 8);
    Assert.equal(gl.drawingBufferWidth + "x" + gl.drawingBufferHeight, "8x8");
    Assert.equal(gl.getError(), 0, "Unexpected GL error");
});

Tests.register("WebGL vertex arrays and float textures", function() {
    if (!generatedWebGL()) {
        return;
    }

    var gl = new Canvas(10, 10).getContext("webgl"), ext = gl.getExtension("OES_vertex_array_object");

    Assert(ext, "OES_vertex_array_object");

    // A buffer that is deleted stays the one of the vertex arrays that aren't bound
    var array = ext.createVertexArrayOES(), buffer = gl.createBuffer(), elements = gl.createBuffer();

    ext.bindVertexArrayOES(array);
    gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
    gl.bufferData(gl.ARRAY_BUFFER, 64, gl.STATIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, elements);
    gl.vertexAttribPointer(2, 3, gl.FLOAT, true, 16, 4);
    gl.enableVertexAttribArray(2);
    ext.bindVertexArrayOES(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, null);

    gl.deleteBuffer(buffer);
    gl.deleteBuffer(elements);
    Assert.equal(gl.isBuffer(buffer), false);
    Assert.strictEqual(gl.getVertexAttrib(2, gl.VERTEX_ATTRIB_ARRAY_BUFFER_BINDING), null, "Not the one bound");

    ext.bindVertexArrayOES(array);
    Assert.strictEqual(gl.getVertexAttrib(2, gl.VERTEX_ATTRIB_ARRAY_BUFFER_BINDING), buffer, "Kept by its array");
    Assert.strictEqual(gl.getParameter(gl.ELEMENT_ARRAY_BUFFER_BINDING), elements, "Elements kept by their array");
    Assert.strictEqual(gl.getVertexAttrib(2, gl.VERTEX_ATTRIB_ARRAY_NORMALIZED), true, "What was asked");
    Assert.equal(gl.getVertexAttrib(2, gl.VERTEX_ATTRIB_ARRAY_SIZE), 3);
    Assert.equal(gl.getVertexAttrib(2, gl.VERTEX_ATTRIB_ARRAY_STRIDE), 16);
    Assert.equal(gl.getVertexAttribOffset(2, gl.VERTEX_ATTRIB_ARRAY_POINTER), 4);
    ext.bindVertexArrayOES(null);

    // A float texture can be drawn in once its extension is enabled
    function attached(type) {
        var texture = gl.createTexture(), framebuffer = gl.createFramebuffer();

        gl.bindTexture(gl.TEXTURE_2D, texture);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 4, 4, 0, gl.RGBA, type, null);
        gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, texture, 0);

        var status = gl.checkFramebufferStatus(gl.FRAMEBUFFER);

        gl.bindFramebuffer(gl.FRAMEBUFFER, null);

        return status;
    }

    Assert.notEqual(attached(gl.FLOAT), gl.FRAMEBUFFER_COMPLETE, "Not before getExtension()");
    Assert.equal(gl.getError(), gl.INVALID_ENUM, "FLOAT isn't a type yet");

    if (gl.getSupportedExtensions().indexOf("WEBGL_color_buffer_float") != -1) {
        Assert(gl.getExtension("OES_texture_float"));
        Assert.equal(attached(gl.FLOAT), gl.FRAMEBUFFER_COMPLETE, "RGBA and FLOAT");

        gl.texImage2D(gl.TEXTURE_2D, 0, 0x8814 /* RGBA32F */, 4, 4, 0, gl.RGBA, gl.FLOAT, null);
        Assert.equal(gl.getError(), gl.INVALID_VALUE, "A sized format isn't of WebGL 1");
    }

    // Cube faces are targets of what gives an image, of nothing else
    gl.getTexParameter(gl.TEXTURE_CUBE_MAP_POSITIVE_X, gl.TEXTURE_MIN_FILTER);
    Assert.equal(gl.getError(), gl.INVALID_ENUM);
    Assert.equal(gl.getError(), 0);
});

Tests.register("WebGL multi draw and the state of the small extensions", function() {
    if (!generatedWebGL()) {
        return;
    }

    var gl = new Canvas(10, 10).getContext("webgl"), program = gl.createProgram();

    [[gl.VERTEX_SHADER, "attribute vec2 pos; void main() { gl_Position = vec4(pos, 0.0, 1.0); }"],
     [gl.FRAGMENT_SHADER, "void main() { gl_FragColor = vec4(1.0, 0.0, 0.0, 1.0); }"]].forEach(function(source) {
        var shader = gl.createShader(source[0]);

        gl.shaderSource(shader, source[1]);
        gl.compileShader(shader);
        gl.attachShader(program, shader);
    });
    gl.bindAttribLocation(program, 0, "pos");
    gl.linkProgram(program);
    gl.useProgram(program);

    // Two triangles for the left half, two for the right one
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([
        -1, -1, 0, -1, -1, 1, -1, 1, 0, -1, 0, 1,
        0, -1, 1, -1, 0, 1, 0, 1, 1, -1, 1, 1]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);

    // The drawing buffer has the pixels of the display
    var left = gl.drawingBufferWidth / 4, right = left * 3, row = gl.drawingBufferHeight / 2;
    var multi = gl.getExtension("WEBGL_multi_draw");

    Assert(multi, "WEBGL_multi_draw");
    multi.multiDrawArraysWEBGL(gl.TRIANGLES, [0, 6], 0, [6, 6], 0, 2);
    assertColor(readGL(gl, left, row), [255, 0, 0, 255], "First draw");
    assertColor(readGL(gl, right, row), [255, 0, 0, 255], "Second draw");

    // The lists are read from their offsets
    gl.clear(gl.COLOR_BUFFER_BIT);
    multi.multiDrawArraysWEBGL(gl.TRIANGLES, new Int32Array([99, 99, 6]), 2, [6], 0, 1);
    assertColor(readGL(gl, left, row), [0, 0, 0, 0], "Not drawn");
    assertColor(readGL(gl, right, row), [255, 0, 0, 255], "The draw at the offset");
    Assert.equal(gl.getError(), 0);

    multi.multiDrawArraysWEBGL(gl.TRIANGLES, [0, 6], 1, [6, 6], 0, 2);
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "A list shorter than what is drawn");
    multi.multiDrawArraysWEBGL(gl.TRIANGLES, [0], 0, [6], 0, -1);
    Assert.equal(gl.getError(), gl.INVALID_VALUE, "A negative number of draws");

    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11]), gl.STATIC_DRAW);
    gl.clear(gl.COLOR_BUFFER_BIT);
    // Counts, then the offsets in the element buffer, in bytes
    multi.multiDrawElementsWEBGL(gl.TRIANGLES, [6], 0, gl.UNSIGNED_SHORT, [12], 0, 1);
    assertColor(readGL(gl, left, row), [0, 0, 0, 0], "Elements : not drawn");
    assertColor(readGL(gl, right, row), [255, 0, 0, 255], "Elements : from the offset");
    Assert.equal(gl.getError(), 0);

    // What an extension adds to the state isn't there before it's asked for
    var supported = gl.getSupportedExtensions();

    if (supported.indexOf("EXT_clip_control") != -1) {
        Assert.strictEqual(gl.getParameter(0x935C), null, "CLIP_ORIGIN_EXT before the extension");
        Assert.equal(gl.getError(), gl.INVALID_ENUM);

        var clip = gl.getExtension("EXT_clip_control");

        Assert.equal(gl.getParameter(clip.CLIP_ORIGIN_EXT), clip.LOWER_LEFT_EXT);
        clip.clipControlEXT(clip.UPPER_LEFT_EXT, clip.ZERO_TO_ONE_EXT);
        Assert.equal(gl.getParameter(clip.CLIP_ORIGIN_EXT), clip.UPPER_LEFT_EXT);
        Assert.equal(gl.getParameter(clip.CLIP_DEPTH_MODE_EXT), clip.ZERO_TO_ONE_EXT);
    }

    if (supported.indexOf("WEBGL_polygon_mode") != -1) {
        var mode = gl.getExtension("WEBGL_polygon_mode");

        Assert.equal(gl.getParameter(mode.POLYGON_MODE_WEBGL), mode.FILL_WEBGL);
        mode.polygonModeWEBGL(gl.FRONT_AND_BACK, mode.LINE_WEBGL);
        Assert.equal(gl.getParameter(mode.POLYGON_MODE_WEBGL), mode.LINE_WEBGL);
        Assert.strictEqual(gl.getParameter(mode.POLYGON_OFFSET_LINE_WEBGL), false);
    }

    if (supported.indexOf("EXT_polygon_offset_clamp") != -1) {
        var offset = gl.getExtension("EXT_polygon_offset_clamp");

        offset.polygonOffsetClampEXT(1, 2, 0.5);
        Assert.equal(gl.getParameter(offset.POLYGON_OFFSET_CLAMP_EXT), 0.5);
    }

    if (supported.indexOf("EXT_depth_clamp") != -1) {
        var clamp = gl.getExtension("EXT_depth_clamp");

        gl.enable(clamp.DEPTH_CLAMP_EXT);
        Assert.strictEqual(gl.getParameter(clamp.DEPTH_CLAMP_EXT), true);
    }

    Assert.equal(gl.getError(), 0, "Unexpected GL error");
});

Tests.registerAsync("WebGL context that is lost and restored", function(next) {
    if (!generatedWebGL()) {
        next();
        return;
    }

    var canvas = new Canvas(10, 10), gl = canvas.getContext("webgl");
    var ext = gl.getExtension("WEBGL_lose_context"), arrays = gl.getExtension("OES_vertex_array_object");
    var buffer = gl.createBuffer(), events = [];

    Assert(ext, "WEBGL_lose_context");
    gl.clearColor(1, 0, 0, 1);
    gl.enable(gl.SCISSOR_TEST);
    gl.bindBuffer(gl.ARRAY_BUFFER, buffer);

    ext.restoreContext();
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "Nothing to restore");

    canvas.addEventListener("webglcontextlost", function(e) {
        events.push("lost");
        // Not yet : the listeners say first if the context can be restored
        ext.restoreContext();
        Assert.equal(gl.getError(), gl.INVALID_OPERATION, "restoreContext() in the listener");
        e.preventDefault();

        setTimeout(function() {
            ext.restoreContext();
            ext.restoreContext();
            Assert.equal(gl.getError(), 0, "restoreContext(), twice");
            Assert.equal(gl.isContextLost(), true, "Restored later");
        }, 0);
    });

    canvas.addEventListener("webglcontextrestored", function() {
        events.push("restored");
        Assert.equal(events.join(), "lost,restored");
        Assert.equal(gl.isContextLost(), false);
        Assert.equal(gl.getError(), 0);

        // As a new context : its state, its objects, its extensions
        Assert.equal(Array.from(gl.getParameter(gl.COLOR_CLEAR_VALUE)).join(), "0,0,0,0");
        Assert.equal(gl.isEnabled(gl.SCISSOR_TEST), false);
        Assert.strictEqual(gl.getParameter(gl.ARRAY_BUFFER_BINDING), null);
        Assert.equal(gl.isBuffer(buffer), false, "An object of before");
        gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
        Assert.equal(gl.getError(), gl.INVALID_OPERATION, "An object of before can't be used");
        Assert.strictEqual(gl.getExtension("WEBGL_lose_context"), ext, "The same object");
        Assert.notStrictEqual(gl.getExtension("OES_vertex_array_object"), arrays, "Another object");
        Assert.equal(arrays.isVertexArrayOES(arrays.createVertexArrayOES()), false, "The one of before is lost");
        assertColor(readGL(gl, 2, 2), [0, 0, 0, 0], "An empty drawing buffer");

        var made = gl.createBuffer();

        gl.bindBuffer(gl.ARRAY_BUFFER, made);
        Assert.strictEqual(gl.getParameter(gl.ARRAY_BUFFER_BINDING), made);
        gl.clearColor(0, 1, 0, 1);
        gl.clear(gl.COLOR_BUFFER_BIT);
        assertColor(readGL(gl, 2, 2), [0, 255, 0, 255], "It draws");
        Assert.equal(gl.getError(), 0);
        next();
    });

    ext.loseContext();

    // Lost at once, the events come later
    Assert.equal(events.length, 0);
    Assert.equal(gl.isContextLost(), true);
    Assert.equal(gl.getError(), gl.CONTEXT_LOST_WEBGL);
    Assert.equal(gl.getError(), 0, "Told once");
    ext.loseContext();
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "Lost twice");
    Assert.strictEqual(gl.getParameter(gl.VIEWPORT), null);
    Assert.strictEqual(gl.getExtension("OES_vertex_array_object"), null);
    Assert.equal(gl.isBuffer(buffer), false);
    Assert.equal(gl.checkFramebufferStatus(gl.FRAMEBUFFER), gl.FRAMEBUFFER_UNSUPPORTED);
    // What a lost context makes is an object, of no context
    Assert(gl.createTexture() !== null && gl.isTexture(gl.createTexture()) === false);
    gl.clear(gl.COLOR_BUFFER_BIT);
    Assert.equal(gl.getError(), 0, "Nothing is done, nothing is said");
}, 3000);

// WebGL 2 : the binding generated from the IDL, on a context of OpenGL ES 3. Only with ANGLE : on the OpenGL of
// the system "webgl2" gives no context (who gets one believes it has WebGL 2)
function programOf2(gl, vertex, fragment, beforeLink) {
    var program = gl.createProgram();

    [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]].forEach(function(source) {
        var shader = gl.createShader(source[0]);

        gl.shaderSource(shader, "#version 300 es\n" + source[1]);
        gl.compileShader(shader);
        Assert(gl.getShaderParameter(shader, gl.COMPILE_STATUS), gl.getShaderInfoLog(shader));
        gl.attachShader(program, shader);
    });

    if (beforeLink) {
        beforeLink(program);
    }

    gl.linkProgram(program);
    Assert(gl.getProgramParameter(program, gl.LINK_STATUS), gl.getProgramInfoLog(program));
    gl.useProgram(program);

    return program;
}

Tests.register("WebGL 2 context, uniform blocks and instances", function() {
    if (!generatedWebGL()) {
        Assert.strictEqual(new Canvas(10, 10).getContext("webgl2"), null, "No WebGL 2 on the OpenGL of the system");
        return;
    }

    var canvas = new Canvas(10, 10), gl = canvas.getContext("webgl2"), other = new Canvas(10, 10);

    Assert(gl instanceof WebGL2RenderingContext);
    Assert(!(gl instanceof WebGLRenderingContext));
    Assert.strictEqual(canvas.getContext("webgl2"), gl);
    Assert.strictEqual(canvas.getContext("webgl"), null, "A canvas has one context");
    Assert(other.getContext("webgl") instanceof WebGLRenderingContext);
    Assert.strictEqual(other.getContext("webgl2"), null, "A canvas has one context");
    Assert.equal(gl.getParameter(gl.VERSION).indexOf("WebGL 2.0"), 0);
    Assert.equal(gl.getParameter(gl.SHADING_LANGUAGE_VERSION).indexOf("WebGL GLSL ES 3.00"), 0);
    Assert.strictEqual(WebGL2RenderingContext.UNIFORM_BUFFER, 0x8A11);
    Assert.strictEqual(gl.TEXTURE_2D, WebGLRenderingContext.TEXTURE_2D);
    Assert.strictEqual(WebGLRenderingContext.UNIFORM_BUFFER, undefined);
    Assert.strictEqual(WebGLRenderingContext.prototype.createVertexArray, undefined);

    // What WebGL 2 has isn't an extension of it
    var supported = gl.getSupportedExtensions();

    ["OES_vertex_array_object", "ANGLE_instanced_arrays", "WEBGL_draw_buffers", "OES_texture_float",
     "WEBGL_depth_texture", "OES_element_index_uint", "WEBGL_color_buffer_float"].forEach(function(name) {
        Assert.equal(supported.indexOf(name), -1, name);
        Assert.strictEqual(gl.getExtension(name), null, name);
    });
    Assert(supported.indexOf("EXT_color_buffer_float") != -1, "EXT_color_buffer_float");
    Assert(supported.indexOf("WEBGL_multi_draw") != -1, "WEBGL_multi_draw");

    // Two instances of the left half : the second one is moved to the right, each has its color of the block
    var program = programOf2(gl,
        "in vec2 pos; in float shift; uniform Colors { vec4 left; vec4 right; }; out vec4 color;" +
        "void main() { color = gl_InstanceID == 0 ? left : right;" +
        "gl_Position = vec4(pos.x * 0.5 - 0.5 + shift, pos.y, 0.0, 1.0); }",
        "precision mediump float; in vec4 color; uniform uint times; out vec4 result;" +
        "void main() { result = color * float(times); }",
        function(program) {
            gl.bindAttribLocation(program, 0, "pos");
            gl.bindAttribLocation(program, 1, "shift");
        });
    var array = gl.createVertexArray();

    Assert.equal(gl.isVertexArray(array), false, "Not an array before it's bound");
    gl.bindVertexArray(array);
    Assert.equal(gl.isVertexArray(array), true);
    Assert.strictEqual(gl.getParameter(gl.VERTEX_ARRAY_BINDING), array);

    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, -1, 1, 1, -1, 1, 1]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([0, 1]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 1, gl.FLOAT, false, 0, 0);
    gl.vertexAttribDivisor(1, 1);
    Assert.strictEqual(gl.getVertexAttrib(1, gl.VERTEX_ATTRIB_ARRAY_DIVISOR), 1);
    Assert.strictEqual(gl.getVertexAttrib(1, gl.VERTEX_ATTRIB_ARRAY_INTEGER), false);

    // The block, from a part of an array
    var block = gl.getUniformBlockIndex(program, "Colors"), colors = gl.createBuffer();

    Assert.strictEqual(gl.getUniformBlockIndex(program, "Nothing"), gl.INVALID_INDEX);
    Assert.strictEqual(gl.getProgramParameter(program, gl.ACTIVE_UNIFORM_BLOCKS), 1);
    Assert.strictEqual(gl.getActiveUniformBlockName(program, block), "Colors");
    gl.uniformBlockBinding(program, block, 2);
    Assert.strictEqual(gl.getActiveUniformBlockParameter(program, block, gl.UNIFORM_BLOCK_BINDING), 2);
    Assert.strictEqual(gl.getActiveUniformBlockParameter(program, block, gl.UNIFORM_BLOCK_DATA_SIZE), 32);
    Assert.strictEqual(gl.getActiveUniformBlockParameter(program, block, gl.UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER),
                       true);
    Assert.equal(gl.getActiveUniformBlockParameter(program, block, gl.UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES).length, 2);

    var indices = gl.getUniformIndices(program, ["left", "right", "nothing"]);

    Assert.equal(indices.length, 3);
    Assert.strictEqual(indices[2], gl.INVALID_INDEX);
    Assert.equal(gl.getActiveUniforms(program, [indices[0], indices[1]], gl.UNIFORM_OFFSET).join(), "0,16");
    Assert.equal(gl.getActiveUniforms(program, [indices[0]], gl.UNIFORM_TYPE)[0], gl.FLOAT_VEC4);

    gl.bindBufferBase(gl.UNIFORM_BUFFER, 2, colors);
    gl.bufferData(gl.UNIFORM_BUFFER, new Float32Array([9, 9, 1, 0, 0, 1, 0, 0, 1, 1]), gl.STATIC_DRAW, 2);
    Assert.strictEqual(gl.getBufferParameter(gl.UNIFORM_BUFFER, gl.BUFFER_SIZE), 32);
    Assert.strictEqual(gl.getParameter(gl.UNIFORM_BUFFER_BINDING), colors);
    Assert.strictEqual(gl.getIndexedParameter(gl.UNIFORM_BUFFER_BINDING, 2), colors);
    Assert.strictEqual(gl.getIndexedParameter(gl.UNIFORM_BUFFER_BINDING, 1), null);

    // Unsigned uniforms, from a place in a list
    var times = gl.getUniformLocation(program, "times");

    gl.uniform1ui(times, 3);
    Assert.strictEqual(gl.getUniform(program, times), 3);
    gl.uniform1uiv(times, [5, 1], 1);
    Assert.strictEqual(gl.getUniform(program, times), 1);
    gl.uniform1uiv(times, [5, 1], 3);
    Assert.equal(gl.getError(), gl.INVALID_VALUE, "An offset after the end of the list");

    gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, 2);

    var left = gl.drawingBufferWidth / 4, row = gl.drawingBufferHeight / 2;

    assertColor(readGL(gl, left, row), [255, 0, 0, 255], "The first instance");
    assertColor(readGL(gl, left * 3, row), [0, 0, 255, 255], "The second instance");

    // A buffer that is deleted isn't bound anymore, anywhere
    gl.deleteBuffer(colors);
    Assert.strictEqual(gl.getParameter(gl.UNIFORM_BUFFER_BINDING), null);
    Assert.strictEqual(gl.getIndexedParameter(gl.UNIFORM_BUFFER_BINDING, 2), null);

    gl.bindVertexArray(null);
    gl.deleteVertexArray(array);
    Assert.equal(gl.isVertexArray(array), false);

    // The value of an attribute is given back as what it was given as
    gl.vertexAttribI4i(3, 1, -2, 3, 4);
    Assert(gl.getVertexAttrib(3, gl.CURRENT_VERTEX_ATTRIB) instanceof Int32Array);
    Assert.equal(Array.from(gl.getVertexAttrib(3, gl.CURRENT_VERTEX_ATTRIB)).join(), "1,-2,3,4");
    gl.vertexAttribI4uiv(3, [1, 2, 3, 4000000000]);
    Assert(gl.getVertexAttrib(3, gl.CURRENT_VERTEX_ATTRIB) instanceof Uint32Array);
    Assert.equal(gl.getVertexAttrib(3, gl.CURRENT_VERTEX_ATTRIB)[3], 4000000000);
    gl.vertexAttrib4f(3, 0.5, 0, 0, 1);
    Assert(gl.getVertexAttrib(3, gl.CURRENT_VERTEX_ATTRIB) instanceof Float32Array);

    Assert.equal(gl.getError(), 0, "Unexpected GL error");
});

Tests.register("WebGL 2 textures, pixel buffers and framebuffers", function() {
    if (!generatedWebGL()) {
        return;
    }

    var gl = new Canvas(8, 8).getContext("webgl2");
    var RED = [255, 0, 0, 255], GREEN = [0, 255, 0, 255], BLUE = [0, 0, 255, 255], WHITE = [255, 255, 255, 255];
    var four = [].concat(RED, GREEN, BLUE, WHITE);

    function read(width, height) {
        var out = new Uint8Array(width * height * 4);

        gl.readPixels(0, 0, width, height, gl.RGBA, gl.UNSIGNED_BYTE, out);

        return Array.from(out).join();
    }

    // A texture with storage, filled from a place in an array
    var texture = gl.createTexture(), framebuffer = gl.createFramebuffer();

    gl.bindTexture(gl.TEXTURE_2D, texture);
    gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 2, 2);
    Assert.strictEqual(gl.getTexParameter(gl.TEXTURE_2D, gl.TEXTURE_IMMUTABLE_FORMAT), true);
    Assert.strictEqual(gl.getTexParameter(gl.TEXTURE_2D, gl.TEXTURE_IMMUTABLE_LEVELS), 1);
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([9, 9, 9, 9].concat(four)), 4);
    gl.bindFramebuffer(gl.FRAMEBUFFER, framebuffer);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, texture, 0);
    Assert.equal(gl.checkFramebufferStatus(gl.FRAMEBUFFER), gl.FRAMEBUFFER_COMPLETE);
    Assert.equal(read(2, 2), four.join(), "texSubImage2D from an offset");

    // Read at a place of an array
    var shifted = new Uint8Array(20);

    gl.readPixels(0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, shifted, 4);
    Assert.equal(Array.from(shifted).join(), [0, 0, 0, 0].concat(four).join(), "readPixels at an offset");
    gl.readPixels(0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, shifted, 8);
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "No room after the offset");

    // Read in a buffer, which is read back
    var pack = gl.createBuffer(), copy = new Uint8Array(16);

    gl.bindBuffer(gl.PIXEL_PACK_BUFFER, pack);
    gl.bufferData(gl.PIXEL_PACK_BUFFER, 16, gl.STREAM_READ);
    Assert.strictEqual(gl.getParameter(gl.PIXEL_PACK_BUFFER_BINDING), pack);
    gl.readPixels(0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, 0);
    gl.getBufferSubData(gl.PIXEL_PACK_BUFFER, 0, copy);
    Assert.equal(Array.from(copy).join(), four.join(), "readPixels in a buffer");
    gl.getBufferSubData(gl.PIXEL_PACK_BUFFER, 8, copy, 0, 8);
    Assert.equal(Array.from(copy.subarray(0, 8)).join(), BLUE.concat(WHITE).join(), "A part of the buffer");
    gl.getBufferSubData(gl.PIXEL_PACK_BUFFER, 8, copy);
    Assert.equal(gl.getError(), gl.INVALID_VALUE, "More than the buffer has");
    gl.readPixels(0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, copy);
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "An array while a buffer is bound");
    gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null);
    gl.readPixels(0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, 0);
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "An offset while no buffer is bound");

    // A texture filled from a buffer
    var cyan = [0, 255, 255, 255], unpack = gl.createBuffer();

    gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER, unpack);
    gl.bufferData(gl.PIXEL_UNPACK_BUFFER, new Uint8Array([].concat(cyan, cyan, cyan, cyan)), gl.STATIC_DRAW);
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, 0);
    Assert.equal(gl.getError(), 0);
    Assert.equal(read(1, 1), cyan.join(), "texSubImage2D from a buffer");
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(16));
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "An array while a buffer is bound");
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, 0);
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "What is in a buffer isn't turned over");
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
    gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER, null);

    // Rows that are longer than what is taken, turned over or not
    var wide = [].concat(WHITE, RED, GREEN, WHITE, BLUE, WHITE);

    gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 3);
    gl.pixelStorei(gl.UNPACK_SKIP_PIXELS, 1);
    Assert.strictEqual(gl.getParameter(gl.UNPACK_ROW_LENGTH), 3);
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(wide));
    Assert.equal(read(2, 2), [].concat(RED, GREEN, BLUE, WHITE).join(), "UNPACK_ROW_LENGTH and UNPACK_SKIP_PIXELS");
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 2, 2, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(wide));
    Assert.equal(read(2, 2), [].concat(BLUE, WHITE, RED, GREEN).join(), "The same rows, turned over");
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
    gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
    gl.pixelStorei(gl.UNPACK_SKIP_PIXELS, 0);

    // The layers of a 3D texture
    var volume = gl.createTexture();

    gl.bindTexture(gl.TEXTURE_3D, volume);
    Assert.strictEqual(gl.getParameter(gl.TEXTURE_BINDING_3D), volume);
    gl.texImage3D(gl.TEXTURE_3D, 0, gl.RGBA8, 1, 1, 2, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(RED.concat(GREEN)));
    gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, volume, 0, 1);
    Assert.equal(read(1, 1), GREEN.join(), "The second layer");
    Assert.strictEqual(gl.getFramebufferAttachmentParameter(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0,
                                                            gl.FRAMEBUFFER_ATTACHMENT_TEXTURE_LAYER), 1);
    Assert.strictEqual(gl.getFramebufferAttachmentParameter(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0,
                                                            gl.FRAMEBUFFER_ATTACHMENT_OBJECT_NAME), volume);
    gl.texSubImage3D(gl.TEXTURE_3D, 0, 0, 0, 1, 1, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([7, 7, 7, 7].concat(BLUE)), 4);
    Assert.equal(read(1, 1), BLUE.join(), "texSubImage3D from an offset");
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
    gl.texImage3D(gl.TEXTURE_3D, 0, gl.RGBA8, 1, 1, 2, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(8));
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "The rows of a volume aren't turned over");
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);

    // The layers of an array of textures, from a picture : one under the other in it
    var layers = gl.createTexture();

    gl.bindTexture(gl.TEXTURE_2D_ARRAY, layers);
    gl.texImage3D(gl.TEXTURE_2D_ARRAY, 0, gl.RGBA8, 1, 1, 2, 0, gl.RGBA, gl.UNSIGNED_BYTE,
                  { data: new Uint8ClampedArray(RED.concat(BLUE)), width: 1, height: 2 });
    Assert.equal(gl.getError(), 0);
    gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, layers, 0, 0);
    Assert.equal(read(1, 1), RED.join(), "The top of the picture is the first layer");
    gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, layers, 0, 1);
    Assert.equal(read(1, 1), BLUE.join(), "What is under is the second one");
    gl.texImage3D(gl.TEXTURE_2D_ARRAY, 0, gl.RGBA8, 1, 2, 2, 0, gl.RGBA, gl.UNSIGNED_BYTE,
                  { data: new Uint8ClampedArray(8), width: 1, height: 2 });
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "More layers than the picture has");

    // Integers : a texture of them, cleared and read as they are
    var integers = gl.createTexture(), numbers = new Uint32Array(4);

    gl.bindTexture(gl.TEXTURE_2D, integers);
    gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8UI, 1, 1);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, integers, 0);
    gl.clearBufferuiv(gl.COLOR, 0, new Uint32Array([0, 7, 8, 9, 10]), 1);
    gl.readPixels(0, 0, 1, 1, gl.RGBA_INTEGER, gl.UNSIGNED_INT, numbers);
    Assert.equal(Array.from(numbers).join(), "7,8,9,10", "clearBufferuiv");
    gl.clearBufferuiv(gl.COLOR, 0, [1, 2, 3]);
    Assert.equal(gl.getError(), gl.INVALID_VALUE, "Less than 4 numbers");

    // Two colors drawn at once
    var first = gl.createTexture(), second = gl.createTexture();

    [first, second].forEach(function(target, index) {
        gl.bindTexture(gl.TEXTURE_2D, target);
        gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, 4, 4);
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0 + index, gl.TEXTURE_2D, target, 0);
    });
    gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1]);
    Assert.strictEqual(gl.getParameter(gl.DRAW_BUFFER1), gl.COLOR_ATTACHMENT1);
    programOf2(gl, "in vec2 pos; void main() { gl_Position = vec4(pos, 0.0, 1.0); }",
               "precision mediump float; layout(location = 0) out vec4 one; layout(location = 1) out vec4 two;" +
               "void main() { one = vec4(1.0, 0.0, 0.0, 1.0); two = vec4(0.0, 0.0, 1.0, 1.0); }",
               function(program) { gl.bindAttribLocation(program, 0, "pos"); });
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, -1, 1, 1, -1, 1, 1]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    gl.viewport(0, 0, 4, 4);
    gl.drawArrays(gl.TRIANGLES, 0, 6);
    Assert.equal(read(1, 1), RED.join(), "The first color");
    gl.readBuffer(gl.COLOR_ATTACHMENT1);
    Assert.strictEqual(gl.getParameter(gl.READ_BUFFER), gl.COLOR_ATTACHMENT1);
    Assert.equal(read(1, 1), BLUE.join(), "The second color");
    gl.readBuffer(gl.COLOR_ATTACHMENT0);
    gl.invalidateFramebuffer(gl.FRAMEBUFFER, [gl.COLOR_ATTACHMENT1]);

    // A renderbuffer with several samples per pixel, copied to a texture
    var samples = gl.getInternalformatParameter(gl.RENDERBUFFER, gl.RGBA8, gl.SAMPLES);
    var renderbuffer = gl.createRenderbuffer(), multisampled = gl.createFramebuffer();

    Assert(samples instanceof Int32Array && samples.length > 0, "The numbers of samples of RGBA8");
    gl.bindRenderbuffer(gl.RENDERBUFFER, renderbuffer);
    gl.renderbufferStorageMultisample(gl.RENDERBUFFER, samples[0], gl.RGBA8, 4, 4);
    Assert.strictEqual(gl.getRenderbufferParameter(gl.RENDERBUFFER, gl.RENDERBUFFER_SAMPLES), samples[0]);
    gl.bindFramebuffer(gl.FRAMEBUFFER, multisampled);
    gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, renderbuffer);
    Assert.equal(gl.checkFramebufferStatus(gl.FRAMEBUFFER), gl.FRAMEBUFFER_COMPLETE);
    gl.clearColor(1, 1, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, framebuffer);
    Assert.strictEqual(gl.getParameter(gl.READ_FRAMEBUFFER_BINDING), multisampled);
    Assert.strictEqual(gl.getParameter(gl.DRAW_FRAMEBUFFER_BINDING), framebuffer);
    gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
    gl.blitFramebuffer(0, 0, 4, 4, 0, 0, 4, 4, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, framebuffer);
    Assert.equal(read(1, 1), [255, 255, 0, 255].join(), "blitFramebuffer");

    // The framebuffer that is deleted isn't bound anymore, to either target
    gl.deleteFramebuffer(framebuffer);
    Assert.strictEqual(gl.getParameter(gl.READ_FRAMEBUFFER_BINDING), null);
    Assert.strictEqual(gl.getParameter(gl.DRAW_FRAMEBUFFER_BINDING), null);

    Assert.equal(gl.getError(), 0, "Unexpected GL error");
});

Tests.registerAsync("WebGL 2 queries, sync objects, samplers and transform feedback", function(next) {
    if (!generatedWebGL()) {
        next();
        return;
    }

    var gl = new Canvas(4, 4).getContext("webgl2");

    // What a vertex shader computes, written in a buffer
    var program = programOf2(gl,
        "in float value; out float doubled;" +
        "void main() { doubled = value * 2.0; gl_Position = vec4(0.0, 0.0, 0.0, 1.0); gl_PointSize = 1.0; }",
        "precision mediump float; out vec4 color; void main() { color = vec4(1.0); }",
        function(program) {
            gl.bindAttribLocation(program, 0, "value");
            gl.transformFeedbackVaryings(program, ["doubled"], gl.SEPARATE_ATTRIBS);
        });
    var varying = gl.getTransformFeedbackVarying(program, 0);

    Assert.strictEqual(gl.getProgramParameter(program, gl.TRANSFORM_FEEDBACK_VARYINGS), 1);
    Assert.strictEqual(gl.getProgramParameter(program, gl.TRANSFORM_FEEDBACK_BUFFER_MODE), gl.SEPARATE_ATTRIBS);
    Assert(varying instanceof WebGLActiveInfo);
    Assert.equal(varying.name + " " + varying.size + " " + varying.type, "doubled 1 " + gl.FLOAT);

    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([1, 2, 3]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 1, gl.FLOAT, false, 0, 0);

    var feedback = gl.createTransformFeedback(), output = gl.createBuffer(), query = gl.createQuery();

    gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, feedback);
    Assert.strictEqual(gl.getParameter(gl.TRANSFORM_FEEDBACK_BINDING), feedback);
    Assert.equal(gl.isTransformFeedback(feedback), true);
    gl.bindBufferBase(gl.TRANSFORM_FEEDBACK_BUFFER, 0, output);
    gl.bufferData(gl.TRANSFORM_FEEDBACK_BUFFER, 12, gl.STATIC_READ);
    Assert.strictEqual(gl.getIndexedParameter(gl.TRANSFORM_FEEDBACK_BUFFER_BINDING, 0), output);

    gl.beginQuery(gl.TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN, query);
    Assert.strictEqual(gl.getQuery(gl.TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN, gl.CURRENT_QUERY), query);
    Assert.equal(gl.isQuery(query), true);
    gl.enable(gl.RASTERIZER_DISCARD);
    gl.beginTransformFeedback(gl.POINTS);
    Assert.strictEqual(gl.getParameter(gl.TRANSFORM_FEEDBACK_ACTIVE), true);
    gl.deleteTransformFeedback(feedback);
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "One that runs isn't deleted");
    gl.drawArrays(gl.POINTS, 0, 3);
    gl.endTransformFeedback();
    gl.disable(gl.RASTERIZER_DISCARD);
    gl.endQuery(gl.TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN);
    Assert.strictEqual(gl.getQuery(gl.TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN, gl.CURRENT_QUERY), null);

    // The buffers of a transform feedback are its own
    gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, null);
    Assert.strictEqual(gl.getIndexedParameter(gl.TRANSFORM_FEEDBACK_BUFFER_BINDING, 0), null);
    gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, feedback);
    Assert.strictEqual(gl.getIndexedParameter(gl.TRANSFORM_FEEDBACK_BUFFER_BINDING, 0), output);
    gl.bindTransformFeedback(gl.TRANSFORM_FEEDBACK, null);

    var doubled = new Float32Array(3);

    gl.bindBuffer(gl.ARRAY_BUFFER, output);
    gl.getBufferSubData(gl.ARRAY_BUFFER, 0, doubled);
    Assert.equal(Array.from(doubled).join(), "2,4,6", "What the vertex shader wrote");

    // Samplers
    var sampler = gl.createSampler();

    gl.samplerParameteri(sampler, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.samplerParameterf(sampler, gl.TEXTURE_MAX_LOD, 4);
    Assert.strictEqual(gl.getSamplerParameter(sampler, gl.TEXTURE_MIN_FILTER), gl.NEAREST);
    Assert.strictEqual(gl.getSamplerParameter(sampler, gl.TEXTURE_MAX_LOD), 4);
    gl.bindSampler(1, sampler);
    gl.activeTexture(gl.TEXTURE1);
    Assert.strictEqual(gl.getParameter(gl.SAMPLER_BINDING), sampler);
    Assert.equal(gl.isSampler(sampler), true);
    gl.deleteSampler(sampler);
    Assert.strictEqual(gl.getParameter(gl.SAMPLER_BINDING), null);
    Assert.equal(gl.isSampler(sampler), false);

    // What the GPU says later isn't known in the turn of the loop that asked
    var sync = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0);

    Assert(sync instanceof WebGLSync);
    Assert.equal(gl.isSync(sync), true);
    Assert.strictEqual(gl.getSyncParameter(sync, gl.SYNC_STATUS), gl.UNSIGNALED);
    Assert.strictEqual(gl.getSyncParameter(sync, gl.OBJECT_TYPE), gl.SYNC_FENCE);
    Assert.strictEqual(gl.clientWaitSync(sync, 0, 0), gl.TIMEOUT_EXPIRED);
    Assert.strictEqual(gl.getParameter(gl.MAX_CLIENT_WAIT_TIMEOUT_WEBGL), 0);
    Assert.strictEqual(gl.clientWaitSync(sync, 0, 1), gl.WAIT_FAILED);
    Assert.equal(gl.getError(), gl.INVALID_OPERATION, "A wait would stop the loop");
    Assert.strictEqual(gl.getQueryParameter(query, gl.QUERY_RESULT_AVAILABLE), false);
    Assert.equal(gl.getError(), 0, "Unexpected GL error");
    gl.flush();

    var tries = 0;

    (function later() {
        setTimeout(function() {
            var counted = gl.getQueryParameter(query, gl.QUERY_RESULT_AVAILABLE);
            var signaled = gl.getSyncParameter(sync, gl.SYNC_STATUS) == gl.SIGNALED;

            if (!counted || !signaled) {
                Assert(++tries < 100, `Never done : ${counted ? "" : "the query"} ${signaled ? "" : "the sync object"}`);
                later();
                return;
            }

            Assert.strictEqual(gl.getQueryParameter(query, gl.QUERY_RESULT), 3, "The points that were written");
            Assert.strictEqual(gl.clientWaitSync(sync, 0, 0), gl.ALREADY_SIGNALED);
            gl.deleteSync(sync);
            Assert.equal(gl.isSync(sync), false);
            gl.deleteQuery(query);
            Assert.equal(gl.isQuery(query), false);
            Assert.equal(gl.getError(), 0, "Unexpected GL error");
            next();
        }, 20);
    })();
}, 5000);

function errorOf(callback) {
    try {
        callback();
    } catch (e) {
        return String(e.message || e);
    }
    return null;
}

Tests.register("The edges of a path are smoothed", function() {
    var ctx = create(), levels = new Set();

    ctx.clearRect(0, 0, 100, 100);
    ctx.fillStyle = "red";
    ctx.beginPath();
    for (var i = 0; i < 10; i++) {
        var r = i & 1 ? 9 : 20, angle = i * Math.PI / 5 + 0.1;

        ctx[i ? "lineTo" : "moveTo"](50 + Math.cos(angle) * r, 50 + Math.sin(angle) * r);
    }
    ctx.closePath();
    ctx.fill();

    var data = ctx.getImageData(0, 0, 100 * RATIO, 100 * RATIO).data;

    for (var p = 3; p < data.length; p += 4) {
        levels.add(data[p]);
    }

    // 4 samples per pixel give 5 levels, 8 give 9
    Assert(levels.size >= 9, levels.size + " levels");
});

// One circle or one round rectangle is given to Skia as what it is, whatever the matrix (SkiaContext::getPath())
Tests.register("A path that is one shape, and one that isn't anymore", function() {
    var ctx = create();

    ctx.fillStyle = "red";
    ctx.save();
    ctx.translate(30, 30);
    ctx.scale(2, 2);
    ctx.rotate(0.5);
    ctx.beginPath();
    ctx.arc(0, 0, 10, 0, Math.PI * 2);
    ctx.closePath();
    ctx.fill();
    ctx.restore();

    var bounds = inkBounds(ctx, 100, 100);

    Assert(Math.abs(bounds.left - 10) <= 1 && Math.abs(bounds.right - 50) <= 1, "Circle : " + JSON.stringify(bounds));
    assertPixel(ctx, 30, 30, RED, "center of the circle");
    assertPixel(ctx, 13, 13, TRANSPARENT, "corner of the circle");

    // A line after it : the triangle from the end of the circle is filled too
    ctx.clearRect(0, 0, 100, 100);
    ctx.beginPath();
    ctx.arc(30, 30, 20, 0, Math.PI * 2);
    ctx.lineTo(90, 30);
    ctx.lineTo(90, 90);
    ctx.fill();
    assertPixel(ctx, 30, 30, RED, "circle with a triangle");
    assertPixel(ctx, 80, 50, RED, "triangle after the circle");

    // Two shapes
    ctx.clearRect(0, 0, 100, 100);
    ctx.beginPath();
    ctx.roundRect(5, 5, 30, 30, 8);
    ctx.rect(60, 60, 30, 30);
    ctx.fill();
    assertPixel(ctx, 20, 20, RED, "first shape");
    assertPixel(ctx, 75, 75, RED, "second shape");
    assertPixel(ctx, 45, 45, TRANSPARENT, "between them");

    // As a clip
    ctx.clearRect(0, 0, 100, 100);
    ctx.save();
    ctx.scale(2, 2);
    ctx.beginPath();
    ctx.arc(25, 25, 10, 0, Math.PI * 2);
    ctx.clip();
    ctx.fillRect(0, 0, 50, 50);
    ctx.restore();
    assertPixel(ctx, 50, 50, RED, "in the clip");
    assertPixel(ctx, 34, 34, TRANSPARENT, "out of the round clip");
});

// The blur of a shape has a formula, the one of another path is drawn : they look the same
Tests.register("The shadow of a shape is the one of the same path", function() {
    function shadow(shape) {
        var ctx = create();

        ctx.shadowColor = "black";
        ctx.shadowBlur = 12;
        ctx.shadowOffsetX = 200;
        ctx.translate(-200, 0);
        ctx.fillStyle = "red";
        ctx.beginPath();
        shape(ctx);
        ctx.fill();

        return [30, 34, 38, 42, 50, 62, 68].map((x) => pixel(ctx, x, 50)[3]);
    }

    var shapes = {
        circle: [(ctx) => ctx.arc(50, 50, 16, 0, Math.PI * 2),
                 (ctx) => { ctx.arc(50, 50, 16, 0, Math.PI); ctx.arc(50, 50, 16, Math.PI, Math.PI * 2); }],
        rect: [(ctx) => ctx.rect(34, 34, 32, 32),
               (ctx) => { ctx.moveTo(34, 34); ctx.lineTo(50, 34); ctx.lineTo(66, 35); ctx.lineTo(66, 66); ctx.lineTo(34, 66); }],
    };

    for (var name in shapes) {
        var known = shadow(shapes[name][0]), drawn = shadow(shapes[name][1]);

        Assert(known[4] > 150 && known[0] < 100, name + " : " + known);
        known.forEach((alpha, i) => Assert(Math.abs(alpha - drawn[i]) <= 8, name + " : " + known + " and " + drawn));
    }
});

// The arguments of these methods are converted by the types of their C++ parameters (Binding/JSArgs.h)
Tests.register("Canvas2D arguments", function() {
    var ctx = create();

    Assert(/2 passed/.test(errorOf(() => ctx.fillRect(1, 2))), "Missing arguments : " + errorOf(() => ctx.fillRect(1, 2)));
    Assert.equal(errorOf(() => ctx.fillRect(1, 2, 3, 4)), null);
    Assert.equal(ctx.fillRect(1, 2, 3, 4), undefined);
    Assert.equal(ctx.fillRect.length, 4, "Optional arguments aren't counted");
    Assert.equal(ctx.arc.length, 5);

    // Numbers are converted as JS does
    ctx.clearRect(0, 0, 100, 100);
    ctx.fillStyle = "red";
    ctx.fillRect("10", {valueOf: () => 10}, [20], true * 20);
    assertPixel(ctx, 20, 20, RED, "converted arguments");
    assertPixel(ctx, 35, 20, TRANSPARENT, "converted arguments");
    Assert(/symbol/i.test(errorOf(() => ctx.fillRect(Symbol(), 0, 1, 1))), "A value that isn't a number is an error");

    // The optional radius
    ctx.clearRect(0, 0, 100, 100);
    ctx.fillRect(0, 0, 60, 60, 30);
    assertPixel(ctx, 30, 30, RED, "rounded rectangle");
    assertPixel(ctx, 3, 3, TRANSPARENT, "rounded rectangle");
    ctx.clearRect(0, 0, 100, 100);
    ctx.fillRect(0, 0, 60, 60, 30, 0);
    assertPixel(ctx, 3, 3, RED, "rectangle with a null vertical radius");

    // Coordinates aren't truncated
    ctx.clearRect(0, 0, 100, 100);
    ctx.beginPath();
    ctx.arc(50.5, 50.5, 0.45, 0, Math.PI * 2);
    ctx.fill();
    // The pixel of its center, whatever the ratio
    var center = ctx.getImageData(Math.floor(50.5 * RATIO), Math.floor(50.5 * RATIO), 1, 1).data;
    Assert(center[3] > 100, "arc() at 50.5x50.5 : " + center);

    ctx.beginPath();
    ctx.rect(10, 10, 20, 20);
    // The point is in device pixels
    Assert.strictEqual(ctx.isPointInPath(20 * RATIO, 20 * RATIO), true, "isPointInPath() inside");
    Assert.strictEqual(ctx.isPointInPath(45 * RATIO, 15 * RATIO), false, "isPointInPath() outside");
});

Tests.register("WebGL arguments", function() {
    var gl = new Canvas(10, 10).getContext("webgl");
    var program = gl.createProgram(), shader = gl.createShader(gl.VERTEX_SHADER), buffer = gl.createBuffer();

    // The binding generated from the IDL of WebGL (the builds with ANGLE) converts as Web IDL says ; the one
    // written by hand (the OpenGL of the system) by the types of its C++ parameters
    var standard = gl.colorMask.length == 4;

    Assert(new Canvas(10, 10).getContext("experimental-webgl") instanceof WebGLRenderingContext);

    Assert.equal(gl.getError(), 0);
    Assert.equal(gl.isContextLost(), false);
    Assert.equal(gl.clear.length, 1);
    Assert.equal(gl.colorMask.length, standard ? 4 : 0);

    // An object of another class isn't accepted
    [() => gl.attachShader({}, shader), () => gl.attachShader(program, program), () => gl.attachShader(program, null),
     () => gl.linkProgram(shader), () => gl.linkProgram(12), () => gl.useProgram({}), () => gl.useProgram(buffer),
     () => gl.bindBuffer(gl.ARRAY_BUFFER, program), () => gl.bindTexture(gl.TEXTURE_2D, "texture"),
     () => gl.getProgramParameter(shader, gl.LINK_STATUS), () => gl.getAttribLocation(null, "pos"),
     () => gl.getUniformLocation(undefined, "pos"), () => gl.shaderSource({}, "void main() {}"),
     () => gl.getShaderInfoLog(program)].forEach(function(call) {
        if (standard) {
            Assert(/ is not a WebGL/.test(errorOf(call)), String(call) + " : " + errorOf(call));
        } else {
            Assert.equal(errorOf(call), "Invalid argument", String(call));
        }
    });
    Assert(/1 (passed|given)/.test(errorOf(() => gl.attachShader(program))), "Missing argument");

    // Null unbinds
    [() => gl.useProgram(null), () => gl.useProgram(undefined), () => gl.bindBuffer(gl.ARRAY_BUFFER, null),
     () => gl.bindFramebuffer(gl.FRAMEBUFFER, null), () => gl.bindRenderbuffer(gl.RENDERBUFFER, null),
     () => gl.bindTexture(gl.TEXTURE_2D, null), () => gl.bindBuffer(gl.ARRAY_BUFFER, buffer)].forEach(function(call) {
        Assert.equal(errorOf(call), null, String(call));
    });

    gl.shaderSource(shader, "attribute vec2 pos; void main() { gl_Position = vec4(pos, 0.0, 1.0); }");
    gl.compileShader(shader);
    Assert.strictEqual(gl.getShaderParameter(shader, gl.COMPILE_STATUS), standard ? true : 1);
    Assert.strictEqual(gl.getShaderInfoLog(shader), "");
    gl.attachShader(program, shader);

    var fragment = gl.createShader(gl.FRAGMENT_SHADER);
    gl.shaderSource(fragment, "precision mediump float; uniform vec4 color; void main() { gl_FragColor = color; }");
    gl.compileShader(fragment);
    gl.attachShader(program, fragment);
    gl.linkProgram(program);

    Assert.strictEqual(gl.getProgramParameter(program, gl.LINK_STATUS), true);
    gl.useProgram(program);
    Assert.strictEqual(gl.getProgramParameter(program, gl.ATTACHED_SHADERS), 2);
    Assert.strictEqual(typeof gl.getProgramInfoLog(program), "string");
    Assert.strictEqual(gl.getAttribLocation(program, "pos"), 0);
    Assert.strictEqual(gl.getAttribLocation(program, "none"), -1);
    Assert.strictEqual(gl.getUniformLocation(program, "none"), null);
    Assert.equal(typeof gl.getUniformLocation(program, "color"), "object");
    Assert(gl.getUniformLocation(program, "color") !== null, "Location of a uniform");

    if (standard) {
        // As in WebGL : every argument is required
        Assert(/4 arguments required/.test(errorOf(() => gl.colorMask(true, false))), "Missing arguments");
        gl.colorMask(true, false, true, true);
        Assert.equal(gl.getParameter(gl.COLOR_WRITEMASK).join(), "true,false,true,true");
    } else {
        gl.colorMask(true, false);
        Assert.equal(gl.getParameter(gl.COLOR_WRITEMASK).join(), "true,false,true,true", "What isn't given is written");
        gl.colorMask();
        Assert.equal(gl.getParameter(gl.COLOR_WRITEMASK).join(), "true,true,true,true");
    }
    Assert.equal(gl.getError(), 0, "Unexpected GL error");
});

// The shaders are translated by ANGLE, which renames what they declare ("_u" prefix) : these names are valid in
// WebGL but are keywords or functions of the GLSL of OpenGL. The API has to keep the names of the shader.
Tests.registerAsync("WebGL names of the shader variables", function(next) {
    var ctx = createWebGL(10, "precision mediump float;" +
        "struct Light { vec3 color; float power; };" +
        "uniform Light lights[2]; uniform float weights[3]; uniform float smooth; uniform sampler2D texture;" +
        "varying float noperspective;" +
        "float round(float v) { return v * 2.0; }" +
        "void main() {" +
        "    vec3 color = lights[0].color * lights[1].power * weights[2] * round(smooth) * noperspective;" +
        // What the texture is multiplied by is zero, but a driver can't tell : one that could would drop the uniform
        "    gl_FragColor = vec4(color, 1.0) + texture2D(texture, vec2(0.5)) * (smooth - 0.5);" +
        "}",
        "attribute vec2 pos; attribute float centroid; varying float noperspective;" +
        "void main() { noperspective = centroid; gl_Position = vec4(pos, 0.0, 1.0); }");
    var gl = ctx.gl, program = ctx.program;

    Assert(gl.getProgramParameter(program, gl.LINK_STATUS), "The program doesn't link : " + gl.getProgramInfoLog(program));

    ["lights[0].color", "lights[1].power", "weights", "weights[0]", "weights[2]", "smooth", "texture"].forEach(function(name) {
        Assert(gl.getUniformLocation(program, name) !== null, "No location for the uniform " + name);
    });
    Assert.strictEqual(gl.getUniformLocation(program, "unknown"), null, "Location of an unknown uniform");
    Assert(gl.getAttribLocation(program, "pos") >= 0, "No location for the attribute pos");
    Assert(gl.getAttribLocation(program, "centroid") >= 0, "No location for the attribute centroid");
    Assert.equal(gl.getAttribLocation(program, "unknown"), -1, "Location of an unknown attribute");

    var uniforms = [], attributes = [];
    for (var i = 0; i < gl.getProgramParameter(program, gl.ACTIVE_UNIFORMS); i++) {
        uniforms.push(gl.getActiveUniform(program, i).name);
    }
    for (var i = 0; i < gl.getProgramParameter(program, gl.ACTIVE_ATTRIBUTES); i++) {
        attributes.push(gl.getActiveAttrib(program, i).name);
    }
    ["lights[0].color", "lights[1].power", "weights[0]", "smooth", "texture"].forEach(function(name) {
        Assert(uniforms.indexOf(name) != -1, name + " isn't in the active uniforms : " + uniforms);
    });
    Assert.equal(attributes.sort().join(), "centroid,pos", "Active attributes");

    gl.uniform3f(gl.getUniformLocation(program, "lights[0].color"), 0, 1, 0);
    gl.uniform1f(gl.getUniformLocation(program, "lights[1].power"), 2);
    gl.uniform1fv(gl.getUniformLocation(program, "weights"), new Float32Array([0, 0, 0.5]));
    gl.uniform1f(gl.getUniformLocation(program, "smooth"), 0.5);
    gl.uniform1i(gl.getUniformLocation(program, "texture"), 0);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([0, 0, 0, 255]));
    gl.vertexAttrib1f(gl.getAttribLocation(program, "centroid"), 1);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    Assert.equal(gl.getError(), 0, "Unexpected GL error");

    // bindAttribLocation() takes the name of the shader too
    gl.bindAttribLocation(program, 5, "centroid");
    gl.linkProgram(program);
    Assert.equal(gl.getAttribLocation(program, "centroid"), 5, "Location given by bindAttribLocation()");

    readScreen(function(screen) {
        ctx.canvas.removeFromParent();

        assertColor(screen(40, 40), GREEN, "color given by the uniforms");
        next();
    });
}, 3000);

Tests.register("Canvas shader uniforms", function() {
    var canvas = new Canvas(20, 20);
    var program = canvas.getContext("2d").attachFragmentShader(
        "uniform float smooth; uniform vec2 offsets[2];" +
        "void main(void) { gl_FragColor = texture2D(n_texture, n_TexCoord + offsets[1]) * smooth; }");
    var names = program.getActiveUniforms().map(function(uniform) { return uniform.name; });

    Assert(program.getUniformLocation("smooth") >= 0, "No location for the uniform smooth");
    Assert(program.getUniformLocation("offsets") >= 0, "No location for the uniform offsets");
    Assert.equal(program.getUniformLocation("unknown"), -1, "Location of an unknown uniform");
    ["smooth", "offsets[0]"].forEach(function(name) {
        Assert(names.indexOf(name) != -1, name + " isn't in the active uniforms : " + names);
    });
    program.getActiveUniforms().forEach(function(uniform) {
        Assert.equal(uniform.location, program.getUniformLocation(uniform.name), "Location of " + uniform.name);
    });
});

Tests.registerAsync("Canvas composition", function(next) {
    var add = function(parent, color, left, top, size) {
        var canvas = new Canvas(size, size), ctx = canvas.getContext("2d");
        canvas.position = "absolute";
        canvas.left = left;
        canvas.top = top;
        ctx.fillStyle = color;
        ctx.fillRect(0, 0, size, size / 2);
        parent.add(canvas);
        return canvas;
    };
    var plain = add(document.canvas, "red", 10, 10, 40);
    var translucent = add(document.canvas, "blue", 60, 10, 40);
    var shader = add(document.canvas, "red", 110, 10, 40);
    var resized = add(document.canvas, "red", 160, 10, 40);

    translucent.opacity = 0.5;
    shader.getContext("2d").attachFragmentShader(
        "void main(void) { gl_FragColor = texture2D(n_texture, n_TexCoord).grba; }");
    resized.width = 80;
    // The size changes with the next frame
    setTimeout(function() {
        resized.getContext("2d").fillRect(60, 0, 20, 20);
    }, 60);

    readScreen(function(screen) {
        var canvases = [plain, translucent, shader, resized];
        canvases.forEach(function(canvas) { canvas.removeFromParent(); });

        assertColor(screen(30, 20), RED, "top of the canvas");
        assertColor(screen(30, 40), WHITE, "bottom of the canvas");
        assertColor(screen(5, 20), WHITE, "outside of the canvas");
        assertColor(screen(80, 20), [127, 127, 255, 255], "opacity");
        assertColor(screen(130, 20), GREEN, "fragment shader");
        assertColor(screen(180, 20), RED, "content kept after a resize");
        assertColor(screen(230, 20), RED, "content drawn after a resize");
        next();
    });
}, 3000);

Tests.registerAsync("Canvas shader, content and uniforms that change", function(next) {
    var canvas = new Canvas(40, 40), ctx = canvas.getContext("2d");
    var edge = new Canvas(40, 40), edgeCtx = edge.getContext("2d");
    var coord = new Canvas(40, 40), coordCtx = coord.getContext("2d");

    [canvas, edge, coord].forEach(function(c, i) {
        c.position = "absolute";
        c.left = 10 + i * 50;
        c.top = 10;
        document.canvas.add(c);
    });

    ctx.fillStyle = "red";
    ctx.fillRect(0, 0, 40, 40);
    // What is drawn, with one channel replaced by a uniform
    var program = ctx.attachFragmentShader(
        "uniform float blue;" +
        "void main(void) { vec4 c = texture2D(n_texture, n_TexCoord); gl_FragColor = vec4(c.rg, blue * c.a, c.a); }");
    var blue = program.getUniformLocation("blue");

    // Reads on the left of the canvas : nothing there, not its first column repeated
    edgeCtx.fillStyle = "red";
    edgeCtx.fillRect(0, 0, 40, 40);
    edgeCtx.attachFragmentShader(
        "void main(void) { gl_FragColor = texture2D(n_texture, n_TexCoord - vec2(0.5, 0.)); }");

    // gl_FragCoord is relative to the canvas, from its bottom, in pixels
    coordCtx.fillStyle = "red";
    coordCtx.fillRect(0, 0, 40, 40);
    coordCtx.attachFragmentShader(
        "void main(void) { gl_FragColor = gl_FragCoord.y < n_Resolution.y * 0.25 ? vec4(0., 0., 1., 1.) : " +
        "(gl_FragCoord.x < n_Resolution.x * 0.5 ? vec4(0., 1., 0., 1.) : texture2D(n_texture, n_TexCoord)); }");

    // After a failure : only what is displayed is removed, the exception ends the test
    var done = function(failed) {
        [canvas, edge, coord].forEach(function(c) { c.removeFromParent(); });
        if (!failed) next();
    };

    readScreen(function(screen) {
        try {
            assertColor(screen(30, 30), RED, "shader over what was drawn");
            assertColor(screen(70, 30), WHITE, "left half, read out of the canvas");
            assertColor(screen(90, 30), RED, "right half, read from the left one");
            assertColor(screen(120, 45), BLUE, "bottom quarter of the canvas");
            assertColor(screen(120, 20), GREEN, "left half above");
            assertColor(screen(140, 20), RED, "right half above");
        } catch (e) {
            done(true);
            throw e;
        }

        // Something else is drawn : the shader runs over it
        ctx.fillStyle = "#00ff00";
        ctx.fillRect(0, 0, 40, 20);

        readScreen(function(screen) {
            try {
                assertColor(screen(30, 20), GREEN, "shader over what was drawn after");
                assertColor(screen(30, 40), RED, "what wasn't drawn again");
            } catch (e) {
                done(true);
                throw e;
            }

            // Only a uniform changes
            program.uniform1f(blue, 1);

            readScreen(function(screen) {
                try {
                    assertColor(screen(30, 20), [0, 255, 255, 255], "uniform changed, top");
                    assertColor(screen(30, 40), [255, 0, 255, 255], "uniform changed, bottom");
                } catch (e) {
                    done(true);
                    throw e;
                }
                done();
            });
        });
    });
});

Tests.registerAsync("Canvas vertices moved out of the canvas", function(next) {
    var canvas = new Canvas(40, 40), ctx = canvas.getContext("2d");

    canvas.position = "absolute";
    canvas.left = 60;
    canvas.top = 60;
    document.canvas.add(canvas);

    ctx.fillStyle = "red";
    ctx.fillRect(0, 0, 40, 40);

    // The canvas is drawn with a grid of 4x4 vertices, from the top left one.
    // An offset is relative to the window : 1 is half of it, and y goes up
    var x = 20 / (window.innerWidth / 2), y = 20 / (window.innerHeight / 2);

    for (var i = 0; i < 4; i++) {
        // The left column 20px to the left, the bottom row 20px lower
        ctx.setVertexOffset(i * 4, -x, i == 3 ? -y : 0);
        if (i != 0) {
            ctx.setVertexOffset(12 + i, 0, -y);
        }
    }

    var done = function(failed) {
        canvas.removeFromParent();
        if (!failed) next();
    };

    readScreen(function(screen) {
        try {
            assertColor(screen(80, 80), RED, "inside the canvas");
            assertColor(screen(48, 80), RED, "on the left of the canvas");
            assertColor(screen(80, 112), RED, "under the canvas");
            assertColor(screen(48, 112), RED, "corner, left and under");
            assertColor(screen(30, 80), WHITE, "further than the vertices, left");
            assertColor(screen(80, 130), WHITE, "further than the vertices, under");
            assertColor(screen(110, 80), WHITE, "on the right, where no vertex moved");
            assertColor(screen(80, 50), WHITE, "above, where no vertex moved");
        } catch (e) {
            done(true);
            throw e;
        }

        // Back in place : nothing out of the canvas anymore
        for (var i = 0; i < 16; i++) {
            ctx.setVertexOffset(i, 0, 0);
        }

        readScreen(function(screen) {
            try {
                assertColor(screen(80, 80), RED, "inside the canvas, vertices back");
                assertColor(screen(48, 80), WHITE, "left of the canvas, vertices back");
                assertColor(screen(80, 112), WHITE, "under the canvas, vertices back");
            } catch (e) {
                done(true);
                throw e;
            }
            done();
        });
    });
});

Tests.registerAsync("Frames are drawn when what is displayed changes", function(next) {
    var shown = new Canvas(40, 40), shownCtx = shown.getContext("2d");
    var hidden = new Canvas(40, 40), hiddenCtx = hidden.getContext("2d");

    [shown, hidden].forEach(function(canvas, i) {
        canvas.position = "absolute";
        canvas.left = 10 + i * 50;
        canvas.top = 10;
        document.canvas.add(canvas);
    });
    shownCtx.fillStyle = "red";
    shownCtx.fillRect(0, 0, 40, 40);
    hidden.hide();

    // Runs |work| every 20ms for 400ms : the frames run during that time, and the ones of them that drew the window
    var measure = function(work, callback) {
        var before = document.getFrameStats(), runs = 0;
        var timer = setInterval(function() {
            work(runs++);
            if (runs == 20) {
                clearInterval(timer);
                // The frames of the last run
                setTimeout(function() {
                    var after = document.getFrameStats();
                    callback(after.frames - before.frames, after.drawn - before.drawn);
                }, 100);
            }
        }, 20);
    };
    var done = function(failed) {
        [shown, hidden].forEach(function(canvas) { canvas.removeFromParent(); });
        if (!failed) next();
    };
    var check = function(fn) {
        try {
            fn();
            return true;
        } catch (e) {
            done(true);
            throw e;
        }
    };

    // What was just added is drawn first
    setTimeout(function() {
        measure(function() {}, function(frames, drawn) {
            if (!check(function() {
                Assert(frames >= 10, "JS that runs has frames run : " + frames);
                Assert(drawn <= 2, "Nothing changed, but " + drawn + " frames of " + frames + " were drawn");
            })) return;

            measure(function(i) {
                hiddenCtx.fillStyle = (i & 1) ? "blue" : "green";
                hiddenCtx.fillRect(0, 0, 40, 40);
                hidden.left = 60 + i;
            }, function(frames, drawn) {
                if (!check(function() {
                    Assert(drawn <= 2, "A hidden canvas changed, but " + drawn + " frames of " + frames + " were drawn");
                })) return;

                measure(function(i) {
                    shownCtx.fillStyle = (i & 1) ? "blue" : "#00ff00";
                    shownCtx.fillRect(0, 0, 40, 40);
                }, function(frames, drawn) {
                    if (!check(function() {
                        Assert(drawn >= 10, "A canvas was drawn 20 times, but only " + drawn + " frames were drawn");
                    })) return;

                    // And what is displayed is the last thing drawn
                    readScreen(function(screen) {
                        try {
                            assertColor(screen(30, 30), BLUE, "last color drawn");
                        } catch (e) {
                            done(true);
                            throw e;
                        }
                        done();
                    });
                });
            });
        });
    }, 200);
});

Tests.registerAsync("Canvas composition order and clip", function(next) {
    var add = function(parent, color, left, top, size, position) {
        var canvas = new Canvas(size, size), ctx = canvas.getContext("2d");
        canvas.position = position || "absolute";
        canvas.left = left;
        canvas.top = top;
        ctx.fillStyle = color;
        ctx.fillRect(0, 0, size, size);
        parent.add(canvas);
        return canvas;
    };
    // A canvas drawn by its own program between two that aren't
    var bottom = add(document.canvas, "red", 10, 10, 60);
    var middle = add(document.canvas, "red", 30, 10, 60);
    var top = add(document.canvas, "blue", 50, 10, 60);
    // A parent hides what its children draw outside of it
    var parent = add(document.canvas, "red", 150, 10, 40);
    var child = add(parent, "blue", 20, 10, 40, "relative");
    var translucentChild = add(parent, "blue", 0, 30, 10, "relative");

    middle.getContext("2d").attachFragmentShader(
        "void main(void) { gl_FragColor = texture2D(n_texture, n_TexCoord).grba; }");
    parent.overflow = false;
    parent.opacity = 0.5;

    readScreen(function(screen) {
        [bottom, middle, top, parent].forEach(function(canvas) { canvas.removeFromParent(); });

        assertColor(screen(20, 40), RED, "first canvas");
        assertColor(screen(40, 40), GREEN, "canvas with a shader, above the first");
        assertColor(screen(60, 40), BLUE, "last canvas, above the shader");
        assertColor(screen(100, 40), BLUE, "last canvas");

        assertColor(screen(160, 15), [255, 127, 127, 255], "parent");
        // The opacity of the parent is the one of all it has, at once : it isn't seen through its child
        assertColor(screen(180, 30), [127, 127, 255, 255], "child inside its parent");
        assertColor(screen(200, 30), WHITE, "child outside its parent");
        assertColor(screen(180, 55), WHITE, "child under its parent");
        assertColor(screen(155, 45), [127, 127, 255, 255], "second child");
        next();
    });
}, 3000);

// Only the parts of the window that changed are drawn again : each step changes something, the
// window must then show what drawing everything gives (also what is above, under and next to it)
Tests.registerAsync("Window drawn again where it changed", function(next) {
    const GREY = [128, 128, 128, 255], YELLOW = [255, 255, 0, 255], DARK = [64, 64, 64, 255];
    var all = [];
    var paint = function(canvas, color) {
        var ctx = canvas.getContext("2d");
        ctx.fillStyle = color;
        ctx.fillRect(0, 0, 400, 400);
    };
    var add = function(parent, color, left, top, width, height, recorded, position) {
        var canvas = new Canvas(width, height);
        canvas.getContext("2d", { record: !!recorded });
        canvas.position = position || "absolute";
        canvas.left = left;
        canvas.top = top;
        parent.add(canvas);
        paint(canvas, color);
        if (parent == document.canvas) {
            all.push(canvas);
        }
        return canvas;
    };

    var backdrop = add(document.canvas, "rgb(128, 128, 128)", 0, 0, 300, 170);
    var a = add(document.canvas, "blue", 20, 20, 80, 80);
    // Above a part of the previous one, without surface
    var b = add(document.canvas, "#00ff00", 80, 80, 40, 40, true);
    var c = add(document.canvas, "red", 200, 20, 30, 30, true);
    var d = add(document.canvas, "red", 250, 120, 30, 30);
    // A parent that hides the half of its child
    var parent = add(document.canvas, "black", 140, 100, 40, 40);
    var child = add(parent, "blue", 20, 0, 40, 40, false, "relative");
    var above;

    parent.overflow = false;

    var before = document.getFrameStats(), small = null;

    var steps = [
        [function(done) { done(); }, [
            [30, 30, BLUE, "first canvas"], [90, 90, GREEN, "second canvas, above the first"],
            [110, 110, GREEN, "second canvas"], [215, 35, RED, "third canvas"],
            [265, 135, RED, "fourth canvas"], [150, 60, GREY, "backdrop"],
            [150, 110, BLACK, "parent"], [170, 110, BLUE, "child in its parent"],
            [190, 110, GREY, "child out of its parent"]]],

        [function(done) { paint(a, "yellow"); done(); }, [
            [30, 30, YELLOW, "canvas drawn again"], [90, 90, GREEN, "canvas above the one drawn again"],
            [110, 110, GREEN, "canvas next to the one drawn again"], [150, 60, GREY, "backdrop"]]],

        [function(done) { c.left = 160; done(); }, [
            [215, 35, GREY, "where the canvas was"], [175, 35, RED, "where the canvas is"],
            [265, 135, RED, "a canvas that didn't move"]]],

        // Two canvases far from each other, drawn in turn : a frame is drawn in an image of
        // the window that doesn't have what the previous frames changed
        [function(done) {
            var frame = 0, stats = document.getFrameStats();
            var step = function() {
                if (frame == 12) {
                    var after = document.getFrameStats();
                    small = [after.partial - stats.partial, after.pixels - stats.pixels,
                             after.drawn - stats.drawn];
                    return done();
                }
                if (frame & 1) {
                    paint(d, frame == 11 ? "#00ff00" : "black");
                } else {
                    paint(c, frame == 10 ? "blue" : "black");
                }
                frame++;
                requestAnimationFrame(step);
            };
            requestAnimationFrame(step);
        }, [
            [175, 35, BLUE, "canvas drawn at a frame"], [265, 135, GREEN, "canvas drawn at the next frame"],
            [30, 30, YELLOW, "a canvas that wasn't drawn"], [150, 60, GREY, "backdrop"],
            [215, 35, GREY, "where the canvas was"]]],

        [function(done) { b.opacity = 0.5; done(); }, [
            [90, 90, [127, 255, 0, 255], "translucent canvas above another"],
            [110, 110, [64, 191, 64, 255], "translucent canvas above the backdrop"],
            [30, 30, YELLOW, "canvas under"]]],

        [function(done) { a.hide(); done(); }, [
            [30, 30, GREY, "hidden canvas"], [90, 90, [64, 191, 64, 255], "canvas above the hidden one"]]],

        [function(done) { a.show(); b.removeFromParent(); done(); }, [
            [30, 30, YELLOW, "canvas shown again"], [90, 90, YELLOW, "under the removed canvas"],
            [110, 110, GREY, "where the removed canvas was"]]],

        [function(done) { child.left = 0; done(); }, [
            [150, 110, BLUE, "child moved in its parent"], [170, 110, BLUE, "child moved in its parent"],
            [190, 110, GREY, "out of the parent"]]],

        [function(done) { parent.left = 100; done(); }, [
            [110, 110, BLUE, "child of the parent that moved"], [150, 110, GREY, "where the parent was"],
            [170, 110, GREY, "where the child was"]]],

        [function(done) { above = add(document.canvas, "white", 25, 25, 40, 40); done(); }, [
            [30, 30, WHITE, "new canvas"], [80, 80, YELLOW, "next to the new canvas"]]],

        // Another order : everything is drawn again
        [function(done) { a.bringToFront(); done(); }, [
            [30, 30, YELLOW, "canvas brought to front"], [110, 110, BLUE, "another canvas"]]],

        [function(done) { paint(backdrop, "rgb(64, 64, 64)"); done(); }, [
            [150, 60, DARK, "backdrop drawn again"], [30, 30, YELLOW, "above the backdrop"],
            [175, 35, BLUE, "above the backdrop"], [265, 135, GREEN, "above the backdrop"],
            [110, 110, BLUE, "above the backdrop"]]],

        // Between two pixels
        [function(done) { d.left = 240.5; d.top = 110.5; done(); }, [
            [255, 125, GREEN, "canvas moved between two pixels"], [275, 145, DARK, "where it was"],
            [238, 125, DARK, "next to it"]]],

        [function(done) { c.width = 15; done(); }, [
            [185, 35, DARK, "what a smaller canvas doesn't cover anymore"], [150, 60, DARK, "backdrop"]]],

        [function(done) { all.concat([above]).forEach(function(canvas) { canvas.removeFromParent(); }); done(); }, [
            [30, 30, WHITE, "everything removed"], [150, 60, WHITE, "everything removed"],
            [265, 135, WHITE, "everything removed"]]]
    ];

    var run = function(i) {
        if (i == steps.length) {
            var after = document.getFrameStats();

            Assert.equal(after.mismatches, before.mismatches,
                "Frames that aren't what drawing everything gives (NIDIUM_VERIFY_REDRAW)");

            // Where parts of the window can be drawn alone, 12 small canvases aren't 12 windows
            // (each image of the window is drawn entirely the first time)
            if (small[0] > 0) {
                var screen = document.getScreenData();

                Assert(small[1] < 4 * screen.width * screen.height + small[2] * 100 * 100 * RATIO * RATIO,
                    small[2] + " frames drew " + small[1] + " pixels for canvases of 30x30");
            }
            return next();
        }

        steps[i][0](function() {
            readScreen(function(screen) {
                try {
                    steps[i][1].forEach(function(check) {
                        assertColor(screen(check[0], check[1]), check[2], "step " + i + ", " + check[3]);
                    });
                } catch (e) {
                    all.concat(above ? [above] : []).forEach(function(canvas) { canvas.removeFromParent(); });
                    throw e;
                }
                run(i + 1);
            });
        });
    };

    run(0);
}, 10000);

// A canvas without surface records what is drawn : it's drawn on the window at each frame
function createRecorded(width, height) {
    var canvas = new Canvas(width || 100, height || 100);
    var ctx = canvas.getContext("2d", { record: true });

    ctx.canvas = canvas;

    return ctx;
}

Tests.register("Canvas without surface", function() {
    var canvas = new Canvas(100, 100);

    Assert.strictEqual(canvas.ownSurface, true, "A canvas has a surface by default");

    var ctx = canvas.getContext("2d", { record: true });
    Assert.strictEqual(canvas.ownSurface, false, "A context that records has no surface");
    Assert.strictEqual(canvas.getContext("2d"), ctx, "The same context");
    Assert.strictEqual(canvas.getContext("2d", { record: false }), ctx, "A canvas that has a context doesn't read the options");
    Assert.strictEqual(canvas.ownSurface, false, "...and keeps recording");
    ctx.fillStyle = "red";
    ctx.fillRect(10, 10, 50, 50);
    Assert.strictEqual(canvas.ownSurface, false, "Drawing doesn't need a surface");
    Assert.equal(canvas.width, 100);

    // Reading pixels does
    assertPixel(ctx, 20, 20, RED, "what was recorded");
    assertPixel(ctx, 80, 80, TRANSPARENT, "what was recorded");
    Assert.strictEqual(canvas.ownSurface, true, "Reading pixels gives a surface");

    ctx.fillStyle = "blue";
    ctx.fillRect(60, 60, 20, 20);
    assertPixel(ctx, 70, 70, BLUE, "drawn on the surface");

    // Asked once the context exists
    var later = createRecorded();
    later.fillStyle = "red";
    later.fillRect(0, 0, 10, 10);
    later.canvas.ownSurface = true;
    Assert.strictEqual(later.canvas.ownSurface, true);
    assertPixel(later, 5, 5, RED);
    later.canvas.ownSurface = false;
    Assert.strictEqual(later.canvas.ownSurface, true, "A surface is kept");

    // Without the option, a context has a surface
    [undefined, null, {}, { record: false }, { record: undefined }, { record: 0 }].forEach(function(options) {
        var surface = new Canvas(10, 10);

        surface.getContext("2d", options);
        Assert.strictEqual(surface.ownSurface, true, "A surface with " + JSON.stringify(options));
    });

    // The older way : the property, before the context. The option, when it's given, is what counts
    var older = new Canvas(10, 10);
    older.ownSurface = false;
    Assert.strictEqual(older.ownSurface, false, "Set before the context");
    older.getContext("2d");
    Assert.strictEqual(older.ownSurface, false, "The property, before the context");

    older = new Canvas(10, 10);
    older.ownSurface = false;
    older.getContext("2d", { record: false });
    Assert.strictEqual(older.ownSurface, true, "The option, over the property");

    // The pixels of a surface with its own size are stretched to the canvas : it isn't a record
    var sized = new Canvas(10, 10);
    sized.getContext("2d", { record: true, surfaceSize: { width: 4, height: 4 } });
    Assert.strictEqual(sized.ownSurface, true, "A surface with its own size");

    // The other contexts don't record
    var gl = new Canvas(10, 10);
    if (gl.getContext("webgl", { record: true })) {
        Assert.strictEqual(gl.ownSurface, true, "WebGL");
    }
});

// The same drawing on a canvas with a surface and on one that gets its surface while it's drawn
Tests.register("Canvas without surface, state kept when it gets one", function() {
    var draw = function(ctx, promote) {
        ctx.fillStyle = "red";
        ctx.save();
        ctx.translate(10, 10);
        ctx.beginPath();
        ctx.rect(0, 0, 40, 40);
        ctx.clip();
        ctx.save();
        ctx.fillStyle = "blue";
        ctx.translate(20, 0);
        ctx.scale(2, 2);
        ctx.beginPath();
        ctx.arc(10, 10, 10, 0, Math.PI * 2);
        ctx.clip();
        ctx.fillRect(0, 0, 5, 5);
        promote(ctx);
        // Clipped by the circle and by the rectangle
        ctx.fillRect(0, 5, 50, 50);
        ctx.restore();
        // Red, translated, clipped by the rectangle only
        ctx.fillRect(0, 30, 100, 100);
        ctx.restore();
        ctx.fillRect(80, 80, 10, 10);
    };
    var reference = create(), recorded = createRecorded();

    draw(reference, function() {});
    draw(recorded, function(ctx) {
        Assert.strictEqual(ctx.canvas.ownSurface, false);
        ctx.getImageData(0, 0, 1, 1);
        Assert.strictEqual(ctx.canvas.ownSurface, true);
    });

    for (var y = 2; y < 100; y += 4) {
        for (var x = 2; x < 100; x += 4) {
            assertColor(pixel(recorded, x, y), pixel(reference, x, y), "pixel at " + x + "x" + y);
        }
    }
    // The drawing is what is expected
    assertPixel(reference, 35, 25, BLUE);
    assertPixel(reference, 45, 45, RED);
    assertPixel(reference, 85, 85, RED);
    assertPixel(reference, 60, 45, TRANSPARENT);
});

Tests.register("Canvas without surface, operations that need pixels", function() {
    var filled = function() {
        var ctx = createRecorded();
        ctx.fillStyle = "red";
        ctx.fillRect(0, 0, 100, 100);
        return ctx;
    };
    var ctx = filled();

    // Clearing everything forgets what was recorded
    ctx.clearRect(0, 0, 100, 100);
    Assert.strictEqual(ctx.canvas.ownSurface, false, "clearRect() of the whole canvas");
    ctx.fillStyle = "blue";
    ctx.fillRect(0, 0, 10, 10);
    ctx.canvas.clear();
    Assert.strictEqual(ctx.canvas.ownSurface, false, "clear()");
    ctx.fillRect(50, 50, 10, 10);
    assertPixel(ctx, 5, 5, TRANSPARENT, "cleared");
    assertPixel(ctx, 55, 55, BLUE, "drawn after clear()");

    // A part
    ctx = filled();
    ctx.clearRect(10, 10, 20, 20);
    Assert.strictEqual(ctx.canvas.ownSurface, true, "clearRect() of a part");
    assertPixel(ctx, 20, 20, TRANSPARENT);
    assertPixel(ctx, 50, 50, RED);

    // clear() inside a clip
    ctx = filled();
    ctx.beginPath();
    ctx.rect(0, 0, 50, 50);
    ctx.clip();
    ctx.canvas.clear();
    assertPixel(ctx, 20, 20, TRANSPARENT, "clear() in the clip");
    assertPixel(ctx, 70, 70, RED, "clear() out of the clip");

    ctx = filled();
    ctx.globalCompositeOperation = "destination-out";
    Assert.strictEqual(ctx.canvas.ownSurface, true, "globalCompositeOperation");
    ctx.fillRect(0, 0, 50, 50);
    assertPixel(ctx, 20, 20, TRANSPARENT, "destination-out");
    assertPixel(ctx, 70, 70, RED, "destination-out");

    ctx = filled();
    var data = ctx.getImageData(0, 0, 10 * RATIO, 10 * RATIO);
    var other = createRecorded();
    other.putImageData(data, 20 * RATIO, 20 * RATIO);
    Assert.strictEqual(other.canvas.ownSurface, true, "putImageData()");
    assertPixel(other, 25, 25, RED, "putImageData()");
    assertPixel(other, 5, 5, TRANSPARENT, "putImageData()");

    // Drawn in another canvas
    ctx = filled();
    other = createRecorded();
    other.drawImage(ctx.canvas, 10, 10, 20, 20);
    Assert.strictEqual(other.canvas.ownSurface, false, "Drawing a canvas");
    assertPixel(other, 20, 20, RED, "drawImage(canvas)");
    assertPixel(other, 50, 50, TRANSPARENT, "drawImage(canvas)");

    // Its size changes
    ctx = filled();
    ctx.canvas.width = 150;
    Assert.strictEqual(ctx.canvas.ownSurface, false, "Resized");
});

Tests.registerAsync("Canvas without surface on the window", function(next) {
    var add = function(parent, color, left, top, size, ownSurface, position) {
        var canvas = new Canvas(size, size);
        var ctx = canvas.getContext("2d", { record: !ownSurface });
        canvas.position = position || "absolute";
        canvas.left = left;
        canvas.top = top;
        ctx.fillStyle = color;
        ctx.fillRect(0, 0, size, size / 2);
        parent.add(canvas);
        return canvas;
    };
    // Between two canvases with a surface, and the other way
    var canvases = [
        add(document.canvas, "red", 10, 10, 60, true),
        add(document.canvas, "#00ff00", 30, 10, 60, false),
        add(document.canvas, "blue", 50, 10, 60, true),
        add(document.canvas, "red", 130, 10, 60, false),
        add(document.canvas, "#00ff00", 150, 10, 60, true),
        add(document.canvas, "blue", 170, 10, 60, false)
    ];
    // Opacity : as a whole, what is drawn twice isn't more opaque
    var translucent = add(document.canvas, "blue", 250, 10, 40, false);
    translucent.getContext("2d").fillRect(0, 0, 20, 20);
    translucent.opacity = 0.5;
    // Clipped by its parent, and by its own size
    var parent = add(document.canvas, "red", 310, 10, 40, false);
    var child = add(parent, "blue", 20, 10, 40, false, "relative");
    parent.overflow = false;
    child.getContext("2d").fillRect(-10, 0, 100, 5);
    // A shader needs the texture of a surface
    var shader = add(document.canvas, "red", 370, 10, 40, false);
    shader.getContext("2d").attachFragmentShader(
        "void main(void) { gl_FragColor = texture2D(n_texture, n_TexCoord).grba; }");
    // A second row : a phone is 440 points wide
    // Cleared and drawn again at each frame : still no surface
    var repainted = add(document.canvas, "red", 30, 80, 40, false), frames = 0;
    // Drawn bit by bit without being cleared : it gets one
    var appended = add(document.canvas, "red", 90, 80, 40, false);
    var resized = add(document.canvas, "red", 150, 80, 40, false);
    // Each frame draws what the previous one drew, plus this
    (function frame() {
        var ctx = repainted.getContext("2d");

        frames++;
        repainted.clear();
        ctx.fillStyle = "blue";
        ctx.fillRect(0, 0, 20, 20);

        appended.getContext("2d").fillRect(frames, 30, 1, 10);

        if (frames == 3) {
            // The size changed with the first frame
            resized.getContext("2d").fillRect(60, 0, 20, 20);
        }

        if (frames < 12) {
            requestAnimationFrame(frame);
        } else {
            check();
        }
    })();

    resized.width = 80;

    canvases.push(translucent, parent, shader, repainted, appended, resized);

    var check = () => readScreen(function(screen) {
        var ownSurface = canvases.map(function(canvas) { return canvas.ownSurface; });
        canvases.forEach(function(canvas) { canvas.removeFromParent(); });

        assertColor(screen(20, 20), RED, "first canvas");
        assertColor(screen(40, 20), GREEN, "canvas without surface above the first");
        assertColor(screen(60, 20), BLUE, "last canvas");
        assertColor(screen(140, 20), RED, "first canvas without surface");
        assertColor(screen(160, 20), GREEN, "canvas above the first");
        assertColor(screen(180, 20), BLUE, "last canvas without surface");
        assertColor(screen(20, 50), WHITE, "bottom of a canvas");

        assertColor(screen(260, 15), [127, 127, 255, 255], "opacity, drawn twice");
        assertColor(screen(280, 15), [127, 127, 255, 255], "opacity");

        assertColor(screen(320, 15), RED, "parent");
        assertColor(screen(340, 25), BLUE, "child in its parent");
        assertColor(screen(325, 22), RED, "the child doesn't draw out of its size");
        assertColor(screen(360, 25), WHITE, "child out of its parent");

        assertColor(screen(390, 20), GREEN, "fragment shader");
        assertColor(screen(40, 90), BLUE, "drawn again at each frame");
        assertColor(screen(60, 90), WHITE, "cleared at each frame");
        assertColor(screen(100, 90), RED, "drawn bit by bit");
        assertColor(screen(92, 115), RED, "drawn bit by bit, first frames");
        assertColor(screen(170, 90), RED, "content kept after a resize");
        assertColor(screen(220, 90), RED, "content drawn after a resize");

        Assert.strictEqual(ownSurface[1], false, "No surface needed to be displayed");
        Assert.strictEqual(ownSurface[6], false, "No surface needed for the opacity");
        Assert.strictEqual(ownSurface[8], true, "A shader needs a surface");
        Assert.strictEqual(ownSurface[9], false, "No surface needed when it's cleared");
        Assert.strictEqual(ownSurface[10], true, "A canvas drawn bit by bit needs a surface");
        Assert.strictEqual(ownSurface[11], false, "No surface needed after a resize");
        next();
    });
}, 8000);

// A record that costs to draw (a path, a shadow) and doesn't change is kept as an image
Tests.registerAsync("Canvas without surface, record kept as an image", function(next) {
    var add = function(left, opacity) {
        var canvas = new Canvas(40, 40);
        canvas.getContext("2d", { record: true });
        canvas.position = "absolute";
        canvas.left = left;
        canvas.top = 10;
        canvas.opacity = opacity || 1;
        document.canvas.add(canvas);
        return canvas;
    };
    var triangle = function(canvas, color) {
        var ctx = canvas.getContext("2d");

        canvas.clear();
        ctx.fillStyle = color;
        ctx.beginPath();
        ctx.moveTo(0, 0);
        ctx.lineTo(40, 0);
        ctx.lineTo(0, 40);
        ctx.fill();
    };
    var unchanged = add(10), changed = add(60), translucent = add(110, 0.5), shadow = add(160);
    var canvases = [unchanged, changed, translucent, shadow];

    triangle(unchanged, "red");
    triangle(changed, "red");
    // Two shapes over each other
    var ctx = translucent.getContext("2d");
    ctx.fillStyle = "blue";
    ctx.fillRect(0, 0, 40, 40);
    ctx.fillRect(0, 0, 20, 20);

    ctx = shadow.getContext("2d");
    ctx.fillStyle = "red";
    ctx.shadowColor = "blue";
    ctx.shadowBlur = 2;
    ctx.shadowOffsetY = 20;
    ctx.fillRect(0, 0, 40, 10);

    // Frames are only drawn when something happens
    var frames = 0;
    (function frame() {
        frames++;

        if (frames == 10) {
            // Once it's an image
            triangle(changed, "blue");
        }

        if (frames < 20) {
            requestAnimationFrame(frame);
        } else {
            check();
        }
    })();

    var check = () => readScreen(function(screen) {
        var ownSurface = canvases.map(function(canvas) { return canvas.ownSurface; });
        canvases.forEach(function(canvas) { canvas.removeFromParent(); });

        assertColor(screen(20, 20), RED, "path");
        assertColor(screen(45, 45), WHITE, "out of the path");
        assertColor(screen(70, 20), BLUE, "path drawn again");
        assertColor(screen(115, 15), [127, 127, 255, 255], "translucent, drawn twice");
        assertColor(screen(140, 40), [127, 127, 255, 255], "translucent");
        assertColor(screen(180, 15), RED, "shape with a shadow");
        assertColor(screen(180, 35), BLUE, "shadow");
        ownSurface.forEach(function(value) {
            Assert.strictEqual(value, false, "The canvas itself has no surface");
        });
        next();
    });
}, 8000);

// The surface of a canvas is replaced when it draws a lot of big paths
Tests.register("Canvas.roundRect", function() {
    var ctx = create();

    // A path
    ctx.fillStyle = "#ff0000";
    ctx.beginPath();
    ctx.roundRect(10, 10, 80, 80, 30);
    ctx.fill();

    assertPixel(ctx, 50, 50, RED, "Inside");
    assertPixel(ctx, 12, 12, TRANSPARENT, "The corner is round");
    assertPixel(ctx, 50, 12, RED, "The side isn't");

    // A clip
    ctx = create();
    ctx.save();
    ctx.beginPath();
    ctx.roundRect(10, 10, 80, 80, 30);
    ctx.clip();
    ctx.fillStyle = "#0000ff";
    ctx.fillRect(0, 0, 100, 100);
    ctx.restore();

    assertPixel(ctx, 50, 50, BLUE, "Inside the clip");
    assertPixel(ctx, 12, 12, TRANSPARENT, "The corner of the clip");
    assertPixel(ctx, 5, 50, TRANSPARENT, "Outside the clip");

    // The color is the one of before save() too
    ctx.fillRect(0, 0, 5, 5);
    assertPixel(ctx, 2, 2, BLACK, "The clip is gone after restore()");
});

Tests.register("Canvas.boxShadow", function() {
    var ctx = create();

    // Around the box only
    ctx.boxShadow(20, 20, 40, 40, 0, 10, 10, 0, 0, "#00ff00");

    assertPixel(ctx, 65, 65, GREEN, "The shadow, moved");
    assertPixel(ctx, 65, 40, GREEN, "On the side");
    assertPixel(ctx, 40, 40, TRANSPARENT, "Nothing under the box");
    assertPixel(ctx, 15, 15, TRANSPARENT, "Nothing where it isn't");
    assertPixel(ctx, 75, 75, TRANSPARENT, "Not further");

    // Bigger than the box
    ctx = create();
    ctx.boxShadow(20, 20, 40, 40, 0, 0, 0, 0, 5, "rgba(255, 0, 0, 1)");

    assertPixel(ctx, 17, 40, RED, "Spread on the left");
    assertPixel(ctx, 62, 40, RED, "And on the right");
    assertPixel(ctx, 40, 40, TRANSPARENT, "Not under the box");
    assertPixel(ctx, 12, 40, TRANSPARENT, "Not further than the spread");

    // Blurred : it fades
    ctx = create();
    ctx.boxShadow(30, 30, 40, 40, 0, 0, 0, 16, 0, "#000000");

    var near = pixel(ctx, 27, 50)[3], far = pixel(ctx, 20, 50)[3];

    Assert(near > far && far > 0 && near < 255, "A blurred shadow fades : " + near + ", " + far);
    assertPixel(ctx, 50, 50, TRANSPARENT, "Nothing under the box");

    // Inside the box only
    ctx = create();
    ctx.boxShadow(20, 20, 60, 60, 0, 10, 10, 0, 0, "#0000ff", true);

    assertPixel(ctx, 25, 50, BLUE, "The inner shadow, on the left");
    assertPixel(ctx, 50, 25, BLUE, "And at the top");
    assertPixel(ctx, 50, 50, TRANSPARENT, "Not in the middle");
    assertPixel(ctx, 75, 75, TRANSPARENT, "Nor at the other end");
    assertPixel(ctx, 15, 50, TRANSPARENT, "Nor outside");

    // Round corners
    ctx = create();
    ctx.boxShadow(20, 20, 60, 60, 30, 0, 0, 0, 4, "#ff0000");

    assertPixel(ctx, 18, 50, RED, "Around a round box");
    assertPixel(ctx, 21, 21, TRANSPARENT, "Its corner is round too");
});

Tests.register("Canvas.boxBorders", function() {
    var ctx = create();
    var YELLOW = [255, 255, 0, 255];

    // Four sides, each with its width and its color
    ctx.boxBorders(10, 10, 80, 80, 0, [10, 20, 10, 20], ["#ff0000", "#00ff00", "#0000ff", "#ffff00"]);

    assertPixel(ctx, 50, 15, RED, "Top");
    assertPixel(ctx, 80, 50, GREEN, "Right");
    assertPixel(ctx, 50, 85, BLUE, "Bottom");
    assertPixel(ctx, 20, 50, YELLOW, "Left");
    assertPixel(ctx, 50, 50, TRANSPARENT, "Nothing inside");
    assertPixel(ctx, 5, 50, TRANSPARENT, "Nor outside");

    // They meet on the diagonal of the corner
    assertPixel(ctx, 24, 13, RED, "The top side, over the diagonal");
    assertPixel(ctx, 14, 17, YELLOW, "The left side, under it");
    assertPixel(ctx, 76, 13, RED, "The top side, at its other end");
    assertPixel(ctx, 86, 17, GREEN, "The right side, under it");

    // A side without color
    ctx = create();
    ctx.boxBorders(10, 10, 80, 80, 0, [10, 10, 10, 10], ["#ff0000", null, "#ff0000", "#ff0000"]);

    assertPixel(ctx, 50, 15, RED, "A side with a color");
    assertPixel(ctx, 85, 50, TRANSPARENT, "The side without color");
    assertPixel(ctx, 88, 13, TRANSPARENT, "Its half of the corner");

    // Borders of a box without size : triangles
    ctx = create();
    ctx.boxBorders(10, 10, 80, 80, 0, [40, 40, 40, 40], [null, null, "#0000ff", null]);

    assertPixel(ctx, 50, 80, BLUE, "The triangle of the bottom side");
    assertPixel(ctx, 50, 55, BLUE, "Up to the middle");
    assertPixel(ctx, 50, 40, TRANSPARENT, "Not over the middle");
    assertPixel(ctx, 20, 60, TRANSPARENT, "Nor on the left side");

    // Round corners, with sides that differ
    ctx = create();
    ctx.boxBorders(10, 10, 80, 80, 20, [4, 4, 4, 12], ["#ff0000", "#ff0000", "#ff0000", "#0000ff"]);

    assertPixel(ctx, 12, 12, TRANSPARENT, "The corner is round");
    assertPixel(ctx, 16, 50, BLUE, "The thick side");
    assertPixel(ctx, 50, 12, RED, "A thin side");
    assertPixel(ctx, 50, 50, TRANSPARENT, "Nothing inside");
    assertPixel(ctx, 24, 24, TRANSPARENT, "The inside has a round corner too");
    assertPixel(ctx, 20, 30, BLUE, "The thick side, in the corner");

    // One color : one shape
    ctx = create();
    ctx.boxBorders(10, 10, 80, 80, 20, [4, 4, 4, 12], ["#ff0000", "#ff0000", "#ff0000", "#ff0000"]);

    assertPixel(ctx, 16, 50, RED, "A side");
    assertPixel(ctx, 17, 20, RED, "In the corner");
    assertPixel(ctx, 12, 12, TRANSPARENT, "Out of the round corner");
    assertPixel(ctx, 50, 50, TRANSPARENT, "Nothing inside");
});

Tests.registerAsync("Canvas with a lot of big paths", function(next) {
    var canvases = [false, true].map(function(withClip, i) {
        var canvas = new Canvas(300, 300), ctx = canvas.getContext("2d"), frame = 0;

        canvas.position = "absolute";
        canvas.left = i * 320;
        canvas.top = 10;
        document.canvas.add(canvas);

        ctx.fillStyle = "red";
        ctx.fillRect(0, 0, 20, 20);
        ctx.translate(10, 0);
        ctx.strokeStyle = "blue";
        ctx.lineWidth = 10;

        if (withClip) {
            ctx.save();
            ctx.beginPath();
            ctx.rect(0, 0, 150, 300);
            ctx.clip();
        }

        (function draw() {
            for (var k = 0; k < 20; k++) {
                ctx.beginPath();
                ctx.moveTo(30, 50);
                ctx.bezierCurveTo(100, 50, 200, 50, 260, 50);
                ctx.lineTo(260, 280);
                ctx.lineTo(30, 280);
                ctx.stroke();
            }
            if (++frame < 6) {
                setTimeout(draw, 20);
            }
        })();

        return canvas;
    });

    setTimeout(function() {
        var contexts = canvases.map(function(canvas) { return canvas.getContext("2d"); });

        readScreen(function(screen) {
            contexts.forEach(function(ctx, i) {
                assertPixel(ctx, 10, 10, RED, "previous content");
                assertPixel(ctx, 80, 50, BLUE, "path");
                assertPixel(ctx, 270, 150, i ? TRANSPARENT : BLUE, "path outside of the clip");
                assertPixel(ctx, 150, 150, TRANSPARENT, "middle of the path");
                assertColor(screen(i * 320 + 10, 20), RED, "previous content, on screen");
                assertColor(screen(i * 320 + 80, 60), BLUE, "path, on screen");
            });
            canvases.forEach(function(canvas) { canvas.removeFromParent(); });
            next();
        });
    }, 250);
}, 4000);

Tests.register("Canvas2D colors of CSS", function() {
    var ctx = create(10, 10);
    var color = function(text) {
        ctx.clearRect(0, 0, 10, 10);
        ctx.fillStyle = text;
        ctx.fillRect(0, 0, 10, 10);
        return pixel(ctx, 5, 5);
    };

    assertColor(color("#f00"), RED, "#rgb");
    assertColor(color("#00ff00"), GREEN, "#rrggbb");
    assertColor(color("#0000ffff"), BLUE, "#rrggbbaa");
    assertColor(color("#ff000080"), [255, 0, 0, 128], "#rrggbbaa, translucent");
    assertColor(color("#00f8"), [0, 0, 255, 136], "#rgba");
    assertColor(color("rgb(255, 0, 0)"), RED, "rgb()");
    assertColor(color("rgb(0 255 0)"), GREEN, "rgb() with spaces");
    assertColor(color("rgb(0% 0% 100%)"), BLUE, "rgb() with percentages");
    assertColor(color("rgba(0, 0, 255, 0.5)"), [0, 0, 255, 128], "rgba()");
    assertColor(color("rgb(0 0 255 / 50%)"), [0, 0, 255, 128], "rgb() with an alpha in percents");
    assertColor(color("hsl(0, 100%, 50%)"), RED, "hsl() with percentages");
    assertColor(color("hsl(120, 100, 50)"), GREEN, "hsl() without");
    assertColor(color("hsl(240deg 100% 50%)"), BLUE, "hsl() with spaces and a unit");
    assertColor(color("hsla(-120, 100%, 50%, 0.5)"), [0, 0, 255, 128], "hsla(), negative hue");
    assertColor(color("hsl(0, 0%, 100%)"), WHITE, "hsl() without saturation");
    assertColor(color("blue"), BLUE, "a name");
    assertColor(color("transparent"), TRANSPARENT, "transparent");
    assertColor(color("rgb(1e2, 0, 0)"), [100, 0, 0, 255], "an exponent");
});

Tests.register("Canvas2D dashes and strokes with a transform", function() {
    var ctx = create(60, 30);

    ctx.lineWidth = 2;
    ctx.strokeStyle = "red";
    ctx.setLineDash([4, 4]);
    ctx.beginPath();
    ctx.moveTo(0, 5);
    ctx.lineTo(40, 5);
    ctx.stroke();
    assertPixel(ctx, 2, 5, RED, "first dash");
    assertPixel(ctx, 6, 5, TRANSPARENT, "first gap");
    assertPixel(ctx, 10, 5, RED, "second dash");
    Assert.equal(ctx.getLineDash().join(), "4,4");

    // An odd list is repeated, an invalid one is ignored, and the state keeps them
    ctx.save();
    ctx.setLineDash([3]);
    ctx.setLineDash([2, -1]);
    ctx.lineDashOffset = 4;
    Assert.equal(ctx.getLineDash().join(), "3,3");
    Assert.equal(ctx.lineDashOffset, 4);
    ctx.restore();
    Assert.equal(ctx.getLineDash().join(), "4,4");
    Assert.equal(ctx.lineDashOffset, 0);
    ctx.setLineDash([]);
    Assert.equal(ctx.getLineDash().length, 0);

    // strokeRect() is dashed too
    ctx.setLineDash([4, 4]);
    ctx.strokeRect(0, 10, 40, 100);
    assertPixel(ctx, 2, 10, RED, "dash of a rectangle");
    assertPixel(ctx, 6, 10, TRANSPARENT, "gap of a rectangle");
    ctx.setLineDash([]);

    // The width of a stroke is the one of the transform it's drawn with
    ctx.clearRect(0, 0, 60, 30);
    ctx.save();
    ctx.scale(2, 2);
    ctx.beginPath();
    ctx.moveTo(0, 8);
    ctx.lineTo(30, 8);
    ctx.stroke();
    ctx.restore();
    assertPixel(ctx, 20, 12, TRANSPARENT, "above a line scaled twice");
    assertPixel(ctx, 20, 15, RED, "top of a line scaled twice");
    assertPixel(ctx, 20, 17, RED, "bottom of a line scaled twice");
    assertPixel(ctx, 20, 20, TRANSPARENT, "under a line scaled twice");

    // The points keep the transform they were added with
    ctx.clearRect(0, 0, 60, 30);
    ctx.beginPath();
    ctx.save();
    ctx.translate(20, 0);
    ctx.moveTo(0, 5);
    ctx.lineTo(20, 5);
    ctx.restore();
    ctx.stroke();
    assertPixel(ctx, 10, 5, TRANSPARENT, "before a translated line");
    assertPixel(ctx, 30, 5, RED, "a translated line");

    // What is read is what was set
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fontText = "bold 12px Menlo";
    ctx.save();
    ctx.textAlign = "right";
    ctx.fontText = "";
    ctx.restore();
    Assert.equal(ctx.textAlign, "center");
    Assert.equal(ctx.textBaseline, "middle");
    Assert.equal(ctx.fontText, "bold 12px Menlo");
});

Tests.registerAsync("Canvas.setSurfaceSize", function(next) {
    // 10x5 pixels stretched to 100x50 points
    var canvas = new Canvas(100, 50);
    canvas.position = "absolute";
    canvas.left = 10;
    canvas.top = 10;

    Assert.equal(canvas.setSurfaceSize(10, 5), true, "Before its context");

    var ctx = canvas.getContext("2d");
    ctx.fillStyle = "red";
    ctx.fillRect(0, 0, 5, 5);
    ctx.fillStyle = "blue";
    ctx.fillRect(5, 0, 5, 5);
    document.canvas.add(canvas);

    // Its units are its pixels, whatever the display is
    assertColor(Array.from(ctx.getImageData(2, 2, 1, 1).data), RED, "left half of the surface");
    assertColor(Array.from(ctx.getImageData(9, 4, 1, 1).data), BLUE, "last pixel of the surface");
    Assert.equal(ctx.getImageData(0, 0, 100, 100).data.length > 0, true);

    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.fillStyle = "#00ff00";
    ctx.fillRect(0, 4, 1, 1);
    assertColor(Array.from(ctx.getImageData(0, 4, 1, 1).data), GREEN, "after setTransform()");
    assertColor(Array.from(ctx.getImageData(1, 4, 1, 1).data), RED, "one pixel only");

    // A canvas that follows its layout can't change once it drew
    var other = new Canvas(10, 10);
    other.getContext("2d");
    Assert.equal(other.setSurfaceSize(4, 4), false, "After its context");

    // WebGL : 4x4 pixels in 60x60 points
    var canvas3d = new Canvas(60, 60);
    canvas3d.position = "absolute";
    canvas3d.left = 130;
    canvas3d.top = 10;
    canvas3d.setSurfaceSize(4, 4);

    var gl = canvas3d.getContext("webgl");
    document.canvas.add(canvas3d);
    Assert.equal(Array.from(gl.getParameter(gl.VIEWPORT)).join(), "0,0,4,4", "viewport of the surface");
    gl.viewport(0, 0, 4, 4);
    Assert.equal(Array.from(gl.getParameter(gl.VIEWPORT)).join(), "0,0,4,4", "viewport in pixels");
    gl.clearColor(0, 1, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);

    // The window is read once frames were drawn
    setTimeout(function() {
        gl.clear(gl.COLOR_BUFFER_BIT);

        readScreen(function(screen) {
            assertColor(screen(10 + 20, 10 + 20), RED, "left half, on screen");
            assertColor(screen(10 + 80, 10 + 20), BLUE, "right half, on screen");
            assertColor(screen(10 + 97, 10 + 3), BLUE, "top right corner, on screen");
            assertColor(screen(130 + 5, 10 + 5), GREEN, "WebGL, on screen");
            assertColor(screen(130 + 55, 10 + 55), GREEN, "WebGL stretched, on screen");

            // More pixels : the same place
            Assert.equal(canvas.setSurfaceSize(20, 10), true, "Another size");
            ctx.setTransform(1, 0, 0, 1, 0, 0);
            ctx.clearRect(0, 0, 20, 10);
            ctx.fillStyle = "blue";
            ctx.fillRect(0, 0, 20, 5);
            ctx.fillStyle = "red";
            ctx.fillRect(0, 5, 20, 5);
            assertColor(Array.from(ctx.getImageData(19, 9, 1, 1).data), RED, "last pixel of the new surface");

            readScreen(function(screen) {
                assertColor(screen(10 + 90, 10 + 10), BLUE, "top half, on screen");
                assertColor(screen(10 + 90, 10 + 40), RED, "bottom half, on screen");
                canvas.removeFromParent();
                canvas3d.removeFromParent();
                next();
            });
        });
    }, 250);
}, 4000);

// getContext(type, { surfaceSize }) : what setSurfaceSize() gives before the context
Tests.registerAsync("Canvas.getContext surfaceSize", function(next) {
    // 10x5 pixels stretched to 100x50 points
    var canvas = new Canvas(100, 50);
    canvas.position = "absolute";
    canvas.left = 10;
    canvas.top = 10;

    var ctx = canvas.getContext("2d", { surfaceSize: { width: 10, height: 5 } });
    ctx.fillStyle = "red";
    ctx.fillRect(0, 0, 5, 5);
    ctx.fillStyle = "blue";
    ctx.fillRect(5, 0, 5, 5);
    document.canvas.add(canvas);

    // Its units are its pixels, whatever the display is
    assertColor(Array.from(ctx.getImageData(2, 2, 1, 1).data), RED, "left half of the surface");
    assertColor(Array.from(ctx.getImageData(9, 4, 1, 1).data), BLUE, "last pixel of the surface");
    Assert.equal(ctx.getImageData(0, 0, 100, 100).width, 100);

    // A canvas that has a context keeps the size of its surface
    Assert.strictEqual(canvas.getContext("2d", { surfaceSize: { width: 50, height: 50 } }), ctx);
    assertColor(Array.from(ctx.getImageData(9, 4, 1, 1).data), BLUE, "the same surface");
    assertColor(Array.from(ctx.getImageData(20, 4, 1, 1).data), TRANSPARENT, "nothing more");

    // The option, over what setSurfaceSize() said before
    var twice = new Canvas(10, 10);
    twice.setSurfaceSize(2, 2);
    var small = twice.getContext("2d", { surfaceSize: { width: 6, height: 6 } });
    small.fillStyle = "red";
    small.fillRect(0, 0, 6, 6);
    assertColor(Array.from(small.getImageData(5, 5, 1, 1).data), RED, "the size of the option");

    // What isn't a size
    [4, "10x10", {}, { width: 10 }, { width: 10, height: "a" }, { width: Infinity, height: 10 }].forEach(function(size) {
        var bad = new Canvas(10, 10), thrown = false;

        try {
            bad.getContext("2d", { surfaceSize: size });
        } catch (e) {
            thrown = true;
        }

        Assert(thrown, "surfaceSize: " + JSON.stringify(size) + " should throw");
        Assert.equal(bad.setSurfaceSize(4, 4), true, "...and leave the canvas without context");
    });

    // Less than a pixel : one
    var tiny = new Canvas(10, 10).getContext("2d", { surfaceSize: { width: 0, height: -3 } });
    Assert.equal(tiny.getImageData(0, 0, 1, 1).data.length, 4);

    // null and undefined : no size of its own
    var plain = new Canvas(10, 10);
    plain.getContext("2d", { surfaceSize: null });
    Assert.equal(plain.setSurfaceSize(4, 4), false, "A surface that follows the layout");

    // WebGL : 4x4 pixels in 60x60 points
    var canvas3d = new Canvas(60, 60);
    canvas3d.position = "absolute";
    canvas3d.left = 130;
    canvas3d.top = 10;

    var gl = canvas3d.getContext("webgl", { surfaceSize: { width: 4, height: 4 } });
    document.canvas.add(canvas3d);
    Assert.equal(Array.from(gl.getParameter(gl.VIEWPORT)).join(), "0,0,4,4", "viewport of the surface");
    gl.clearColor(0, 1, 0, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);

    // The window is read once frames were drawn
    setTimeout(function() {
        gl.clear(gl.COLOR_BUFFER_BIT);

        readScreen(function(screen) {
            assertColor(screen(10 + 20, 10 + 20), RED, "left half, on screen");
            assertColor(screen(10 + 80, 10 + 20), BLUE, "right half, on screen");
            assertColor(screen(10 + 97, 10 + 3), BLUE, "top right corner, on screen");
            assertColor(screen(130 + 5, 10 + 5), GREEN, "WebGL, on screen");
            assertColor(screen(130 + 55, 10 + 55), GREEN, "WebGL stretched, on screen");

            // setSurfaceSize() gives it another size after
            Assert.equal(canvas.setSurfaceSize(20, 10), true, "Another size");
            canvas.removeFromParent();
            canvas3d.removeFromParent();
            next();
        });
    }, 250);
}, 4000);

// getContext("2d", { record: true }) : nothing to read, what is drawn is on the window
Tests.registerAsync("Canvas.getContext record", function(next) {
    var canvas = new Canvas(60, 40);
    canvas.position = "absolute";
    canvas.left = 10;
    canvas.top = 10;

    var ctx = canvas.getContext("2d", { record: true });
    ctx.fillStyle = "red";
    ctx.fillRect(0, 0, 30, 40);
    ctx.fillStyle = "blue";
    ctx.fillRect(30, 0, 30, 40);
    document.canvas.add(canvas);

    readScreen(function(screen) {
        try {
            assertColor(screen(10 + 10, 10 + 20), RED, "left half, on screen");
            assertColor(screen(10 + 50, 10 + 20), BLUE, "right half, on screen");
            Assert.strictEqual(canvas.ownSurface, false, "Displayed without a surface");
        } finally {
            canvas.removeFromParent();
        }
        next();
    });
}, 4000);

// The texture of a record that left the window is given back, and drawn again from the record when it shows
Tests.registerAsync("Canvas without surface, image given back out of sight", function(next) {
    var paints = 0;
    var add = function(left, color) {
        var canvas = new Canvas(40, 40);
        canvas.position = "absolute";
        canvas.left = left;
        canvas.top = 10;
        canvas.addEventListener("paint", function() {
            var ctx = canvas.getContext("2d", { record: true });

            paints++;
            canvas.clear();
            ctx.fillStyle = color;
            // A path : the record is kept as an image
            ctx.beginPath();
            ctx.moveTo(0, 0);
            ctx.lineTo(40, 0);
            ctx.lineTo(0, 40);
            ctx.fill();
        });
        document.canvas.add(canvas);
        return canvas;
    };
    var moved = add(10, "red"), hidden = add(60, "red"), changed = add(110, "red");
    var canvases = [moved, hidden, changed];

    var frames = 0;
    (function frame() {
        frames++;

        if (frames == 10) {
            // Cached by now : out of the window, hidden
            moved.left = -200;
            hidden.hide();
            changed.left = -200;
        }

        if (frames == 15) {
            // Drawn while out of sight, in another color
            var ctx = changed.getContext("2d");
            changed.clear();
            ctx.fillStyle = "blue";
            ctx.fillRect(0, 0, 40, 40);
        }

        if (frames == 20) {
            moved.left = 10;
            hidden.show();
            changed.left = 110;
        }

        if (frames < 30) {
            requestAnimationFrame(frame);
        } else {
            check();
        }
    })();

    var check = () => readScreen(function(screen) {
        canvases.forEach(function(canvas) { canvas.removeFromParent(); });

        assertColor(screen(20, 20), RED, "moved out and back");
        assertColor(screen(45, 45), WHITE, "out of the path, moved");
        assertColor(screen(70, 20), RED, "hidden and shown");
        assertColor(screen(95, 45), WHITE, "out of the path, hidden");
        assertColor(screen(145, 45), BLUE, "drawn while out of sight");
        Assert.strictEqual(paints, 3, "Shown again without a paint event");
        next();
    });
}, 4000);

// The walk of a frame doesn't go into a canvas that is out of the clip with all it has : what it has is still
// placed when asked, drawn when it comes into the clip, and what scrolls is as high as it should
Tests.registerAsync("Canvas out of the clip, what it has", function(next) {
    var after = function(count, then) {
        requestAnimationFrame(function frame() {
            if (--count <= 0) {
                then();
            } else {
                requestAnimationFrame(frame);
            }
        });
    };
    var colors = ["red", "blue", "#00ff00"];
    // 100 points seen of rows of 40 : two and a half
    var box = new Canvas({ layout: {
        position: "absolute", left: 10, top: 10, width: 100, height: 100, flexDirection: "column", overflow: "scroll"
    } });
    var rows = [], squares = [], paints = [];

    box.scrollableY = true;

    for (var i = 0; i < 10; i++) {
        (function(i) {
            var row = new Canvas({ layout: { height: 40, flexShrink: 0 } });
            var square = new Canvas({ layout: { width: 20, height: 20, marginLeft: 10, marginTop: 10, flexShrink: 0 } });

            paints[i] = 0;
            square.addEventListener("paint", function() {
                var ctx = square.getContext("2d", { record: true });

                paints[i]++;
                square.clear();
                ctx.fillStyle = colors[i % 3];
                ctx.fillRect(0, 0, 20, 20);
            });
            row.add(square);
            box.add(row);
            rows.push(row);
            squares.push(square);
        })(i);
    }

    // In the second row, shown later : it would be in the clip once the box is scrolled (it's placed from the box)
    var late = new Canvas({ layout: { position: "absolute", left: 70, top: 250, width: 20, height: 20 } });
    late.getContext("2d", { record: true }).fillRect(0, 0, 20, 20);
    late.hide();
    rows[1].add(late);

    document.canvas.add(box);

    // What fails is thrown once the box is out of the way of the next tests
    var step = function(check) {
        return function(screen) {
            try {
                check(screen);
            } catch (e) {
                box.removeFromParent();
                throw e;
            }
        };
    };
    var end = function() {
        box.removeFromParent();
        next();
    };

    after(5, function() { readScreen(step(function(screen) {
        assertColor(screen(10 + 20, 10 + 20), RED, "first row");
        assertColor(screen(10 + 20, 10 + 60), BLUE, "second row");
        Assert.strictEqual(paints.join(""), "1110000000", "Only what is in the clip is painted");
        Assert.strictEqual(box.innerHeight, 400, "What it scrolls : the ten rows");
        // Never in the clip, its row neither
        Assert.strictEqual(squares[8].getDimensions().atop, 10 + 8 * 40 + 10, "Placed when asked, out of the clip");
        Assert.strictEqual(squares[8].getDimensions().aleft, 10 + 10);

        box.scrollTop = 240;
        after(5, function() { readScreen(step(function(screen) {
            assertColor(screen(10 + 20, 10 + 20), RED, "seventh row, scrolled to");
            assertColor(screen(10 + 20, 10 + 60), BLUE, "eighth row");
            assertColor(screen(10 + 60, 10 + 20), WHITE, "nothing else yet");
            Assert.strictEqual(paints.join(""), "1110001110", "Painted when it comes into the clip");
            Assert.strictEqual(squares[0].getDimensions().atop, 10 - 240 + 10, "Placed when asked, scrolled out");
            Assert.strictEqual(squares[9].getDimensions().atop, 10 - 240 + 360 + 10);
            Assert.strictEqual(rows[9].getDimensions().atop, 10 - 240 + 360);

            // Something of a row that is out of the clip comes into it : its layout, then a canvas that is shown
            squares[0].marginLeft = 50;
            squares[0].marginTop = 250;
            late.show();
            after(5, function() { readScreen(step(function(screen) {
                assertColor(screen(10 + 60, 10 + 20), RED, "moved into the clip, its row out of it");
                assertColor(screen(10 + 80, 10 + 20), BLACK, "shown, its row out of the clip");
                Assert.strictEqual(box.innerHeight, 400, "The same height scrolled");

                squares[0].marginLeft = 10;
                squares[0].marginTop = 10;
                late.opacity = 0;
                // What is scrolled, with rows the walk doesn't go into
                var more = new Canvas({ layout: { height: 40, flexShrink: 0 } });
                box.add(more);
                after(5, function() { readScreen(step(function(screen) {
                    assertColor(screen(10 + 60, 10 + 20), WHITE, "moved back");
                    assertColor(screen(10 + 80, 10 + 20), WHITE, "transparent");
                    Assert.strictEqual(box.innerHeight, 440, "A row more");

                    late.opacity = 1;
                    more.hide();
                    after(5, function() { readScreen(step(function(screen) {
                        assertColor(screen(10 + 80, 10 + 20), BLACK, "opaque again");
                        Assert.strictEqual(box.innerHeight, 400, "A hidden row isn't scrolled");
                        Assert.strictEqual(paints.join(""), "1110001110", "Nothing was painted again");
                        end();
                    })); });
                })); });
            })); });
        })); });
    })); });
}, 8000);

// A surface only goes to another canvas when its own can paint again
Tests.registerAsync("Canvas surface kept while out of sight", function(next) {
    var after = function(count, then) {
        requestAnimationFrame(function frame() {
            if (--count <= 0) {
                then();
            } else {
                requestAnimationFrame(frame);
            }
        });
    };
    var box = new Canvas({ layout: {
        position: "absolute", left: 10, top: 10, width: 200, height: 60, flexDirection: "column", overflow: "scroll"
    } });
    box.scrollableY = true;

    // Drawn once, scrolled out ; drawn once, hidden ; painted by a listener, scrolled out
    var once = new Canvas(90, 24), hidden = new Canvas(90, 24), painted = new Canvas(90, 24);
    var filler = new Canvas({ layout: { height: 400, flexShrink: 0 } });
    var lost = { once: 0, hidden: 0, painted: 0 }, paints = 0;

    [once, hidden, painted, filler].forEach(function(canvas) { box.add(canvas); });
    document.canvas.add(box);

    once.addEventListener("contextlost", function() { lost.once++; });
    hidden.addEventListener("contextlost", function() { lost.hidden++; });
    painted.addEventListener("contextlost", function() { lost.painted++; });
    painted.addEventListener("paint", function() {
        var ctx = painted.getContext("2d");

        paints++;
        ctx.fillStyle = "#00ff00";
        ctx.fillRect(0, 0, 90, 24);
    });

    var others = [];

    // Once they are laid out : a surface is found by its size
    after(3, function() {
        var ctx = once.getContext("2d");
        ctx.fillStyle = "red";
        ctx.fillRect(0, 0, 90, 24);

        ctx = hidden.getContext("2d");
        ctx.fillStyle = "blue";
        ctx.fillRect(0, 0, 90, 24);

        after(5, function() {
            box.scrollTop = 200;
            hidden.hide();

            after(10, function() {
                // Three canvases of the same size need a surface
                for (var i = 0; i < 3; i++) {
                    var other = new Canvas(90, 24);
                    other.position = "absolute";
                    other.left = 10 + i * 100;
                    other.top = 100;
                    document.canvas.add(other);
                    other.getContext("2d").fillRect(0, 0, 90, 24);
                    others.push(other);
                }

                after(5, function() {
                    box.scrollTop = 0;
                    hidden.show();

                    after(5, function() { readScreen(function(screen) {
                        var paintedSurface = painted.ownSurface;

                        others.forEach(function(canvas) { canvas.removeFromParent(); });
                        box.removeFromParent();

                        assertColor(screen(10 + 20, 10 + 10), RED, "drawn once, scrolled out and back");
                        assertColor(screen(10 + 20, 10 + 24 + 10), BLUE, "drawn once, hidden and shown");
                        assertColor(screen(10 + 20, 10 + 48 + 10), GREEN, "painted by a listener");
                        Assert.strictEqual(lost.once + lost.hidden, 0, "What was drawn once keeps its surface");
                        Assert.strictEqual(lost.painted, 1, "What a listener paints gives its surface");
                        Assert.strictEqual(paints, 2, "And is painted again when it shows");
                        Assert.strictEqual(paintedSurface, true);
                        next();
                    }); });
                });
            });
        });
    });
}, 8000);

// A document of SVG is an image, drawn again at each size : not the pixels of a small one, stretched
Tests.registerAsync("Image of SVG", function(next) {
    var svg = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 10"><circle cx="5" cy="5" r="5" fill="red"/></svg>';
    var image = new Image();

    image.addEventListener("error", function() {
        throw new Error("An image of SVG wasn't loaded");
    });
    image.addEventListener("load", function() {
        var ctx = create();

        Assert.strictEqual(image.width, 10, "The size of its viewBox");
        Assert.strictEqual(image.height, 10);

        // Ten times bigger : a point next to the edge of the disc is all red, or not drawn at all
        ctx.drawImage(image, 0, 0, 100, 100);
        assertPixel(ctx, 50, 50, RED, "center");
        assertPixel(ctx, 16, 16, RED, "inside, next to the edge");
        assertPixel(ctx, 12, 12, TRANSPARENT, "outside, next to the edge");
        assertPixel(ctx, 2, 2, TRANSPARENT, "corner");

        // A part of it, in a part of the canvas
        ctx.clearRect(0, 0, 100, 100);
        ctx.drawImage(image, 0, 0, 5, 5, 50, 50, 50, 50);
        assertPixel(ctx, 90, 90, RED, "the top left quarter, drawn in the bottom right one");
        assertPixel(ctx, 54, 54, TRANSPARENT, "its corner");
        assertPixel(ctx, 20, 20, TRANSPARENT, "nothing elsewhere");
        next();
    });

    image.src = new TextEncoder().encode(svg).buffer;
}, 4000);

// What nidium keeps to draw faster has a budget
Tests.register("window.cacheBudget", function() {
    var budget = window.cacheBudget;

    Assert.strictEqual(typeof budget, "number");
    Assert.ok(budget >= 8 * 1024 * 1024, "A budget by default");
    Assert.strictEqual(typeof window.cacheUsage, "number");
    Assert.ok(window.cacheUsage >= 0);

    window.cacheBudget = 64 * 1024 * 1024;
    Assert.strictEqual(window.cacheBudget, 64 * 1024 * 1024);
    Assert.ok(window.cacheUsage <= 64 * 1024 * 1024, "What is kept fits in it");
    // Never less than what a frame needs
    window.cacheBudget = 1;
    Assert.strictEqual(window.cacheBudget, 8 * 1024 * 1024);

    [0, -1, NaN, Infinity].forEach(function(value) {
        var thrown = false;

        try {
            window.cacheBudget = value;
        } catch (e) {
            thrown = true;
        }

        Assert.ok(thrown, value + " isn't a budget");
    });

    window.cacheBudget = budget;
    Assert.strictEqual(window.cacheBudget, budget);
});

// With OpenGL, a context, a shader or vertices that move change the main context Skia draws with : Skia is told
// so. Until 2026-12-20 what it drew next in the same turn was lost.
Tests.register("Canvas drawn after another canvas changed the GL state", function() {
    var keep = [];
    var disturbances = {
        "a WebGL context": function() {
            var g = new Canvas(64, 64);
            keep.push(g);
            g.getContext("webgl");
        },
        "vertices that move": function() {
            var o = new Canvas(64, 64), ctx = o.getContext("2d");
            keep.push(o);
            document.canvas.add(o);
            ctx.fillRect(0, 0, 10, 10);
            ctx.getImageData(0, 0, 1, 1);
            ctx.setVertexOffset(0, 5, 5);
        },
        "a shader": function() {
            var o = new Canvas(64, 64), ctx = o.getContext("2d");
            keep.push(o);
            document.canvas.add(o);
            ctx.fillRect(0, 0, 10, 10);
            ctx.getImageData(0, 0, 1, 1);
            ctx.attachFragmentShader("precision mediump float; void main() { gl_FragColor = vec4(0.0, 0.0, 1.0, 1.0); }");
        }
    };

    try {
        Object.keys(disturbances).forEach(function(name) {
            var canvas = new Canvas(100, 100), ctx = canvas.getContext("2d");

            keep.push(canvas);
            document.canvas.add(canvas);
            ctx.fillStyle = "red";
            ctx.fillRect(0, 0, 100, 100);
            // Skia draws and reads : it now remembers what it bound
            assertPixel(ctx, 10, 10, RED, name + ", before");

            disturbances[name]();

            ctx.fillStyle = "#00ff00";
            ctx.fillRect(0, 0, 100, 100);
            assertPixel(ctx, 10, 10, GREEN, name + ", after");
        });
    } finally {
        keep.forEach(function(canvas) { canvas.removeFromParent(); });
    }
});

Tests.registerAsync("document.toDataArray", function(next) {
    var data = document.toDataArray().data;

    Assert.equal(Array.from(data.slice(0, 8)).join(), "137,80,78,71,13,10,26,10", "Not a PNG");
    next();
}, 2000);

})();

// Reading one that held a color crashed
Tests.register("Context2D : fillStyle and strokeStyle are read back", function() {
    var ctx = new Canvas(10, 10).getContext("2d");
    var gradient = ctx.createLinearGradient(0, 0, 10, 0);

    ["fillStyle", "strokeStyle"].forEach(function(name) {
        Assert.equal(typeof ctx[name], "string", name + " by default");
        ctx[name] = "red";
        Assert.equal(ctx[name], "#ff0000");
        ctx[name] = "rgba(0, 0, 255, 0.5)";
        Assert(/^rgba\(0, ?0, ?255, ?0?\.5/.test(ctx[name]), ctx[name]);
        ctx[name] = gradient;
        Assert.equal(ctx[name], gradient);
        ctx.save();
        ctx[name] = "#00ff00";
        Assert.equal(ctx[name], "#00ff00");
        ctx.restore();
        Assert.equal(ctx[name], gradient);
    });
});

// Past the end of what a canvas scrolls : it follows the fingers, then comes back. Its position stays at the end.
Tests.registerAsync("Canvas scrolled past its end", async function(next) {
    var START = 0, END = 2, GESTURE = 1;
    var frames = async function(count) {
        while (count-- > 0) {
            await new Promise(function(done) { requestAnimationFrame(done); });
        }
    };
    var box = new Canvas(100, 100), content = new Canvas(100, 400);

    box.position = "absolute";
    box.left = box.top = 0;
    box.overflow = false;
    box.scrollableY = true;

    var ctx = box.getContext("2d");
    ctx.fillStyle = "#0000ff";
    ctx.fillRect(0, 0, 100, 100);
    ctx = content.getContext("2d");
    ctx.fillStyle = "#ff0000";
    ctx.fillRect(0, 0, 100, 400);

    box.add(content);
    document.canvas.add(box);

    // The first line that is red, in points
    var edge = async function() {
        await frames(4);

        var screen = document.getScreenData(), ratio = screen.width / window.innerWidth;

        for (var y = 0; y < 100; y++) {
            if (screen.data[(Math.round((y + 0.25) * ratio) * screen.width + Math.round(50 * ratio)) * 4] > 200) {
                return y;
            }
        }

        return -1;
    };

    try {
        Assert.equal(box.overscrollBehavior, "auto");
        Assert.equal(await edge(), 0, "at its start");
        window.scrollWheel(50, 50, 0, -40, START, GESTURE);

        var pulled = await edge();

        Assert(pulled > 10 && pulled < 40, "pulled by " + pulled);
        Assert.equal(box.scrollTop, 0);
        window.scrollWheel(50, 50, 0, 0, END, GESTURE);
        await new Promise(function(done) { setTimeout(done, 1000); });
        Assert.equal(await edge(), 0, "back");

        box.overscrollBehavior = "none";
        Assert.equal(box.overscrollBehavior, "none");
        window.scrollWheel(50, 50, 0, -40, START, GESTURE);
        Assert.equal(await edge(), 0, "none");
        window.scrollWheel(50, 50, 0, 0, END, GESTURE);

        // A listener that cancels everything doesn't keep it there
        box.overscrollBehavior = "contain";
        window.scrollWheel(50, 50, 0, -40, START, GESTURE);
        Assert(await edge() > 10, "contain");
        box.addEventListener("scroll", function(ev) { ev.preventDefault(); });
        window.scrollWheel(50, 50, 0, 0, END, GESTURE);
        await new Promise(function(done) { setTimeout(done, 1000); });
        Assert.equal(await edge(), 0, "back, whatever a listener says");
    } finally {
        box.removeFromParent();
    }

    next();
}, 10000);

// Scrolled by half a point, what is drawn moves by one pixel of a display that has two for a point, and stays sharp
Tests.registerAsync("Canvas scrolled by half a point", async function(next) {
    var box = new Canvas(100, 100), content = new Canvas(100, 400), ctx = content.getContext("2d");

    box.position = "absolute";
    box.left = box.top = 0;
    box.overflow = false;
    box.scrollableY = true;
    ctx.fillStyle = "#0000ff";
    ctx.fillRect(0, 0, 100, 50);
    ctx.fillStyle = "#ff0000";
    ctx.fillRect(0, 50, 100, 350);
    box.add(content);
    document.canvas.add(box);

    // The first line of pixels that is red, and how many are neither red nor blue
    var edge = async function() {
        for (var i = 0; i < 4; i++) {
            await new Promise(function(done) { requestAnimationFrame(done); });
        }

        var screen = document.getScreenData(), ratio = screen.width / window.innerWidth, first = -1, mixed = 0;

        for (var y = 0; y < 100 * ratio; y++) {
            var at = (y * screen.width + Math.round(50 * ratio)) * 4;
            var red = screen.data[at], blue = screen.data[at + 2];

            if (red > 200 && blue < 100 && first < 0) {
                first = y;
            } else if (!(red > 200 && blue < 100) && !(blue > 200 && red < 100)) {
                mixed++;
            }
        }

        return { first: first, mixed: mixed, ratio: ratio };
    };

    try {
        var before = await edge();

        for (var top of [10, 10.5, 11, 11.2]) {
            box.scrollTop = top;

            var now = await edge();

            Assert.equal(before.first - now.first, Math.round(top * now.ratio), "scrolled by " + top);
            Assert.equal(now.mixed, 0, "sharp at " + top);
        }
    } finally {
        box.removeFromParent();
    }

    next();
}, 5000);
