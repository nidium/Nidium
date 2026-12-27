// A car on a road with a bridge, crates and a seesaw : Box2D moves them (the module "box2d"), a 2D canvas draws them.
import { World } from "box2d";

const STEP   = 1 / 60;
const MOST   = 80;      // crates dropped by the mouse
const TALL   = 15;      // meters from the top to the bottom of the window
const SPEED  = 32;      // of the wheels, in radians per second
const TAU    = Math.PI * 2;
const BRIDGE = { from: 74, to: 94 };

const CRATES = ["#d98f4e", "#cf7f45", "#e0a05f", "#c9763f"];

const canvas = document.getElementById("view");
const stats  = document.getElementById("stats");
const ctx    = canvas.getContext("2d");

let world, road, car, dropped, looks;
let before, now;            // the transforms of the last two steps
const camera = { x: 0, y: 3 };
const keys   = new Set();

// {{{ The world
// A body that is seen : how it's drawn, at its index
function add(options, look, make) {
    const body = world.createBody(options);

    make(body);
    looks.set(body.index, { ...look, body, fresh: true });

    return body;
}

function box(x, y, w, h, look, material, options) {
    return add({ position: [x, y], ...options }, { kind: "box", w, h, ...look },
        body => body.addBox([w / 2, h / 2], material));
}

const crate = (x, y, size, angle = 0) => box(x, y, size, size,
    { kind: "crate", color: CRATES[Math.floor(Math.random() * CRATES.length)] }, { density: 0.25 }, { angle });

function height(x) {
    if (x < 12) return 0;
    if (x < 62) return (1 - Math.cos((x - 12) / 50 * TAU * 3)) * (0.5 + (x - 12) / 50);
    if (x > 142 && x < 178) return Math.sin((x - 142) * 1.1) * 0.22 + (x - 142) * 0.05;
    if (x >= 178 && x < 186) return 1.8;
    // A ramp, to jump from
    if (x >= 186 && x < 196) return 1.8 + ((x - 186) / 10) ** 2 * 2.6;
    return 0;
}

function buildRoad() {
    road = [[-14, 9], [-13, 0]];
    for (let x = -12; x <= 240; x += 0.5) {
        if (x === BRIDGE.from + 0.5) road.push([x, -6], [BRIDGE.to - 0.5, -6]);
        if (x <= BRIDGE.from || x >= BRIDGE.to) road.push([x, height(x)]);
    }
    road.push([241, 0], [242, 9]);

    // A chain stops what comes from its right : a ground goes from right to left
    world.createBody({ type: "static" })
        .addChain(new Float32Array(road.toReversed().flat()), { friction: 0.8 });
}

function buildBridge() {
    const count = 16, length = (BRIDGE.to - BRIDGE.from) / count;
    const ends  = world.createBody({ type: "static" });
    let last    = ends;

    for (let i = 0; i <= count; i++) {
        const x = BRIDGE.from + i * length;
        const plank = i === count ? ends : box(x + length / 2, -0.12, length - 0.05, 0.24, { color: "#7a5538" },
            { density: 2, friction: 0.8 }, { angularDamping: 1 });

        world.createJoint({ bodyA: last, bodyB: plank, anchor: [x, -0.12] });
        last = plank;
    }
}

function buildCar(x, y) {
    const shape = [-1.5, -0.3, 1.5, -0.3, 1.6, 0.1, 0.8, 0.3, 0.2, 0.75, -0.9, 0.75, -1.5, 0.3];
    const body  = add({ position: [x, y] }, { kind: "car", shape }, body => {
        body.addPolygon(new Float32Array(shape), { density: 1.2, friction: 0.3 });
        // The engine, low : the car doesn't turn over at each hill
        body.addBox([0.9, 0.12], { center: [0, -0.35], density: 6 });
    });

    // The two wheels push. A wheel joint : a spring along the axis, and a motor that turns
    const joints = [-1, 1.02].map(side => {
        const anchor = [x + side, y - 0.42];
        const wheel  = add({ position: anchor }, { kind: "wheel", r: 0.42 },
            body => body.addCircle(0.42, { density: 1.2, friction: 1.6 }));

        return world.createJoint({ type: "wheel", bodyA: body, bodyB: wheel, anchor, hertz: 4, dampingRatio: 0.7,
            maxMotorTorque: 14, lowerTranslation: -0.25, upperTranslation: 0.25 });
    });

    return { body, joints };
}

