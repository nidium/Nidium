// Canvases that fall on each other : each is a <canvas> of the DOM with its own 2D drawing, which goes on while
// Box3D (the module "box3d") moves it. Its place is a CSS transform : moving a canvas doesn't draw it again.
import { World } from "box3d";

const SCALE = 100;       // points for a meter
const STEP  = 1 / 60;
// Half of the depth of the bodies, that nobody sees : more than any side. Two bodies that overlap are pushed apart
// by the shortest way, which must not be the depth, where the planar joints hold them
const DEPTH = 5;
const START = 26;
const MOST  = 60;
const TAU   = Math.PI * 2;

const holder = document.getElementById("world");
const stats  = document.getElementById("stats");
const world  = new World({ gravity: [0, -10, 0], workers: 2 });

// {{{ The drawings : (ctx, width, height, time in seconds, what this canvas keeps)
function clock(ctx, w, h, t) {
    const r = w / 2, now = new Date();
    const seconds = now.getSeconds() + now.getMilliseconds() / 1000, minutes = now.getMinutes() + seconds / 60;

    ctx.fillStyle = "#fffdf8";
    ctx.fillRect(0, 0, w, h);
    ctx.save();
    ctx.translate(r, r);
    ctx.lineCap = "round";
    ctx.strokeStyle = "#2d2a26";
    ctx.lineWidth = 5;
    ctx.beginPath();
    ctx.arc(0, 0, r - 3, 0, TAU);
    ctx.stroke();

    const hand = (turns, from, to, width, color) => {
        const x = Math.sin(turns * TAU), y = -Math.cos(turns * TAU);
        ctx.strokeStyle = color;
        ctx.lineWidth   = width;
        ctx.beginPath();
        ctx.moveTo(x * from * r, y * from * r);
        ctx.lineTo(x * to * r, y * to * r);
        ctx.stroke();
    };

    for (let i = 0; i < 12; i++) hand(i / 12, 0.76, 0.84, 3, "#2d2a26");
    hand((now.getHours() + minutes / 60) / 12, 0, 0.45, 6, "#2d2a26");
    hand(minutes / 60, 0, 0.66, 4, "#2d2a26");
    hand(seconds / 60, -0.15, 0.74, 2, "#e4572e");
    ctx.restore();
}

function waves(ctx, w, h, t) {
    ctx.fillStyle = "#17324d";
    ctx.fillRect(0, 0, w, h);
    ["#2e86ab", "#59c3c3", "#f6f5ae"].forEach((color, i) => {
        ctx.strokeStyle = color;
        ctx.lineWidth   = 3;
        ctx.beginPath();
        for (let x = 0; x <= w; x += 4) {
            ctx.lineTo(x, h / 2 + Math.sin(x * 0.035 + t * (1.5 + i) + i) * h * 0.3 * Math.sin(t * 0.7 + i * 2));
        }
        ctx.stroke();
    });
}

function bars(ctx, w, h, t) {
    const count = 9, size = (w - 24) / count;

    ctx.fillStyle = "#ffffff";
    ctx.fillRect(0, 0, w, h);
    for (let i = 0; i < count; i++) {
        const value = 0.5 + 0.45 * Math.sin(t * 1.3 + i * 0.9) * Math.cos(t * 0.6 + i);
        ctx.fillStyle = `hsl(${(12 + i * 5)}, 80%, ${66 - value * 20}%)`;
        ctx.fillRect(12 + i * size + 2, h - 12 - (h - 24) * value, size - 4, (h - 24) * value);
    }
}

