/*
    What WebGL costs, with WebGL 1 only : what the two bindings have.

        NIDIUM_MUTE=1 nidium tests/bench/webgl/index.nml [--seconds=2]

    Each case is run for |seconds|, a frame at each refresh, and gives three times, in milliseconds, the median of
    its frames : what the script and its calls take ("js", the processor), the time until the GPU is done too
    ("all", with finish()), and the same with the frame shown in the window ("shown").
*/
const option = (name, value) => {
    const found = process.argv.find((a) => a.startsWith(`--${name}=`));
    return found ? parseFloat(found.slice(name.length + 3)) : value;
};
const kSeconds = option("seconds", 2);
const kWidth = 1280, kHeight = 800;

const canvas = new Canvas(kWidth, kHeight);
document.canvas.add(canvas);
const gl = canvas.getContext("webgl");

function program(vertex, fragment) {
    const p = gl.createProgram();
    for (const [type, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
        const shader = gl.createShader(type);
        gl.shaderSource(shader, source);
        gl.compileShader(shader);
        if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
            throw new Error(gl.getShaderInfoLog(shader));
        }
        gl.attachShader(p, shader);
    }
    gl.bindAttribLocation(p, 0, "position");
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
        throw new Error(gl.getProgramInfoLog(p));
    }
    return p;
}

/* A sphere, its positions being its normals */
function sphere(rows) {
    const vertices = [], indices = [];
    for (let y = 0; y <= rows; y++) {
        for (let x = 0; x <= rows * 2; x++) {
            const a = (y / rows) * Math.PI, b = (x / rows) * Math.PI;
            vertices.push(Math.sin(a) * Math.cos(b), Math.cos(a), Math.sin(a) * Math.sin(b));
            if (y < rows && x < rows * 2) {
                const i = y * (rows * 2 + 1) + x, j = i + rows * 2 + 1;
                indices.push(i, j, i + 1, i + 1, j, j + 1);
            }
        }
    }
    const buffers = { vertices: gl.createBuffer(), indices: gl.createBuffer(), count: indices.length };
    gl.bindBuffer(gl.ARRAY_BUFFER, buffers.vertices);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(vertices), gl.STATIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, buffers.indices);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array(indices), gl.STATIC_DRAW);
    return buffers;
}

const lit = program(`
    attribute vec3 position;
    uniform mat4 matrix;
    varying vec3 normal;
    void main() { normal = position; gl_Position = matrix * vec4(position, 1.0); }`, `
    precision mediump float;
    uniform vec4 color;
    varying vec3 normal;
    void main() { gl_FragColor = vec4(color.rgb * (0.3 + 0.7 * max(dot(normalize(normal), vec3(0.3, 0.8, 0.5)), 0.0)), 1.0); }`);
const heavy = program(`
    attribute vec3 position;
    void main() { gl_Position = vec4(position.xy, 0.0, 1.0); }`, `
    precision highp float;
    uniform float time;
    void main() {
        vec2 p = gl_FragCoord.xy / 400.0;
        float v = 0.0;
        for (int i = 0; i < 40; i++) { p = vec2(sin(p.y * 1.3 + time), cos(p.x * 1.7 - time)); v += p.x * p.y; }
        gl_FragColor = vec4(fract(v), p, 1.0);
    }`);
const textured = program(`
    attribute vec3 position;
    varying vec2 at;
    void main() { at = position.xy; gl_Position = vec4(position.xy, 0.0, 1.0); }`, `
    precision mediump float;
    uniform sampler2D picture;
    varying vec2 at;
    void main() { gl_FragColor = texture2D(picture, at); }`);

const small = sphere(8), fine = sphere(100);
const quad = gl.createBuffer();
gl.bindBuffer(gl.ARRAY_BUFFER, quad);
gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 0, 1, -1, 0, -1, 1, 0, 1, 1, 0]), gl.STATIC_DRAW);
const at = { matrix: gl.getUniformLocation(lit, "matrix"), color: gl.getUniformLocation(lit, "color"),
    time: gl.getUniformLocation(heavy, "time") };
const matrix = new Float32Array(16), color = new Float32Array([1, 0.5, 0.2, 1]);
const moving = gl.createBuffer(), points = new Float32Array(3 * 100000);
const picture = gl.createTexture(), pixels = new Uint8Array(1024 * 1024 * 4).fill(127);
gl.bindTexture(gl.TEXTURE_2D, picture);
gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1024, 1024, 0, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
gl.enableVertexAttribArray(0);

