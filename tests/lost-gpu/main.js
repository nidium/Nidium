/*
    What an application has once its GPU was lost (Windows : a driver that is updated, or that hung).

        NIDIUM_LOSE_GPU=1500 nidium tests/lost-gpu/index.nml

    Reads the colors of the window before and after, and what the application was told. Ends with 0 when
    everything is there again.
*/
const told = [], failures = [];
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

document.body.innerHTML = "";
document.body.style.cssText = "margin: 0; background: #ffffff; font: 40px sans-serif";

function box(name, left, top, style = "") {
    const element = document.createElement(name);

    element.style.cssText = `position: absolute; left: ${left}px; top: ${top}px; width: 80px; height: 80px; ${style}`;
    document.body.appendChild(element);

    return element;
}

/* What nidium draws by itself : nothing to do for the application */
box("div", 10, 10, "background: linear-gradient(#ff0000, #ff0000); border-radius: 8px; box-shadow: 0 0 10px #000");
box("div", 110, 10).textContent = "\u2588\u2588\u2588";
box("div", 210, 10, "background: #00ff00");
box("div", 210, 10, "backdrop-filter: invert(100%)");

const picture = box("img", 310, 10);

picture.src = "data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' width='80' height='80'><rect width='80' height='80' fill='%230000ff'/></svg>";

/* A bitmap drawn once : drawn again when it's told */
function bitmap(left, color, again) {
    const canvas = box("canvas", left, 110);

    canvas.width = canvas.height = 80;

    const context = canvas.getContext("2d");
    const draw = () => {
        context.fillStyle = color;
        context.fillRect(0, 0, 40, 40);
    };

    context.scale(2, 2);
    draw();
    canvas.addEventListener("contextlost", () => told.push("contextlost"));
    canvas.addEventListener("contextrestored", () => {
        told.push("contextrestored");
        if (again) {
            draw();
        }
    });

    return canvas;
}

bitmap(10, "#ff00ff", true);

const forgotten = bitmap(110, "#00ffff", false);

/* A picture of the previous GPU, in one of the next */
const copy = box("canvas", 210, 110);

copy.width = copy.height = 80;
copy.getContext("2d").drawImage(forgotten, 0, 0);
copy.addEventListener("contextlost", () => told.push("contextlost"));
copy.addEventListener("contextrestored", () => {
    told.push("contextrestored");
    /* The bitmap it reads is empty too */
    copy.getContext("2d").drawImage(forgotten, 0, 0);
});

const three = box("canvas", 310, 110);

three.width = three.height = 80;

const gl = three.getContext("webgl2");
let shaders = 0;

function setup() {
    const program = gl.createProgram();

    for (const [type, source] of [
        [gl.VERTEX_SHADER, "attribute vec2 p; void main() { gl_Position = vec4(p, 0.0, 1.0); }"],
        [gl.FRAGMENT_SHADER, "void main() { gl_FragColor = vec4(1.0, 0.5, 0.0, 1.0); }"]]) {
        const shader = gl.createShader(type);

        gl.shaderSource(shader, source);
        gl.compileShader(shader);
        gl.attachShader(program, shader);
    }

    gl.linkProgram(program);
    gl.useProgram(program);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    shaders++;
}

three.addEventListener("webglcontextlost", (event) => {
    told.push("webglcontextlost");
    event.preventDefault();
});
three.addEventListener("webglcontextrestored", () => {
    told.push("webglcontextrestored");
    setup();
});
setup();

/* WebGPU has its own device : it isn't lost when only the one of the window is */
const flat = box("canvas", 410, 110);

flat.width = flat.height = 80;

let device = null, context = null;

if (navigator.gpu) {
    const adapter = await navigator.gpu.requestAdapter();

    device = await adapter.requestDevice();
    device.lost.then((info) => told.push("device lost: " + info.reason));
    context = flat.getContext("webgpu");
    context.configure({ device, format: navigator.gpu.getPreferredCanvasFormat() });
}

/* Paused, on the first picture of the file : it's decoded again, by the next GPU */
if (typeof HTMLVideoElement !== "undefined") {
    const video = box("video", 10, 210);

    video.muted = true;
    video.src = "colors.mp4";
}

let count = 0;
const spinner = box("div", 410, 10, "background: #888888");

(function frame() {
    count++;
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    spinner.style.transform = `rotate(${count}deg)`;

    if (device) {
        const encoder = device.createCommandEncoder();

        encoder.beginRenderPass({ colorAttachments: [{
            view: context.getCurrentTexture().createView(), loadOp: "clear", storeOp: "store",
            clearValue: { r: 0, g: 0.5, b: 0, a: 1 }
        }] }).end();
        device.queue.submit([encoder.finish()]);
    }

    requestAnimationFrame(frame);
})();

const places = {
    "a box": [50, 50, "255,0,0"], "text": [130, 40, "0,0,0"], "a backdrop": [250, 50, "255,0,255"],
    "an image": [350, 50, "0,0,255"], "what turns": [450, 50, "136,136,136"],
    "a bitmap": [50, 150, "255,0,255"], "one that isn't drawn again": [150, 150, "0,255,255", "255,255,255"],
    "a copy of it": [250, 150, "0,255,255", "255,255,255"], "WebGL": [350, 150, "255,128,0"],
    "WebGPU": [450, 150, device ? "0,128,0" : "255,255,255"], "a video": [25, 230, "255,1,0"], "the page": [550, 300, "255,255,255"]
};

function check(when, after) {
    const screen = document.getScreenData(), ratio = window.devicePixelRatio;

    for (const [name, [x, y, color, then]] of Object.entries(places)) {
        const at = (Math.round(y * ratio) * screen.width + Math.round(x * ratio)) * 4;
        const got = Array.from(screen.data.slice(at, at + 3)).join();
        const wanted = after && then !== undefined ? then : color;
        const far = got.split(",").some((value, i) => Math.abs(value - wanted.split(",")[i]) > 2);

        if (far) {
            failures.push(`${when}, ${name}: ${got}, expected ${wanted}`);
        }
    }
}

await wait(800);
check("before", false);

const before = count;

/* NIDIUM_LOSE_GPU is less than that */
await wait(2500);
check("after", true);

const expected = "contextlost,contextlost,contextlost,contextrestored,contextrestored,contextrestored,webglcontextlost,webglcontextrestored";

if (told.filter((what) => !what.startsWith("device")).sort().join() !== expected) {
    failures.push("the application was told: " + told.join());
}

if (count < before + 30 || shaders !== 2) {
    failures.push(`${count - before} frames since, WebGL was set up ${shaders} times`);
}

for (const failure of failures) {
    console.log("FAIL " + failure);
}

console.log(`LOST GPU ${failures.length ? "failed" : "ok"} (${told.join()})`);
process.exit(failures.length ? 1 : 0);
