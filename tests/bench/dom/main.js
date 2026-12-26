/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What some things an application does with the DOM cost, one case at a time (--case=<name>, the names are
    the ones below) : a fixed work, then the application ends. Prints

        COST <case> script=<ms spent in the calls of the work>

    run.py runs them all with one build or several, and counts the instructions of the process.
*/
const arg = (name, value) => {
    const found = process.argv.find((v) => v.startsWith(`--${name}=`));

    return found ? found.split("=")[1] : value;
};
const root = document.getElementById("root");
const frame = () => new Promise((done) => requestAnimationFrame(done));
const frames = async (count) => { while (count-- > 0) await frame(); };
const fill = (count, make) => {
    const all = Array.from({ length: count }, (_, i) => make(i));

    root.append(...all);

    return all;
};
const box = (style, tag = "div") => {
    const element = document.createElement(tag);

    element.style.cssText = style;

    return element;
};
let script = 0;
/* Only what is given to it is timed */
const timed = (work) => {
    const from = performance.now();

    work();
    script += performance.now() - from;
};
/* The canvas of the window : what gets the mouse */
const viewport = () => {
    const symbol = Object.getOwnPropertySymbols(document).find((one) => one.description === "box");

    return document[symbol].canvas;
};
const list = (count, style = "") => {
    root.innerHTML = `<div style="height:800px;overflow:auto;${style}">${Array.from({ length: count }, (_, i) => `<div class="row"><b>Row</b> ${i}</div>`).join("")}</div>`;

    return root.firstChild;
};

