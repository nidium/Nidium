/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// That WebGL starts, and draws, with the driver there is. The CI decides on this one, in each distribution of Linux :
// the other tests of WebGL are in CanvasPixels.js

(function() {

function draw(type, version) {
    const canvas = new Canvas(32, 32), gl = canvas.getContext(type);

    Assert(gl, type + " : no context");
    Assert.equal(gl.getParameter(gl.VERSION).indexOf(version), 0, type + " : " + gl.getParameter(gl.VERSION));

    const program = gl.createProgram();
    [
        [gl.VERTEX_SHADER, "attribute vec2 pos; void main() { gl_Position = vec4(pos, 0.0, 1.0); }"],
        [gl.FRAGMENT_SHADER, "precision mediump float; void main() { gl_FragColor = vec4(0.0, 1.0, 0.0, 1.0); }"]
    ].forEach(([kind, source]) => {
        const shader = gl.createShader(kind);
        gl.shaderSource(shader, source);
        gl.compileShader(shader);
        Assert(gl.getShaderParameter(shader, gl.COMPILE_STATUS), type + " : " + gl.getShaderInfoLog(shader));
        gl.attachShader(program, shader);
    });
    gl.bindAttribLocation(program, 0, "pos");
    gl.linkProgram(program);
    gl.useProgram(program);

    gl.clearColor(0, 0, 1, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);

    // The bottom half
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 0, 1, 0]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

    const at = (x, y) => {
        const pixel = new Uint8Array(4);
        gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
        return Array.from(pixel).join();
    };

    Assert.equal(at(4, 4), "0,255,0,255", type + " : what is drawn");
    Assert.equal(at(4, gl.drawingBufferHeight - 4), "0,0,255,255", type + " : around it");

    // Skia takes what the canvas shows
    const copy = new Canvas(32, 32).getContext("2d");
    copy.drawImage(canvas, 0, 0);
    Assert.equal(Array.from(copy.getImageData(4, 4, 1, 1).data).join(), "0,0,255,255", type + " : on a 2D canvas");

    Assert.equal(gl.getError(), 0, type + " : an error");
}

Tests.register("WebGL and WebGL 2 start and draw", function() {
    draw("webgl", "WebGL 1.0");
    draw("webgl2", "WebGL 2.0");
});

}());
