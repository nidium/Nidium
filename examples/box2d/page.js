// A page of the DOM whose elements fall : CSS lays it out, then each [data-piece] gets a body of its size (the module
// "box2d"), and a CSS transform puts it where its body is. The elements stay what they are : what is in them works.
import { World } from "box2d";

const SCALE = 100;      // points for a meter
const STEP  = 1 / 60;

const page = document.getElementById("page");
const go   = document.getElementById("go");

let world = null, walls, items = [], transforms, held = null;

const inWorld = (x, y) => [x / SCALE, (window.innerHeight - y) / SCALE];

// {{{ From the page to the world
function placeWalls() {
    const w = window.innerWidth / SCALE, h = window.innerHeight / SCALE;

    walls ??= [[100, 1], [1, 100], [1, 100]].map(half => {
        const body = world.createBody({ type: "static" });
        body.addBox(half, { friction: 0.6 });
        return body;
    });
    walls[0].position = [0, -1];
    walls[1].position = [-1, 0];
    walls[2].position = [w + 1, 0];
}

// Where CSS puts the elements, without their transform
function measure() {
    for (const item of items) item.element.style.transform = "none";
    for (const item of items) {
        const { left, top, width, height } = item.element.getBoundingClientRect();
        Object.assign(item, { x: left + width / 2, y: top + height / 2, width, height, last: "" });
    }
}

function fall() {
    world = new World({ gravity: [0, -10] });
    walls = null;
    items = [...page.querySelectorAll("[data-piece]")].map(element => ({ element }));
    page.classList.remove("back");
    placeWalls();
    measure();

    for (const item of items) {
        const { x, y, width, height, element } = item, half = [width / 2 / SCALE, height / 2 / SCALE];
        // The corners are the ones of border-radius. A circle is a box that is all corners : a circle for Box2D
        const radius = parseFloat(getComputedStyle(element).borderTopLeftRadius) / SCALE || 0, small = Math.min(...half);
        const material = { friction: 0.4, restitution: 0.25 };

        // Nothing starts straight : a little turn makes them fall apart
        item.body = world.createBody({ position: inWorld(x, y), angularVelocity: (Math.random() - 0.5) * 1.5 });

        if (radius >= small && width === height) {
            item.body.addCircle(small, material);
        } else {
            item.body.addBox(half, { ...material, radius: Math.min(radius, small - 0.01) });
        }
    }

    transforms = new Float32Array(world.slotCount * 4);
    late   = 0;
    before = performance.now();
    requestAnimationFrame(frame);
}

function putBack() {
    world.destroy();
    world = held = null;

    // CSS brings them back
    page.classList.add("back");
    for (const { element } of items) element.style.transform = "translate(0px, 0px) rotate(0rad)";
}
// }}}

let before = 0, late = 0;

function frame(now) {
    if (!world) return;
    requestAnimationFrame(frame);

    late  += Math.min(0.05, (now - before) / 1000);
    before = now;

    if (late < STEP) return;

    for (; late >= STEP; late -= STEP) {
        if (held?.moved) pull();
        world.step(STEP);
    }

    world.readTransforms(transforms);

    for (const item of items) {
        const at = item.body.index * 4;
        const x = transforms[at] * SCALE - item.x, y = window.innerHeight - transforms[at + 1] * SCALE - item.y;
        // y goes down in CSS : so does the angle
        const angle = -Math.atan2(transforms[at + 3], transforms[at + 2]);
        const transform = `translate(${x.toFixed(2)}px, ${y.toFixed(2)}px) rotate(${angle.toFixed(4)}rad)`;

        // At rest, nothing of the page changes, and nothing is drawn
        if (transform !== item.last) item.element.style.transform = item.last = transform;
    }
}

// {{{ The mouse : a spring between it and the place where an element is held
function pull() {
    const { body, x, y } = held, c = Math.cos(body.angle), s = Math.sin(body.angle), { mass } = body;
    const rx = x * c - y * s, ry = x * s + y * c, [px, py] = body.position, [vx, vy] = body.linearVelocity;
    const [mx, my] = inWorld(held.mouseX, held.mouseY), spin = body.angularVelocity;

    body.applyForce([
        mass * ((mx - px - rx) * 180 - (vx - spin * ry) * 18),
        mass * ((my - py - ry) * 180 - (vy + spin * rx) * 18 + 10)
    ], [px + rx, py + ry]);
}

page.addEventListener("pointerdown", event => {
    const element = event.target.closest("[data-piece]"), body = items.find(item => item.element === element)?.body;

    if (!world || !body) return;

    const [px, py] = body.position, [mx, my] = inWorld(event.clientX, event.clientY);
    const c = Math.cos(body.angle), s = Math.sin(body.angle), dx = mx - px, dy = my - py;

    held = { body, x: dx * c + dy * s, y: dy * c - dx * s, startX: event.clientX, startY: event.clientY, moved: false };
});

page.addEventListener("pointermove", event => {
    if (!held) return;
    held.mouseX = event.clientX;
    held.mouseY = event.clientY;

    // Captured once it's a drag : before, it can still be a click on what is in the element
    if (!held.moved && Math.hypot(event.clientX - held.startX, event.clientY - held.startY) > 4) {
        held.moved = true;
        page.setPointerCapture(event.pointerId);
    }
});

// What was dragged isn't clicked, though the mouse is released on it
let dragged = false;

for (const type of ["pointerup", "pointercancel"]) {
    page.addEventListener(type, () => {
        dragged = Boolean(held?.moved);
        held    = null;
    });
}
page.addEventListener("click", event => {
    if (dragged) {
        event.stopPropagation();
        event.preventDefault();
    }
}, true);
// }}}

go.addEventListener("click", () => {
    if (world) putBack(); else fall();
    go.textContent = world ? "Put back" : "Let go";
});

document.getElementById("press").addEventListener("click", () => {
    const count = document.getElementById("count");
    count.textContent = Number(count.textContent) + 1;
});

window.addEventListener("resize", () => {
    if (!world) return;
    placeWalls();
    measure();
    for (const { body } of items) body.awake = true;
});

// For a script that drives it
export { page, go, fall, putBack };
export const state = () => ({ world, items, held });