function build() {
    // The one before goes now, and not when it's collected
    world?.destroy();
    world   = new World({ gravity: [0, -10] });
    looks   = new Map();
    dropped = [];
    held    = null;

    buildRoad();
    buildBridge();
    car = buildCar(0, 1);

    // The seesaw : a hinge with limits, which count from where the board is now, its end down on the side of the car
    const foot  = box(112, 0.4, 0.3, 0.8, { color: "#5f6f78" }, {}, { type: "static" });
    const board = box(112, 0.95, 8, 0.2, { color: "#b0563b" }, { density: 1, friction: 0.9 }, { angle: 0.2 });
    world.createJoint({ bodyA: foot, bodyB: board, anchor: [112, 0.95], lowerAngle: -0.4, upperAngle: 0 });

    // A wall of crates
    for (let row = 0; row < 5; row++) {
        for (let i = 0; i < 3; i++) crate(130 + i * 0.92, 0.45 + row * 0.9, 0.9);
    }

    // What waits after the ramp
    for (let row = 0; row < 8; row++) {
        for (let i = 0; i < 8 - row; i++) crate(212 + (i - (7 - row) / 2) * 0.84, 0.4 + row * 0.8, 0.8);
    }

    before = new Float32Array((world.slotCount + MOST) * 4);
    now    = new Float32Array(before.length);
    world.readTransforms(now);
    camera.x = 5;
    camera.y = 4;
}
// }}}

// {{{ The mouse and the keys
let held = null;
const mouse = { x: 0, y: 0, downX: 0, downY: 0 };

const scale = () => canvas.clientHeight / TALL;

// A place of the canvas, in the world
function inWorld(x, y) {
    return [(x - canvas.clientWidth / 2) / scale() + camera.x, (canvas.clientHeight / 2 - y) / scale() + camera.y];
}

function bodyAt([x, y]) {
    // A ray doesn't see what it starts in : the sizes are enough
    return [...looks.values()].find(({ body, w, h, r, shape }) => {
        if (!body.valid) return false;
        const [bx, by] = body.position, c = Math.cos(body.angle), s = Math.sin(body.angle), dx = x - bx, dy = y - by;
        const lx = dx * c + dy * s, ly = dy * c - dx * s;

        return r ? Math.hypot(lx, ly) < r : shape ? Math.abs(lx) < 1.5 && Math.abs(ly) < 0.6
            : Math.abs(lx) < w / 2 && Math.abs(ly) < h / 2;
    })?.body;
}

function drop([x, y]) {
    if (dropped.length === MOST) {
        // Its index is for the next one
        const oldest = dropped.shift();
        if (held?.body === oldest) held = null;
        oldest.destroy();
    }
    dropped.push(crate(x, y, 0.5 + Math.random() * 0.6, Math.random() - 0.5));
}

canvas.addEventListener("pointerdown", event => {
    canvas.setPointerCapture(event.pointerId);
    mouse.x = event.clientX;
    mouse.y = event.clientY;

    const point = inWorld(mouse.x, mouse.y), body = bodyAt(point);

    if (!body) return drop(point);

    // Where it's held, in the body : it turns with it
    const [bx, by] = body.position, c = Math.cos(body.angle), s = Math.sin(body.angle);
    const dx = point[0] - bx, dy = point[1] - by;
    held = { body, x: dx * c + dy * s, y: dy * c - dx * s };
});
canvas.addEventListener("pointermove", event => {
    mouse.x = event.clientX;
    mouse.y = event.clientY;
});
canvas.addEventListener("lostpointercapture", () => { held = null; });

