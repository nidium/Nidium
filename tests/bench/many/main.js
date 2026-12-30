/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    One small thing that changes at each frame, among many that don't : what a frame costs should follow what changed, not what the
    page has. Nothing here says will-change, nor anything else that helps.

    --page= boxes   50,000 small boxes, in 500 containers
            flat    20,000 small boxes in one container : nothing says which ones go together
            cards   an ordinary page, zoomed out : 1,500 cards with a title, a text, a list, a button and a shadow
            turned  the boxes, each container with a transform
            canvas  5,000 <canvas> a script drew in once, in 50 containers

    Cases (--cases=, all of them by default) : rest (nothing changes), color, text (of one element), move (a transform), left (its
    place : a layout), blink (one that comes and goes), pan (everything moves). --secs=2 for each, or --frames= : to count the
    instructions of two builds (/usr/bin/time -l), which change less than the time from a run to the next.

        NIDIUM_MUTE=1 NIDIUM_HIDDEN_WINDOW=1 nidium tests/bench/many/index.nml --page=cards

    Prints for each the processor time of the process for a frame, and the frames in a second.
*/
import process from "node:process";

const arg = (name, def) => process.argv.find((v) => v.startsWith(`--${name}=`))?.split("=")[1] ?? def;
const page = arg("page", "boxes"), secs = +arg("secs", "2"), frames = +arg("frames", "0");
const wait = (ms) => new Promise((done) => setTimeout(done, ms));
const make = (parent, name, tag = "div") => {
    const node = document.createElement(tag);

    node.className = name;
    parent.append(node);

    return node;
};

const style = make(document.head, "", "style");

style.textContent = `
    .world { position: absolute; left: 0; top: 0; width: 1200px; height: 900px; }
    .group { position: absolute; width: 46px; height: 34px; background: #eee; }
    .turned .group { transform: scale(0.98); }
    .box { position: absolute; width: 3px; height: 2px; background: #48c; }
    .small { transform: scale(0.1); transform-origin: 0 0; width: 12000px; height: 9000px; display: flex; flex-wrap: wrap; gap: 20px; align-content: flex-start; }
    .card { width: 200px; height: 180px; padding: 10px; background: #fff; border: 1px solid #ccc; border-radius: 8px; box-shadow: 0 2px 6px rgba(0,0,0,.2); }
    .title { font-size: 16px; font-weight: bold; }
    .words { font-size: 12px; color: #666; }
    .row { display: flex; justify-content: space-between; font-size: 11px; }
    .button { background: #48c; color: #fff; border-radius: 4px; padding: 4px; text-align: center; font-size: 12px; }
    .one { position: absolute; left: 600px; top: 450px; width: 20px; height: 20px; background: #c33; font-size: 9px; }
`;

const world = make(document.body, "world");

if (page === "cards") {
    const small = make(world, "small");

    for (let i = 0; i < 1500; i++) {
        const card = make(small, "card");

        make(card, "title").textContent = `Card ${i}`;
        make(card, "words").textContent = "Some words that say what this card is about";

        for (let j = 0; j < 3; j++) {
            const row = make(card, "row");

            make(row, "", "span").textContent = `Line ${j}`;
            make(row, "", "span").textContent = `${(i * j) % 97}`;
        }

        make(card, "button").textContent = "Open";
    }
} else if (page === "flat") {
    for (let i = 0; i < 20000; i++) {
        const box = make(world, "box");

        box.style.left = `${(i % 200) * 6}px`;
        box.style.top = `${Math.floor(i / 200) * 9}px`;
    }
} else {
    const canvas = page === "canvas", groups = canvas ? 50 : 500, each = 100;

    world.classList.toggle("turned", page === "turned");

    for (let g = 0; g < groups; g++) {
        const group = make(world, "group");

        group.style.left = `${(g % 25) * 48}px`;
        group.style.top = `${Math.floor(g / 25) * 45}px`;

        for (let i = 0; i < each; i++) {
            const box = make(group, "box", canvas ? "canvas" : "div");

            box.style.left = `${(i % 10) * 4.5}px`;
            box.style.top = `${Math.floor(i / 10) * 3.3}px`;

            if (canvas) {
                box.width = 3;
                box.height = 2;

                const context = box.getContext("2d");

                context.fillStyle = "#48c";
                context.fillRect(0, 0, 3, 2);
            }
        }
    }
}

/* It's deep in the page, and it's over it */
const homes = world.querySelectorAll(".group, .card"), home = homes[homes.length >> 1] ?? world;
const one = make(home, "one");

if (home !== world) {
    one.style.left = one.style.top = "5px";
}

const cases = {
    rest() {},
    color(n) { one.style.background = n % 2 ? "#c33" : "#3c3"; },
    text(n) { one.textContent = `${n % 100}`; },
    move(n) { one.style.transform = `translate(${n % 60}px, ${n % 40}px)`; },
    left(n) { one.style.left = `${n % 60}px`; },
    blink(n) { one.style.display = n % 2 ? "none" : ""; },
    pan(n) { world.style.left = `${n % 60}px`; }
};

await wait(2000);
console.log(`BENCH many ${page}: ${document.getElementsByTagName("*").length} elements`);

for (const name of arg("cases", Object.keys(cases).join(",")).split(",")) {
    await wait(500);

    const cpu = process.cpuUsage(), from = performance.now();
    let n = 0;

    await new Promise((done) => {
        const go = () => {
            if (frames ? n >= frames : performance.now() - from > secs * 1000) {
                done();
                return;
            }

            cases[name](n++);
            requestAnimationFrame(go);
        };

        requestAnimationFrame(go);
    });

    const all = (performance.now() - from) / 1000, used = process.cpuUsage(cpu);

    console.log(`BENCH many ${page} ${name.padEnd(6)} ${((used.user + used.system) / 1000 / n).toFixed(2)} ms, ${(n / all).toFixed(0)} frames/s`);
}

process.exit(0);
