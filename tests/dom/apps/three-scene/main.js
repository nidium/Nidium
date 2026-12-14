/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    three.js from npm, as published, drawing with WebGPU in a <canvas>. Its WebGPU renderer falls
    back to WebGL 2 without saying so when something of WebGPU is missing : the "backend" stage
    checks which one it has. In a build without WebGPU that has WebGL 2 (Linux), that fallback is
    what is tested. Prints one line :

        TARGET three-scene <passed>/<total> [FAILED <stage>: <reason>]

    or "TARGET three-scene SKIPPED <reason>" in a build that has neither.
*/

const STAGES = ["load", "backend", "render", "pixels", "lights", "texture", "pictures", "animation", "resize"];

let passed = 0;
let screen = null;

function frames(count) {
    return new Promise((resolve) => {
        const next = () => (count-- > 0 ? requestAnimationFrame(next) : resolve());

        next();
    });
}

/* What the window shows, once what was drawn is on it */
async function draw() {
    document.getScreenData();
    await frames(4);
    screen = document.getScreenData();
}

function pixel(x, y) {
    const ratio = screen.width / innerWidth;
    const i = (Math.round(y * ratio) * screen.width + Math.round(x * ratio)) * 4;

    return [screen.data[i], screen.data[i + 1], screen.data[i + 2]];
}

function expectColor(what, x, y, expected, tolerance = 6) {
    const got = pixel(x, y);

    if (!got.every((value, i) => Math.abs(value - expected[i]) <= tolerance)) {
        throw new Error(`${what} at ${x},${y}: got ${got}, expected ${expected}`);
    }
}

function expect(what, got, expected) {
    if (got !== expected) {
        throw new Error(`${what}: got ${got}, expected ${expected}`);
    }
}

