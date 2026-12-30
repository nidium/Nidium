/*
    Random changes of a page that has enough in it for the frames to keep parts of their list (Frontend::FrameSection, "The sections
    of the list" in notes/graphics.md) : a line for each, and what the window shows in a file. compare.py compares the ones of a run that goes
    through every canvas (NIDIUM_NO_SECTIONS=1), and one that compares each part it would have kept (NIDIUM_VERIFY_REDRAW=1).

    --seed=<number>, --steps=<number>, --save=<directory>
*/
import { writeFileSync } from "node:fs";
import process from "node:process";
import { gzipSync } from "node:zlib";

const arg = (name, value) => Number(process.argv.find((one) => one.startsWith(`--${name}=`))?.split("=")[1] ?? value);
let seed = arg("seed", 1);

/* mulberry32 */
const random = (below) => {
    seed = (seed + 0x6d2b79f5) | 0;

    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);

    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;

    return ((t ^ (t >>> 14)) >>> 0) % below;
};
const pick = (list) => list[random(list.length)];
const color = () => `rgb(${random(256)}, ${random(256)}, ${random(256)})`;
const frame = () => new Promise((done) => requestAnimationFrame(done));

const style = document.createElement("style");

style.textContent = `
    body { margin: 0; background: #fff; }
    .page { position: absolute; left: 0; top: 0; width: 800px; height: 590px; overflow: hidden; }
    .flow { display: flex; flex-wrap: wrap; gap: 3px; width: 500px; height: 380px; overflow: scroll; align-content: flex-start; }
    .card { width: 76px; height: 50px; border: 1px solid #ccc; font-size: 8px; position: relative; flex-shrink: 0; }
    .card.other { border-color: #c00; padding: 2px; }
    .row { display: flex; justify-content: space-between; }
    .dots { position: absolute; left: 520px; top: 10px; width: 270px; height: 300px; }
    .dots div { position: absolute; width: 9px; height: 7px; background: #48c; }
    .deep { position: absolute; left: 10px; top: 400px; width: 700px; height: 180px; }
    .deep .level { padding: 2px; width: 97%; background: rgba(0, 80, 160, .06); }
    .deep .cells { display: flex; flex-wrap: wrap; gap: 2px; }
    .deep .cells div { width: 2.3%; height: 6px; background: #8a4; }
    .tick { position: absolute; left: 790px; top: 590px; width: 8px; height: 8px; }
`;
document.head.append(style);

const make = (parent, name, tag = "div") => {
    const node = document.createElement(tag);

    node.className = name;
    parent.append(node);

    return node;
};
const card = (i) => {
    const node = document.createElement("div");

    node.className = "card";
    make(node, "").textContent = `Card ${i}`;

    for (let j = 0; j < 2; j++) {
        const row = make(node, "row");

        make(row, "", "span").textContent = `line ${j}`;
        make(row, "", "span").textContent = String(i * j);
    }

    return node;
};

const page = make(document.body, "page"), flow = make(page, "flow"), dots = make(page, "dots"), deep = make(page, "deep");

for (let i = 0; i < 180; i++) {
    flow.append(card(i));
}

for (let i = 0; i < 300; i++) {
    const dot = make(dots, "");

    dot.style.left = `${(i % 20) * 13}px`;
    dot.style.top = `${Math.floor(i / 20) * 18}px`;
}

let level = deep;

for (let i = 0; i < 5; i++) {
    level = make(level, "level");

    const cells = make(level, "cells");

    for (let j = 0; j < 40; j++) {
        make(cells, "");
    }
}

/* Makes each frame go through the canvases */
const tick = make(document.body, "tick");
const all = () => [...page.querySelectorAll("div")];
const toggle = (node, name, values) => { node.style[name] = node.style[name] ? "" : pick(values); };

const changes = {
    color: (node) => { node.style.background = color(); },
    text: () => { pick([...page.querySelectorAll("span")]).textContent = `t${random(1000)}`; },
    transform: (node) => toggle(node, "transform", ["translate(3px, 2px)", "scale(0.8)", "rotate(20deg)", "scale(0)"]),
    left: (node) => { node.style.left = `${random(200) / 7}px`; },
    width: (node) => { node.style.width = `${10 + random(700) / 7}px`; },
    margin: (node) => toggle(node, "marginLeft", ["1.3px", "4px", "-3px"]),
    display: (node) => toggle(node, "display", ["none"]),
    contents: (node) => toggle(node, "display", ["contents", "none", "flex"]),
    visibility: (node) => toggle(node, "visibility", ["hidden"]),
    opacity: (node) => toggle(node, "opacity", ["0", "0.5", "0.9"]),
    overflow: (node) => toggle(node, "overflow", ["hidden", "scroll"]),
    shadow: (node) => toggle(node, "boxShadow", ["0 2px 4px #000", "3px 3px 0 #f00"]),
    radius: (node) => toggle(node, "borderRadius", ["4px", "50%"]),
    order: (node) => toggle(node, "zIndex", ["1", "-1"]),
    position: (node) => toggle(node, "position", ["absolute", "relative", "static", "fixed"]),
    empty: (node) => { toggle(node, "height", ["0"]); node.style.width = node.style.height; },
    effect: (node) => toggle(node, "backdropFilter", ["blur(3px)", "invert(1)"]),
    kept: (node) => toggle(node, "willChange", ["transform"]),
    named: () => pick([...flow.children]).classList.toggle("other"),
    scroll: () => { flow.scrollTop = random(500); },
    add: () => { flow.append(card(random(1000))); },
    insert: () => { flow.insertBefore(card(random(1000)), pick([...flow.children])); },
    remove: () => { if (flow.children.length > 40) { pick([...flow.children]).remove(); } },
    move: () => { flow.insertBefore(pick([...flow.children]), pick([...flow.children])); },
    adopt: () => { pick([...flow.children]).append(pick([...dots.children])); },
    canvas: (node) => {
        const canvas = node.querySelector("canvas") ?? make(node, "", "canvas"), context = canvas.getContext("2d");

        canvas.width = canvas.height = 12;
        context.fillStyle = color();
        context.fillRect(random(6), random(6), 6, 6);
    },
    page: () => toggle(page, "left", ["5px", "2.5px"]),
    whole: () => toggle(page, "transform", ["scale(0.9)", "scale(0.5)"])
};

const save = process.argv.find((one) => one.startsWith("--save="))?.slice(7);

for (let i = 0; i < 6; i++) {
    tick.style.background = color();
    await frame();
}

const names = Object.keys(changes);

for (let step = 0, steps = arg("steps", 250); step < steps; step++) {
    const did = [];

    for (let i = random(3); i >= 0; i--) {
        const name = pick(names);

        changes[name](pick(all()));
        did.push(name);
    }

    for (let i = 0; i < 4; i++) {
        tick.style.background = color();
        await frame();
    }

    if (save) {
        writeFileSync(`${save}/${step}.gz`, gzipSync(new Uint8Array(document.getScreenData().data.buffer), { level: 1 }));
    }

    console.log(`CHANGE ${step} ${did.join("+")}`);
}

console.log(`CHANGES done, ${document.getFrameStats().mismatches} mismatches`);
process.exit(0);