// A spring between the mouse and the place that is held
function pull() {
    const { body, x, y } = held, c = Math.cos(body.angle), s = Math.sin(body.angle);
    const rx = x * c - y * s, ry = x * s + y * c, [px, py] = body.position, [vx, vy] = body.linearVelocity;
    const [mx, my] = inWorld(mouse.x, mouse.y), spin = body.angularVelocity, { mass } = body;

    body.applyForce([
        mass * ((mx - px - rx) * 120 - (vx - spin * ry) * 14),
        mass * ((my - py - ry) * 120 - (vy + spin * rx) * 14 + 10)
    ], [px + rx, py + ry]);
}

window.addEventListener("keydown", event => {
    keys.add(event.key);
    if (event.key.toLowerCase() === "r") build();
    if (event.key === " " && !event.repeat) {
        const [x, y] = car.body.position;
        world.explode({ position: [x + 5, y], radius: 3, falloff: 4, impulse: 6 });
    }
});
window.addEventListener("keyup", event => keys.delete(event.key));

function drive() {
    const speed = (keys.has("ArrowLeft") ? SPEED : 0) - (keys.has("ArrowRight") ? SPEED : 0);

    // Only when it changes : a new speed wakes the car up
    if (car.speed !== speed) {
        car.speed = speed;
        for (const joint of car.joints) joint.motorSpeed = speed;
    }
}
// }}}

// {{{ The drawing
function hills(far, y, high, color, width, height) {
    ctx.fillStyle = color;
    ctx.beginPath();
    ctx.moveTo(0, height);
    for (let x = 0; x <= width + 8; x += 8) {
        const at = x / width * 3 + camera.x * far;
        ctx.lineTo(x, height * (y - high * (Math.sin(at * 1.7) + Math.sin(at * 3.1 + 1) * 0.4)));
    }
    ctx.lineTo(width, height);
    ctx.fill();
}

const draws = {
    box({ w, h, color }) {
        ctx.fillStyle = color;
        ctx.beginPath();
        ctx.roundRect(-w / 2, -h / 2, w, h, 0.05);
        ctx.fill();
    },
    crate({ w, h, color }) {
        const edge = w * 0.11;

        ctx.fillStyle = color;
        ctx.fillRect(-w / 2, -h / 2, w, h);
        ctx.strokeStyle = "rgba(80, 40, 15, 0.45)";
        ctx.lineWidth   = edge;
        ctx.beginPath();
        ctx.moveTo(-w / 2 + edge, -h / 2 + edge);
        ctx.lineTo(w / 2 - edge, h / 2 - edge);
        ctx.stroke();
        ctx.strokeRect(-w / 2 + edge / 2, -h / 2 + edge / 2, w - edge, h - edge);
    },
    wheel({ r }) {
        ctx.fillStyle = "#2a2f36";
        ctx.beginPath();
        ctx.arc(0, 0, r, 0, TAU);
        ctx.fill();
        ctx.fillStyle = "#dfe5e8";
        ctx.beginPath();
        ctx.arc(0, 0, r * 0.58, 0, TAU);
        ctx.fill();
        ctx.strokeStyle = "#8d99a1";
        ctx.lineWidth   = 0.06;
        ctx.beginPath();
        for (let i = 0; i < 5; i++) {
            ctx.moveTo(0, 0);
            ctx.lineTo(Math.cos(i / 5 * TAU) * r * 0.55, Math.sin(i / 5 * TAU) * r * 0.55);
        }
        ctx.stroke();
    },
    car({ shape }) {
        ctx.fillStyle = "#d8412f";
        ctx.beginPath();
        for (let i = 0; i < shape.length; i += 2) ctx.lineTo(shape[i], shape[i + 1]);
        ctx.closePath();
        ctx.fill();
        ctx.fillStyle = "#cfe6ee";
        ctx.beginPath();
        for (const [x, y] of [[-0.8, 0.25], [0.68, 0.25], [0.14, 0.64], [-0.8, 0.64]]) ctx.lineTo(x, y);
        ctx.closePath();
        ctx.fill();
        ctx.fillStyle = "#d8412f";
        ctx.fillRect(-0.3, 0.2, 0.09, 0.5);
        ctx.fillStyle = "#ffe9a8";
        ctx.fillRect(1.42, -0.08, 0.16, 0.16);
    }
};