function life(ctx, w, h, t, self) {
    const cell = 6, columns = Math.floor(w / cell), rows = Math.floor(h / cell);
    const seed = () => Uint8Array.from({ length: columns * rows }, () => Math.random() < 0.3 ? 1 : 0);

    self.cells ??= seed();

    if (t - (self.at ?? 0) > 0.1) {
        self.at = t;
        self.turns = (self.turns ?? 0) + 1;
        if (self.turns % 250 === 0) self.cells = seed();

        const old = self.cells;
        self.cells = old.map((alive, at) => {
            const x = at % columns, y = Math.floor(at / columns);
            let around = -alive;

            for (let dy = -1; dy <= 1; dy++) {
                for (let dx = -1; dx <= 1; dx++) {
                    around += old[(y + dy + rows) % rows * columns + (x + dx + columns) % columns];
                }
            }
            return around === 3 || (alive && around === 2) ? 1 : 0;
        });
    }

    ctx.fillStyle = "#1f2a1f";
    ctx.fillRect(0, 0, w, h);
    ctx.fillStyle = "#8fd694";
    self.cells.forEach((alive, at) => {
        if (alive) ctx.fillRect(at % columns * cell, Math.floor(at / columns) * cell, cell - 1, cell - 1);
    });
}

function curve(ctx, w, h, t) {
    ctx.fillStyle = "#2b2140";
    ctx.fillRect(0, 0, w, h);
    ctx.strokeStyle = "#ff9b71";
    ctx.lineWidth   = 1.5;
    ctx.beginPath();
    for (let i = 0; i <= 260; i++) {
        const a = i / 260 * TAU;
        ctx.lineTo(w / 2 + Math.sin(a * 3 + t * 0.6) * w * 0.4, h / 2 + Math.sin(a * 4) * h * 0.4);
    }
    ctx.stroke();
}

function face(ctx, w, h, t, self) {
    ctx.fillStyle = "#ffd166";
    ctx.fillRect(0, 0, w, h);

    // The eyes follow the mouse, however the canvas is turned
    const { position, angle } = self, dx = mouse.x - position[0], dy = mouse.y - position[1];
    const x = dx * Math.cos(angle) + dy * Math.sin(angle), y = dx * Math.sin(angle) - dy * Math.cos(angle);
    const far = Math.max(1, Math.hypot(x, y)), blink = (t + self.seed) % 4 < 0.12 ? 0.1 : 1;

    for (const side of [-1, 1]) {
        ctx.fillStyle = "#ffffff";
        ctx.beginPath();
        ctx.ellipse(w / 2 + side * w * 0.19, h * 0.4, w * 0.14, w * 0.14 * blink, 0, 0, TAU);
        ctx.fill();
        if (blink < 1) continue;
        ctx.fillStyle = "#2d2a26";
        ctx.beginPath();
        ctx.arc(w / 2 + side * w * 0.19 + x / far * w * 0.06, h * 0.4 + y / far * w * 0.06, w * 0.065, 0, TAU);
        ctx.fill();
    }

    // Afraid when it falls
    const speed = Math.min(1, self.speed / 6);
    ctx.fillStyle = "#2d2a26";
    ctx.beginPath();
    ctx.ellipse(w / 2, h * 0.73, w * (0.17 - speed * 0.07), 2.5 + speed * h * 0.12, 0, 0, TAU);
    ctx.fill();
}

function label(ctx, w, h, t) {
    ctx.fillStyle = "#e4572e";
    ctx.fillRect(0, 0, w, h);
    ctx.fillStyle    = "#ffffff";
    ctx.textAlign    = "center";
    ctx.textBaseline = "middle";
    ctx.font         = "bold 30px sans-serif";
    "<canvas>".split("").forEach((letter, i) => {
        ctx.fillText(letter, w / 2 + (i - 3.5) * 21, h / 2 + Math.sin(t * 3 + i * 0.6) * 6);
    });
}

function ball(ctx, w, h, t) {
    ctx.fillStyle = "#3d6b99";
    ctx.fillRect(0, 0, w, h);
    for (let i = 0; i < 8; i++) {
        ctx.fillStyle = i % 2 ? "#f4f1ea" : "#e4572e";
        ctx.beginPath();
        ctx.moveTo(w / 2, h / 2);
        ctx.arc(w / 2, h / 2, w / 2, i / 8 * TAU, (i + 1) / 8 * TAU);
        ctx.fill();
    }
}
// }}}