const cases = {
    /* The start of the application : to take off from the others */
    async empty() {
        await frames(60);
    },

    /* One change, then many places read (a <TransitionGroup>) */
    async rects() {
        const all = fill(1000, (i) => box(`position:absolute;left:${i % 50 * 20}px;top:${Math.floor(i / 50) * 20}px;width:15px;height:15px`));

        for (let n = 0; n < 30; n++) {
            await frame();
            timed(() => {
                all[0].style.left = `${n}px`;
                all.forEach((one) => one.getBoundingClientRect());
            });
        }
    },

    async offsets() {
        const all = fill(1000, (i) => box(`position:absolute;left:${i % 50 * 20}px;top:${Math.floor(i / 50) * 20}px;width:15px;height:15px`));

        for (let n = 0; n < 10; n++) {
            await frame();
            timed(() => {
                all[0].style.left = `${n}px`;
                all.forEach((one) => one.offsetTop + one.offsetWidth);
            });
        }
    },

    async scrollHeight() {
        const all = fill(300, () => box("height:10px;overflow:hidden"));

        for (let n = 0; n < 30; n++) {
            await frame();
            timed(() => {
                all[0].style.width = `${n + 100}px`;
                all.forEach((one) => one.scrollHeight);
            });
        }
    },

    /* The mouse that moves over a document with many boxes */
    async mouse() {
        fill(5000, (i) => box(`position:absolute;left:${i % 100 * 10}px;top:${Math.floor(i / 100) * 16}px;width:8px;height:14px`));

        const on = viewport();

        await frames(3);

        for (let n = 0; n < 300; n++) {
            timed(() => on.fireEvent("mousemove", { x: n * 3, y: n * 2, target: on, which: 1 }));
            if (n % 10 === 0) await frame();
        }
    },

    async mouseInList() {
        list(10000);

        const on = viewport();

        await frames(3);

        for (let n = 0; n < 300; n++) {
            timed(() => on.fireEvent("mousemove", { x: n * 3, y: n * 2, target: on, which: 1 }));
            if (n % 10 === 0) await frame();
        }
    },

    /* Rows added to a list whose bar was shown */
    async append() {
        const rows = list(20000);

        await frames(3);
        rows.scrollTop = 100;
        await frames(3);
        timed(() => {
            for (let i = 0; i < 2000; i++) {
                const row = document.createElement("div");

                row.className = "row";
                row.textContent = `more ${i}`;
                rows.appendChild(row);
            }
        });
        await frames(3);
    },

    async scroll() {
        const rows = list(10000);

        for (let n = 0; n < 300; n++) {
            await frame();
            timed(() => { rows.scrollTop = n * 37; });
        }
    },

    /* The style of what has states */
    async buttons() {
        const all = fill(1000, () => box("position:absolute;width:15px;height:15px", "button"));

        for (let n = 0; n < 60; n++) {
            await frame();
            timed(() => all.forEach((one, i) => { one.style.left = `${(i + n) % 900}px`; }));
        }
    },

    /* Something comes in the document while others move */
    async insertAnimated() {
        fill(1000, (i) => box(`position:absolute;top:${i % 800}px;width:10px;height:10px;background:red`)).forEach((one) =>
            one.animate({ transform: ["none", "translateX(500px)"] }, { duration: 5000, iterations: Infinity }));

        for (let n = 0; n < 120; n++) {
            await frame();
            timed(() => root.appendChild(document.createElement("i")));
        }
    },

    async removeAnimated() {
        const all = fill(2000, (i) => box(`position:absolute;top:${i % 800}px;width:10px;height:10px;background:red`));

        all.forEach((one) => one.animate({ opacity: [0, 1] }, { duration: 5000, iterations: Infinity }));
        await frames(5);
        timed(() => all.forEach((one) => one.remove()));
        await frames(2);
    },

    /* Springs that take over the ones that run */
    async springs() {
        const all = fill(200, (i) => box(`position:absolute;top:${i * 4}px;width:10px;height:3px;background:red`));
        const spring = Animate.spring ? Animate.spring() : "spring";

        await frames(2);
        for (let n = 0; n < 6; n++) {
            timed(() => Animate(spring, () => all.forEach((one, i) => {
                one.style.transform = `translateX(${n % 2 ? 0 : 100 + i * 2}px)`;
            })));
            await frames(6 + n);
        }
    },

    /* A background of many tiles, painted again */
    async tiles() {
        const page = box("width:1000px;height:600px;background:radial-gradient(#888 1px, transparent 1px) 0 0/12px 12px");

        root.append(page);
        for (let n = 0; n < 60; n++) {
            await frame();
            timed(() => { page.style.height = `${600 + n}px`; });
        }
    },

    /* Texts with something in them, while something else changes */
    async atoms() {
        fill(3000, (i) => {
            const line = box(`position:absolute;left:${i % 20 * 50}px;top:${Math.floor(i / 20) * 5}px;width:50px`);

            line.innerHTML = `a <span style="display:inline-block;width:5px;height:5px"></span> b`;

            return line;
        });

        const other = box("position:absolute;width:5px;height:5px");

        root.append(other);
        for (let n = 0; n < 60; n++) {
            await frame();
            timed(() => { other.style.left = `${n}px`; });
        }
    },

    /* Filters of what is under them */
    async backdrops() {
        fill(2000, (i) => box(`position:absolute;left:${i % 50 * 20}px;top:${Math.floor(i / 50) * 20}px;width:15px;height:15px;background:teal`));
        fill(100, (i) => box(`position:absolute;left:${i % 10 * 100}px;top:${Math.floor(i / 10) * 80}px;width:60px;height:40px;backdrop-filter:invert(1)`));

        const other = box("position:absolute;width:5px;height:5px;background:red");

        root.append(other);
        for (let n = 0; n < 120; n++) {
            await frame();
            timed(() => { other.style.left = `${n}px`; });
        }
    },

    /* Boxes with a shadow, which are kept as pictures */
    async shadows() {
        const all = fill(300, (i) => box(`position:absolute;left:${i % 20 * 50}px;top:${Math.floor(i / 20) * 50}px;width:40px;height:40px;background:white;box-shadow:0 2px 6px rgba(0,0,0,.4)`));

        for (let n = 0; n < 120; n++) {
            await frame();
            timed(() => { all[0].style.left = `${n}px`; });
        }
    },

    /* <canvas> elements that come and go */
    async canvases() {
        for (let n = 0; n < 10; n++) {
            fill(200, () => {
                const canvas = document.createElement("canvas");

                canvas.width = canvas.height = 20;
                timed(() => canvas.getContext("2d").fillRect(0, 0, 10, 10));

                return canvas;
            });
            await frames(3);
            root.textContent = "";
            await frames(3);
        }
    },

    /* A document that is made, changed and removed */
    async rows() {
        for (let n = 0; n < 5; n++) {
            timed(() => list(3000));
            await frames(2);
            timed(() => [...root.firstChild.children].forEach((row, i) => { if (i % 10 === 0) row.classList.toggle("on"); }));
            await frames(2);
            timed(() => { root.textContent = ""; });
            await frames(2);
        }
    },
};

const name = arg("case", "empty");

if (name === "list") {
    console.log(`CASES ${Object.keys(cases).join(" ")}`);
} else {
    await frames(5);
    await cases[name]();
    console.log(`COST ${name} script=${script.toFixed(2)}`);
}
process.exit(0);