// |part| : how far between the last two steps, from 0 to 1
function draw(part) {
    // In points : a canvas that has autosize counts in them, whatever the display
    const width = canvas.clientWidth, height = canvas.clientHeight, s = scale();

    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, width, height);
    hills(0.012, 0.52, 0.06, "rgba(122, 164, 160, 0.45)", width, height);
    hills(0.03, 0.66, 0.05, "rgba(104, 150, 122, 0.55)", width, height);

    // Meters, y up. What a body's transform says goes on top of it
    const view = [s, 0, 0, -s, width / 2 - camera.x * s, height / 2 + camera.y * s];
    const left = camera.x - width / 2 / s - 3, right = camera.x + width / 2 / s + 3;

    for (const look of looks.values()) {
        const { body } = look;
        if (!body.valid) continue;

        const at = body.index * 4, from = look.fresh ? now : before, mix = i => from[at + i] + (now[at + i] - from[at + i]) * part;
        const x = mix(0), y = mix(1), c = mix(2), sin = mix(3);

        if (x < left || x > right) continue;

        ctx.setTransform(...view);
        ctx.transform(c, sin, -sin, c, x, y);
        draws[look.kind](look);
    }

    ctx.setTransform(...view);
    ctx.beginPath();
    let first = true;
    for (const [x, y] of road) {
        if (x < left - 25 || x > right + 25) continue;
        if (first) ctx.moveTo(x, -40);
        first = false;
        ctx.lineTo(x, y);
    }
    ctx.lineTo(Math.min(right + 25, 242), -40);
    ctx.fillStyle = "#6b4f3a";
    ctx.fill();
    ctx.strokeStyle = "#5f9a4c";
    ctx.lineWidth   = 0.22;
    ctx.lineJoin    = "round";
    ctx.beginPath();
    for (const [x, y] of road) {
        if (x > left - 25 && x < right + 25) ctx.lineTo(x, y - 0.11);
    }
    ctx.stroke();
}
// }}}

let last = 0, late = 0, told = 0, frames = 0;

function step() {
    drive();
    if (held) pull();
    [before, now] = [now, before];
    for (const look of looks.values()) look.fresh = false;
    world.step(STEP);
    world.readTransforms(now);
}

function frame(time) {
    requestAnimationFrame(frame);

    // Steps of the same time, as many as the display needs. A long pause isn't caught up
    const passed = Math.min(0.05, (time - last) / 1000);
    late += passed;
    last  = time;
    for (; late >= STEP; late -= STEP) step();

    const [x, y] = car.body.position, [speed] = car.body.linearVelocity, follow = 1 - Math.exp(-passed * 4);
    camera.x += (x + 5 + speed * 0.25 - camera.x) * follow;
    camera.y += (Math.max(y, 0) + 3.2 - camera.y) * follow;

    frames++;
    if (time - told >= 500) {
        stats.textContent = `${Math.round(frames * 1000 / (time - told))} fps, ${world.bodyCount} bodies, `
            + `${world.awakeCount} awake, a step in ${world.stepTime.toFixed(2)} ms, ${Math.abs(speed * 3.6).toFixed(0)} km/h`;
        told   = time;
        frames = 0;
    }

    draw(late / STEP);
}

build();
requestAnimationFrame(time => { last = told = time; frame(time); });

// For a script that drives it
export { keys, camera, canvas, build, inWorld };
export const state = () => ({ world, car, looks, dropped, held });