function bind(shape) {
    gl.bindBuffer(gl.ARRAY_BUFFER, shape.vertices ?? shape);
    gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 0, 0);
    if (shape.indices) {
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, shape.indices);
    }
}

function spheres(shape, count, n) {
    gl.useProgram(lit);
    gl.enable(gl.DEPTH_TEST);
    bind(shape);
    const side = Math.ceil(Math.sqrt(count));
    for (let i = 0; i < count; i++) {
        const scale = 0.9 / side;
        matrix[0] = scale * 0.625; matrix[5] = scale; matrix[10] = scale; matrix[15] = 1;
        matrix[12] = ((i % side) + 0.5) / side * 2 - 1;
        matrix[13] = (Math.floor(i / side) + 0.5) / side * 2 - 1;
        color[0] = (i + n) % 100 / 100;
        gl.uniformMatrix4fv(at.matrix, false, matrix);
        gl.uniform4fv(at.color, color);
        gl.drawElements(gl.TRIANGLES, shape.count, gl.UNSIGNED_SHORT, 0);
    }
}

const kCases = {
    "20000 small objects": (n) => spheres(small, 20000, n),
    "60 objects of 40000 triangles": (n) => spheres(fine, 60, n),
    "a heavy shader on every pixel": (n) => {
        gl.useProgram(heavy);
        gl.disable(gl.DEPTH_TEST);
        bind(quad);
        gl.uniform1f(at.time, n / 60);
        gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    },
    "1.2 MB of vertices, 4 MB of texture": (n) => {
        points[n % points.length] = n;
        gl.bindBuffer(gl.ARRAY_BUFFER, moving);
        gl.bufferData(gl.ARRAY_BUFFER, points, gl.DYNAMIC_DRAW);
        gl.useProgram(textured);
        gl.disable(gl.DEPTH_TEST);
        gl.bindTexture(gl.TEXTURE_2D, picture);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1024, 1024, 0, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
        bind(quad);
        gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    },
    "100000 uniforms": (n) => {
        gl.useProgram(lit);
        for (let i = 0; i < 100000; i++) {
            color[1] = i / 100000;
            gl.uniform4fv(at.color, color);
        }
    },
};

/* Contexts of their own : what going from one to another costs, and showing them */
const others = [];
kCases["32 canvases that change"] = (n) => {
    while (others.length < 32) {
        const other = new Canvas(150, 150);
        other.left = (others.length % 8) * 160;
        other.top = Math.floor(others.length / 8) * 160;
        document.canvas.add(other);
        others.push(other.getContext("webgl"));
    }
    for (const context of others) {
        context.clearColor((n % 100) / 100, 0.5, 0.5, 1);
        context.clear(context.COLOR_BUFFER_BIT);
    }
};

const median = (list) => list.sort((a, b) => a - b)[list.length >> 1];

function clear() {
    gl.viewport(0, 0, kWidth, kHeight);
    gl.clearColor(0.1, 0.1, 0.15, 1);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
}

/* Every context : the ones of ANGLE are one for the driver, the ones of 2016 aren't */
function finish() {
    gl.finish();
    others.forEach((context) => context.finish());
}

const frame = () => new Promise((resolve) => requestAnimationFrame(resolve));

async function run() {
    console.log(`BENCH ${gl.getParameter(gl.VERSION)}`);
    for (const [name, draw] of Object.entries(kCases)) {
        const js = [], all = [], shown = [];

        /* The first ones compile the shaders, and make the buffers */
        const end = performance.now() + kSeconds * 1000 + 300;
        for (let n = 0; performance.now() < end || shown.length < 3; n++) {
            await frame();
            const start = performance.now();
            clear();
            draw(n);
            const called = performance.now();
            if (n % 2) {
                finish();
                if (n > 3) {
                    js.push(called - start);
                    all.push(performance.now() - start);
                }
            } else {
                /* The frame is drawn when the callbacks of requestAnimationFrame() return, a timer comes after it */
                await new Promise((resolve) => setTimeout(resolve, 0));
                finish();
                if (n > 3) {
                    shown.push(performance.now() - start);
                }
            }
        }

        const error = gl.getError(), show = (list) => median(list).toFixed(2).padStart(7);
        console.log(`BENCH ${name.padEnd(38)} js ${show(js)}  all ${show(all)}  shown ${show(shown)}`
            + `  (${js.length} frames)${error ? "  error " + error : ""}`);
    }
    console.log("BENCH done");
    process.exit(0);
}

run().catch((error) => console.log("BENCH failed", error, error.stack));