async function run() {
    const webgpu = navigator.gpu !== undefined;

    if (!webgpu && typeof WebGL2RenderingContext == "undefined") {
        throw new Error("SKIPPED this build has neither WebGPU nor WebGL 2");
    }

    /* {{{ load */
    const THREE = await import("three/webgpu");

    expect("the revision of three", THREE.REVISION, "187");
    passed++;
    /* }}} */

    /* {{{ backend */
    if (document.readyState != "complete") {
        /* The <layout> comes after the scripts of <assets> */
        await new Promise((resolve) => window.addEventListener("ready", resolve));
    }

    const canvas = document.getElementById("view");

    expect("the canvas of the layout", canvas instanceof HTMLCanvasElement, true);

    const renderer = new THREE.WebGPURenderer({ canvas, antialias: true });

    await renderer.init();

    const problems = [];

    if (webgpu) {
        expect("its backend is WebGPU", renderer.backend.isWebGPUBackend === true, true);

        const device = renderer.backend.device;

        expect("with a device", device instanceof GPUDevice, true);
        device.addEventListener("uncapturederror", (event) => {
            problems.push(event.error.message);
        });
    } else {
        expect("its backend is WebGL 2", renderer.backend.isWebGLBackend === true, true);
    }

    const noProblem = (what) => {
        if (problems.length) {
            throw new Error(`${what}: ${problems[0]}`);
        }
    };

    passed++;
    /* }}} */

    /* {{{ render : a red plane on the left half, a green one on the right, over blue */
    renderer.setPixelRatio(1);
    renderer.setSize(240, 160, false);
    renderer.setClearColor(0x0000ff, 1);

    const scene = new THREE.Scene();
    const camera = new THREE.OrthographicCamera(-3, 3, 2, -2, 0.1, 10);

    camera.position.z = 5;

    const plane = new THREE.PlaneGeometry(2, 2);
    const red = new THREE.Mesh(plane, new THREE.MeshBasicMaterial({ color: 0xff0000 }));
    const green = new THREE.Mesh(plane, new THREE.MeshBasicMaterial({ color: 0x00ff00 }));

    red.position.x = -1.5;
    green.position.x = 1.5;
    scene.add(red, green);

    renderer.render(scene, camera);
    await draw();
    noProblem("an error of the device");
    passed++;
    /* }}} */

    /* {{{ pixels : 40 pixels per unit, the middle of the canvas is 120, 80 */
    expectColor("the red plane", 60, 80, [255, 0, 0]);
    expectColor("the green plane", 180, 80, [0, 255, 0]);
    expectColor("the clear color between them", 120, 80, [0, 0, 255]);
    expectColor("the clear color over them", 60, 20, [0, 0, 255]);
    expectColor("nothing out of the canvas", 260, 80, [255, 255, 255]);
    passed++;
    /* }}} */

    /* {{{ lights : a sphere lit from the right */
    scene.remove(red, green);
    renderer.setClearColor(0x000000, 1);

    const sphere = new THREE.Mesh(new THREE.SphereGeometry(1.5, 48, 24),
                                  new THREE.MeshStandardMaterial({ color: 0xffffff, roughness: 0.6, metalness: 0 }));
    const sun = new THREE.DirectionalLight(0xffffff, 3);

    sun.position.set(5, 0, 2);
    scene.add(sphere, sun);

    renderer.render(scene, camera);
    await draw();
    noProblem("an error of the device");

    const lit = pixel(165, 80), dark = pixel(75, 80);

    if (!(lit[0] > 150 && dark[0] < 30)) {
        throw new Error(`a sphere lit from the right: ${lit} on its right, ${dark} on its left`);
    }

    passed++;
    /* }}} */

    /* {{{ texture : four pixels, not filtered */
    scene.remove(sphere, sun);

    const data = new Uint8Array([255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255]);
    const texture = new THREE.DataTexture(data, 2, 2, THREE.RGBAFormat);

    texture.magFilter = THREE.NearestFilter;
    texture.minFilter = THREE.NearestFilter;
    texture.colorSpace = THREE.SRGBColorSpace;
    texture.needsUpdate = true;

    const textured = new THREE.Mesh(new THREE.PlaneGeometry(4, 4), new THREE.MeshBasicMaterial({ map: texture }));

    scene.add(textured);
    renderer.render(scene, camera);
    await draw();
    noProblem("an error of the device");

    /* The first row of the data is the bottom of the plane */
    expectColor("the first pixel of the texture", 80, 120, [255, 0, 0]);
    expectColor("the second", 160, 120, [0, 255, 0]);
    expectColor("the third", 80, 40, [0, 0, 255]);
    expectColor("the fourth", 160, 40, [255, 255, 255]);
    passed++;
    /* }}} */

    /* {{{ pictures : a <canvas> and an image file as textures */
    scene.remove(textured);

    const drawing = document.createElement("canvas");

    drawing.width = 2;
    drawing.height = 2;

    const ctx = drawing.getContext("2d");

    /* Yellow over cyan */
    ctx.fillStyle = "rgb(255, 255, 0)";
    ctx.fillRect(0, 0, 2, 1);
    ctx.fillStyle = "rgb(0, 255, 255)";
    ctx.fillRect(0, 1, 2, 1);

    const drawn = new THREE.CanvasTexture(drawing);

    drawn.magFilter = THREE.NearestFilter;
    drawn.minFilter = THREE.NearestFilter;
    drawn.generateMipmaps = false;
    drawn.colorSpace = THREE.SRGBColorSpace;

    /* pixels.png : red on its left, blue on its right */
    const file = await new THREE.TextureLoader().loadAsync("pixels.png");

    file.magFilter = THREE.NearestFilter;
    file.minFilter = THREE.NearestFilter;
    file.generateMipmaps = false;
    file.colorSpace = THREE.SRGBColorSpace;
    expect("the image of a loaded texture", file.image instanceof HTMLImageElement, true);

    const left = new THREE.Mesh(plane, new THREE.MeshBasicMaterial({ map: drawn }));
    const right = new THREE.Mesh(plane, new THREE.MeshBasicMaterial({ map: file }));

    left.position.x = -1.5;
    right.position.x = 1.5;
    scene.add(left, right);
    renderer.render(scene, camera);
    await draw();
    noProblem("an error of the device");

    /* The planes are 80 pixels wide, around 60 and 180 */
    expectColor("the top of the canvas", 60, 60, [255, 255, 0]);
    expectColor("its bottom", 60, 100, [0, 255, 255]);
    expectColor("the left of the image", 150, 80, [255, 0, 0]);
    expectColor("its right", 210, 80, [0, 0, 255]);

    /* Drawn again : the texture follows when it's told */
    ctx.fillStyle = "rgb(255, 0, 255)";
    ctx.fillRect(0, 0, 2, 2);
    drawn.needsUpdate = true;
    renderer.render(scene, camera);
    await draw();
    noProblem("an error of the device");
    expectColor("the canvas drawn again", 60, 60, [255, 0, 255]);
    passed++;
    /* }}} */

    /* {{{ animation : a plane that moves at each frame */
    scene.remove(left, right);
    red.position.x = -2;
    scene.add(red);

    let count = 0;

    await new Promise((resolve, reject) => {
        const timer = setTimeout(() => reject(new Error(`${count} frames in 3 seconds`)), 3000);

        renderer.setAnimationLoop(() => {
            count++;
            red.position.x = Math.min(-2 + count * 0.5, 2);
            renderer.render(scene, camera);

            if (count == 10) {
                clearTimeout(timer);
                renderer.setAnimationLoop(null);
                resolve();
            }
        });
    });

    await draw();
    noProblem("an error of the device");
    expectColor("where the plane went", 200, 80, [255, 0, 0]);
    expectColor("where it was", 40, 80, [0, 0, 0]);
    passed++;
    /* }}} */

    /* {{{ resize : another size, the same scene */
    renderer.setSize(120, 80, true);
    expect("the width of the canvas", canvas.width, 120);
    renderer.setClearColor(0x00ff00, 1);
    renderer.render(scene, camera);
    await draw();
    noProblem("an error of the device");
    expectColor("the plane in a canvas half as big", 100, 40, [255, 0, 0]);
    expectColor("its clear color", 20, 40, [0, 255, 0]);
    expectColor("nothing where the canvas was", 180, 120, [255, 255, 255]);
    passed++;
    /* }}} */

    renderer.dispose();
}

run().then(() => undefined, (error) => error).then((error) => {
    let line = `TARGET three-scene ${passed}/${STAGES.length}`;

    if (error && String(error.message).startsWith("SKIPPED")) {
        line = `TARGET three-scene ${error.message}`;
    } else if (error) {
        line += ` FAILED ${STAGES[passed]}: ${error && error.message || error}`;

        if (error && error.stack) {
            console.log(error.stack.split("\n").slice(0, 6).join("\n"));
        }
    }

    console.log(line);

    if (typeof process != "undefined" && process.exit && !globalThis.__keepOpen) {
        setTimeout(() => process.exit(0), 50);
    }
});