const KINDS = [
    { draw: clock, size: [130, 130], round: true },
    { draw: waves, size: [210, 110] },
    { draw: face,  size: [110, 110] },
    { draw: bars,  size: [170, 120] },
    { draw: life,  size: [150, 150] },
    { draw: label, size: [200, 64] },
    { draw: curve, size: [140, 140] },
    { draw: ball,  size: [84, 84], round: true }
];

// {{{ The world : in meters, y up, the origin at the bottom left of the window
const mouse = { x: 0, y: 0 };
const items = [];

// What the canvases are kept in the plane by. Without a shape : what is joined doesn't collide
const plane = world.createBody({ type: "static" });
const walls = [[100, 1], [1, 100], [1, 100], [100, 1]].map(([x, y]) => {
    const body = world.createBody({ type: "static" });
    body.addBox([x, y, DEPTH], { friction: 0.7 });
    return body;
});

function placeWalls() {
    const w = window.innerWidth / SCALE, h = window.innerHeight / SCALE;

    walls[0].position = [0, -1, 0];
    walls[1].position = [-1, 0, 0];
    walls[2].position = [w + 1, 0, 0];
    walls[3].position = [0, h + 5, 0];    // above what is dropped
    items.forEach(({ body }) => { body.awake = true; });
}

function disc(radius, half) {
    const points = [];

    for (let i = 0; i < 32; i++) {
        const x = Math.cos(i / 32 * TAU) * radius, y = Math.sin(i / 32 * TAU) * radius;
        points.push(x, y, -half, x, y, half);
    }
    return new Float32Array(points);
}

function drop(kind, x, y) {
    const { draw, size: [w, h], round } = kind, ratio = window.devicePixelRatio;
    const canvas = document.createElement("canvas"), angle = (Math.random() - 0.5) * 1.2;

    canvas.width        = w * ratio;
    canvas.height       = h * ratio;
    canvas.style.width  = w + "px";
    canvas.style.height = h + "px";

    const ctx = canvas.getContext("2d");
    ctx.scale(ratio, ratio);
    ctx.beginPath();
    if (round) ctx.arc(w / 2, h / 2, w / 2, 0, TAU); else ctx.roundRect(0, 0, w, h, 8);
    ctx.clip();

    const body = world.createBody({
        position: [x, y, 0],
        rotation: [0, 0, Math.sin(angle / 2), Math.cos(angle / 2)],
        angularDamping: 0.3
    });
    const material = { density: 10, friction: 0.5, restitution: round ? 0.45 : 0.15 };

    if (round) {
        body.addHull(disc(w / 2 / SCALE, DEPTH), material);
    } else {
        body.addBox([w / 2 / SCALE, h / 2 / SCALE, DEPTH], material);
    }
    world.createJoint({ type: "planar", bodyA: plane, bodyB: body });

    const item = { canvas, ctx, body, draw, w, h, position: [x, y], angle, speed: 0, seed: Math.random() * 4 };

    canvas.addEventListener("mousedown", event => grab(item, event));
    holder.append(canvas);
    items.push(item);

    if (items.length > MOST) {
        const oldest = items.shift();
        if (held?.item === oldest) held = null;
        oldest.body.destroy();
        oldest.canvas.remove();
    }

    return item;
}
// }}}

// {{{ The mouse : a spring between it and the place where the canvas was taken
let held = null;

function follow(event) {
    mouse.x = event.clientX / SCALE;
    mouse.y = (window.innerHeight - event.clientY) / SCALE;
}

function grab(item, event) {
    follow(event);
    const [x, y] = item.body.position, [, , z, w] = item.body.rotation, angle = 2 * Math.atan2(z, w);
    const dx = mouse.x - x, dy = mouse.y - y;

    // In the canvas : it turns with it
    held = {
        item,
        x: dx * Math.cos(angle) + dy * Math.sin(angle),
        y: -dx * Math.sin(angle) + dy * Math.cos(angle)
    };
    event.stopPropagation();
}

