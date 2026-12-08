/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Check the colors of some pixels, unlike Canvas.js which needs reference screenshots.

(function() {

const TRANSPARENT = [0, 0, 0, 0], BLACK = [0, 0, 0, 255], WHITE = [255, 255, 255, 255];
const RED = [255, 0, 0, 255], GREEN = [0, 255, 0, 255], BLUE = [0, 0, 255, 255];

// Pixels are read in device pixels, everything else is in logical ones
const RATIO = (function() {
    var ctx = new Canvas(10, 10).getContext("2d");
    ctx.fillRect(0, 0, 10, 10);
    return ctx.getImageData(15, 15, 1, 1).data[3] ? 2 : 1;
})();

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
    ctx.shadowOffsetX = 30 * RATIO;
    ctx.fillRect(10, 10, 20, 20);
    assertPixel(ctx, 20, 20, RED);
    assertPixel(ctx, 50, 20, BLUE, "shadow");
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

Tests.register("Canvas2D drawImage (Canvas)", function() {
    var canvas = new Canvas(20, 20), source = canvas.getContext("2d"), ctx = create();

    source.fillStyle = "red";
    source.fillRect(0, 0, 20, 20);
    ctx.drawImage(canvas, 10, 10, 50, 50);
    assertPixel(ctx, 30, 30, RED);
    assertPixel(ctx, 70, 70, TRANSPARENT);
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
        ctx.shadowOffsetX = 50 * RATIO;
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

Tests.registerAsync("document.toDataArray", function(next) {
    var data = document.toDataArray().data;

    Assert.equal(Array.from(data.slice(0, 8)).join(), "137,80,78,71,13,10,26,10", "Not a PNG");
    next();
}, 2000);

})();
