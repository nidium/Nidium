/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What a framework does to the DOM when a list changes, without any
    framework : rows created, updated, swapped, removed. The same file runs
    in nidium (index.nml) and in a browser (index.html), and prints

        BENCH <operation> script=<ms> frame=<ms>

    script : the time of the DOM calls, frame : until the next frame was drawn
    (median of 5 runs).
*/

function runRowsBench(container, print) {
    const now = () => (typeof performance != "undefined" ? performance.now() : Date.now());
    const nextFrame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
    const WORDS = ["pretty", "large", "big", "small", "tall", "short", "long", "handsome", "plain", "quaint",
                   "clean", "elegant", "easy", "angry", "crazy", "helpful", "mushy", "odd", "unsightly", "adorable"];
    const NOUNS = ["table", "chair", "house", "desk", "car", "pony", "cookie", "sandwich", "burger", "pizza",
                   "mouse", "keyboard"];
    let nextId = 1, seed = 42;

    /* The same labels at each run */
    const random = (max) => {
        seed = (seed * 1103515245 + 12345) & 0x7fffffff;
        return seed % max;
    };

    function createRow() {
        const row = document.createElement("div");
        const id = document.createElement("span");
        const label = document.createElement("span");
        const remove = document.createElement("span");

        row.className = "row";
        id.className = "id";
        label.className = "label";
        remove.className = "remove";

        id.textContent = String(nextId++);
        label.textContent = WORDS[random(WORDS.length)] + " " + NOUNS[random(NOUNS.length)];
        remove.textContent = "x";
        row.setAttribute("data-id", id.textContent);

        row.appendChild(id);
        row.appendChild(label);
        row.appendChild(remove);

        return row;
    }

    const rows = () => container.childNodes;

    function append(count) {
        for (let i = 0; i < count; i++) {
            container.appendChild(createRow());
        }
    }

    function clear() {
        while (container.firstChild) {
            container.removeChild(container.lastChild);
        }
    }

    const operations = [
        ["create 1000 rows", clear, () => append(1000)],
        ["replace 1000 rows", () => { clear(); append(1000); }, () => { clear(); append(1000); }],
        ["update every 10th row", () => { clear(); append(1000); }, () => {
            const list = rows();
            for (let i = 0; i < list.length; i += 10) {
                const label = list[i].childNodes[1];
                label.firstChild.nodeValue = label.textContent + " !!!";
            }
        }],
        ["select a row", () => { clear(); append(1000); }, () => {
            rows()[500].className = "row selected";
        }],
        ["swap two rows", () => { clear(); append(1000); }, () => {
            const list = rows();
            const a = list[1], b = list[998], afterA = a.nextSibling;
            container.insertBefore(a, b);
            container.insertBefore(b, afterA);
        }],
        ["remove a row", () => { clear(); append(1000); }, () => {
            container.removeChild(rows()[500]);
        }],
        ["append 1000 rows to 1000", () => { clear(); append(1000); }, () => append(1000)],
        ["clear 1000 rows", () => { clear(); append(1000); }, clear],
        ["create 10000 rows", clear, () => append(10000)]
    ];

    const median = (values) => values.slice().sort((a, b) => a - b)[values.length >> 1];

    return (async () => {
        for (const [name, prepare, run] of operations) {
            const script = [], frame = [];
            const runs = name.indexOf("10000") != -1 ? 3 : 5;

            for (let i = 0; i < runs; i++) {
                prepare();
                await nextFrame();
                await nextFrame();

                const start = now();
                run();
                const ran = now();
                await nextFrame();

                script.push(ran - start);
                frame.push(now() - start);
            }

            print(`BENCH ${name}: script=${median(script).toFixed(1)} frame=${median(frame).toFixed(1)}`);
        }

        clear();
    })();
}