function pull() {
    const { item: { body }, x, y } = held, [px, py] = body.position, [, , z, w] = body.rotation;
    const angle = 2 * Math.atan2(z, w), rx = x * Math.cos(angle) - y * Math.sin(angle);
    const ry = x * Math.sin(angle) + y * Math.cos(angle), [vx, vy] = body.linearVelocity;
    const spin = body.angularVelocity[2], { mass } = body;

    // The speed of this point of the canvas, for the spring not to swing
    body.applyForce([
        mass * ((mouse.x - px - rx) * 180 - (vx - spin * ry) * 18),
        mass * ((mouse.y - py - ry) * 180 - (vy + spin * rx) * 18 + 10),
        0
    ], [px + rx, py + ry, 0]);
}

window.addEventListener("mousemove", follow);
window.addEventListener("mouseup", () => { held = null; });
// (On the window : the text over the canvases gets the mouse too)
window.addEventListener("mousedown", event => {
    follow(event);
    drop(KINDS[Math.floor(Math.random() * KINDS.length)], mouse.x, mouse.y);
});

window.addEventListener("keydown", event => {
    if (event.key === " ") {
        for (const { body } of items) {
            const { mass } = body;
            body.applyImpulse([(Math.random() - 0.5) * 8 * mass, (4 + Math.random() * 5) * mass, 0]);
            body.applyAngularImpulse([0, 0, (Math.random() - 0.5) * mass * 0.6]);
        }
    } else if (event.key.toLowerCase() === "g") {
        const up = world.gravity[1] < 0;
        world.gravity = [0, up ? 10 : -10, 0];
        // The ceiling is the top of the window then
        walls[3].position = [0, window.innerHeight / SCALE + (up ? 1 : 5), 0];
        items.forEach(({ body }) => { body.awake = true; });
    }
});
window.addEventListener("resize", placeWalls);
// }}}

let transforms = new Float32Array((MOST + 20) * 7);
let before = 0, late = 0, dropped = 0, frames = 0, told = 0;

function frame(now) {
    requestAnimationFrame(frame);
    late  += Math.min(0.05, (now - before) / 1000);
    before = now;

    frames++;
    if (now - told >= 500) {
        stats.textContent = `${Math.round(frames * 1000 / (now - told))} fps, ${items.length} canvases, `
            + `a step in ${world.stepTime.toFixed(2)} ms`;
        told   = now;
        frames = 0;
    }

    if (dropped < START && now > dropped * 220) {
        const width = window.innerWidth / SCALE;
        drop(KINDS[dropped % KINDS.length], 1.2 + (dropped * 0.38 + Math.random() * 0.15) % 1 * (width - 2.4), window.innerHeight / SCALE + 1.2);
        dropped++;
    }

    for (; late >= STEP; late -= STEP) {
        if (held) pull();
        world.step(STEP);
    }

    world.readTransforms(transforms);

    for (const item of items) {
        const at = item.body.index * 7, x = transforms[at], y = transforms[at + 1];
        const angle = 2 * Math.atan2(transforms[at + 5], transforms[at + 6]);

        // At rest, nothing of its style changes
        if (x !== item.position[0] || y !== item.position[1] || angle !== item.angle || !item.placed) {
            item.speed    = Math.hypot(x - item.position[0], y - item.position[1]) / STEP;
            item.position = [x, y];
            item.angle    = angle;
            item.placed   = true;
            item.canvas.style.transform = `translate(${x * SCALE - item.w / 2}px, `
                + `${window.innerHeight - y * SCALE - item.h / 2}px) rotate(${-angle}rad)`;
        } else {
            item.speed = 0;
        }

        item.draw(item.ctx, item.w, item.h, now / 1000, item);
    }
}

placeWalls();
requestAnimationFrame(frame);

// For a script that drives it
export { items, world, mouse };
