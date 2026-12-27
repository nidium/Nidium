// A tower, a pyramid and a wrecking ball : Box3D moves them (the module "box3d"), WebGL draws them.
import { World } from "box3d";
import { Renderer, Camera } from "./renderer.js";

const STEP      = 1 / 60;
const MAX_BALLS = 40;

const COLORS = {
    ground: [0.62, 0.70, 0.74],
    steel:  [0.30, 0.35, 0.42],
    ball:   [0.16, 0.20, 0.27],
    thrown: [0.95, 0.97, 1.00],
    bricks: [[0.86, 0.42, 0.30], [0.93, 0.60, 0.32], [0.96, 0.78, 0.45], [0.36, 0.60, 0.66], [0.25, 0.45, 0.56]]
};

const canvas   = document.getElementById("view");
const stats    = document.getElementById("stats");
const renderer = new Renderer(canvas);
const camera   = new Camera();

let world, transforms, looks, thrown, heat;

// A body that is seen : its shape for Box3D, and at the same index how it's drawn
function add(options, shape, size, color, material) {
    const body = world.createBody(options);

    if (shape === "box") {
        body.addBox(size, material);
    } else {
        body.addSphere(size[0], material);
    }

    looks[body.index] = { shape, size, color };
    heat[body.index]  = 0;

    return body;
}

function build() {
    // The one before goes now, and not when it's collected
    world?.destroy();

    world  = new World({ gravity: [0, -10, 0], workers: 4, hitSpeed: 4 });
    looks  = [];
    heat   = [];
    thrown = [];

    // What a ball hits lights up
    world.onhit = ({ bodyA, bodyB, speed }) => {
        for (const body of [bodyA, bodyB]) heat[body.index] = Math.min(1, speed / 25);
    };

    add({ type: "static", position: [0, -0.5, 0] }, "box", [40, 0.5, 40], COLORS.ground);

    // The tower : rings of bricks, each turned by half of one
    const around = 18, radius = 3.4;

    for (let row = 0; row < 24; row++) {
        for (let i = 0; i < around; i++) {
            const angle = (i + (row % 2) / 2) / around * Math.PI * 2;

            add({
                position: [Math.cos(angle) * radius, 0.25 + row * 0.5, Math.sin(angle) * radius],
                rotation: [0, Math.sin(-angle / 2), 0, Math.cos(-angle / 2)]
            }, "box", [0.25, 0.25, 0.54], COLORS.bricks[(row + i) % 5], { density: 300 });
        }
    }

    // The pyramid
    for (let row = 0; row < 16; row++) {
        for (let i = 0; i < 16 - row; i++) {
            add({ position: [10, 0.4 + row * 0.8, (i - (15 - row) / 2) * 0.86] },
                "box", [0.4, 0.4, 0.4], COLORS.bricks[row % 5], { density: 300 });
        }
    }

    // The wrecking ball : links joined to each other, from the arm to the ball, which starts on the side
    const links = 12, length = 0.9, slope = 1.1, top = [0, 19, 0];
    const at    = distance => [top[0] - Math.sin(slope) * distance, top[1] - Math.cos(slope) * distance, 0];
    const turn  = [0, 0, Math.sin(-slope / 2), Math.cos(-slope / 2)];
    let last    = add({ type: "static", position: top }, "box", [0.3, 0.3, 0.3], COLORS.steel);

    for (let i = 0; i < links; i++) {
        const link = add({ position: at((i + 0.5) * length), rotation: turn }, "box", [0.07, length / 2 - 0.04, 0.07],
            COLORS.steel, { density: 7000 });

        world.createJoint({ bodyA: last, bodyB: link, anchor: at(i * length) });
        last = link;
    }

    const ball = add({ position: at(links * length + 1.2), angularDamping: 0.5 }, "sphere", [1.2], COLORS.ball,
        { density: 900, hitEvents: true });

    world.createJoint({ bodyA: last, bodyB: ball, anchor: at(links * length) });

    transforms = new Float32Array((world.slotCount + MAX_BALLS) * 7);
}

function throwBall(ray) {
    if (thrown.length === MAX_BALLS) {
        // Its index is for the next one
        thrown.shift().destroy();
    }

    thrown.push(add({
        position: ray.origin,
        linearVelocity: ray.direction.map(n => n * 45),
        bullet: true
    }, "sphere", [0.45], COLORS.thrown, { density: 2500, restitution: 0.2, hitEvents: true }));
}

function explode(ray) {
    const hit = world.castRay(ray.origin, ray.direction.map(n => n * 200));

    if (hit) {
        world.explode({ position: hit.point, radius: 3, falloff: 3, impulse: 900 });
    }
}

let before = 0, late = 0, dirty = true, told = 0, frames = 0;

function frame(now) {
    requestAnimationFrame(frame);

    // Steps of the same time, as many as the display needs. A long pause isn't caught up
    late  += Math.min(0.05, (now - before) / 1000);
    before = now;

    let stepped = false;

    while (late >= STEP) {
        late -= STEP;

        if (world.awakeCount > 0) {
            world.step(STEP);
            stepped = true;

            for (let i = 0; i < heat.length; i++) heat[i] *= 0.95;
        }
    }

    frames++;
    if (now - told >= 500) {
        const fps = Math.round(frames * 1000 / (now - told));

        told              = now;
        frames            = 0;
        stats.textContent = `${fps} fps, ${world.bodyCount} bodies, ${world.awakeCount} awake, a step in ${world.stepTime.toFixed(2)} ms`;
    }

    // Everything sleeps and nobody turns the camera : the canvas shows its last frame
    if (!stepped && !dirty) return;

    dirty = false;
    world.readTransforms(transforms);
    renderer.draw(camera, transforms, looks, heat);
}

let drag = null;

canvas.addEventListener("pointerdown", event => {
    // What the mouse does goes to the canvas until it's released, out of it too
    canvas.setPointerCapture(event.pointerId);
    drag = { x: event.clientX, y: event.clientY, moved: false };
});

canvas.addEventListener("pointermove", event => {
    if (!drag) return;

    const x = event.clientX - drag.x, y = event.clientY - drag.y;

    if (!drag.moved && Math.hypot(x, y) < 4) return;

    camera.turn(-x * 0.006, y * 0.006);
    drag  = { x: event.clientX, y: event.clientY, moved: true };
    dirty = true;
});

canvas.addEventListener("pointerup", event => {
    if (drag && !drag.moved) {
        const ray = camera.ray(event.clientX / canvas.clientWidth, event.clientY / canvas.clientHeight,
            canvas.clientWidth / canvas.clientHeight);

        (event.shiftKey ? explode : throwBall)(ray);
    }
    drag = null;
});

canvas.addEventListener("wheel", event => {
    camera.closer(Math.exp(event.deltaY * 0.002));
    dirty = true;
    event.preventDefault();
});

window.addEventListener("keydown", event => {
    if (event.key.toLowerCase() === "r") build();
});

canvas.addEventListener("resize", () => { dirty = true; });

build();
requestAnimationFrame(now => { before = now; frame(now); });

// For a script that drives it
export { throwBall, explode, camera, build };
