/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    N elements of the DOM, out of the flow, that move at each frame : the page "Compared with a browser" of
    docs/guide/concepts/performance.md measures. The same files run in nidium (index.nml) and in a browser
    (index.html, served over HTTP : a module isn't loaded from file://), and print each second

        MOVE n=<N> mode=<mode> fps=<frames drawn> median=<ms between two> script=<ms of JS a frame>

    --n=1000 (?n= in a browser), --mode= (?mode=) : rest (nothing changes), one (one element moves), all (they
    all move), class (they all change class). Read the processor time of every process of each while it runs.
*/
const arg = (name, value) => {
    if (typeof process !== "undefined" && process.argv) {
        const a = process.argv.find((v) => v.startsWith(`--${name}=`));
        if (a) return a.split("=")[1];
    }
    if (typeof location !== "undefined" && location.search) {
        const v = new URLSearchParams(location.search).get(name);
        if (v !== null) return v;
    }
    return value;
};
const N = parseInt(arg("n", "1000")), mode = arg("mode", "all");
const root = document.getElementById("root");
const els = [];
for (let i = 0; i < N; i++) {
    const e = document.createElement("div");
    e.className = "dot a";
    e.style.left = `${(i * 37) % 900}px`;
    e.style.top = `${(i * 53) % 600}px`;
    root.appendChild(e);
    els.push(e);
}
let frames = 0, script = 0, last = 0, deltas = [], t0 = performance.now();
const out = document.getElementById("out");
function step(now) {
    const s = performance.now();
    frames++;
    if (mode === "all") {
        for (let i = 0; i < N; i++) els[i].style.left = `${(i * 37 + frames) % 900}px`;
    } else if (mode === "one") {
        els[0].style.left = `${frames % 900}px`;
    } else if (mode === "class") {
        const c = frames & 1 ? "dot b" : "dot a";
        for (let i = 0; i < N; i++) els[i].className = c;
    }
    script += performance.now() - s;
    if (last) deltas.push(now - last);
    last = now;
    if (now - t0 >= 1000) {
        const sorted = deltas.slice().sort((a, b) => a - b);
        const line = `MOVE n=${N} mode=${mode} fps=${deltas.length} median=${(sorted[sorted.length >> 1] || 0).toFixed(2)}ms script=${(script / Math.max(1, deltas.length)).toFixed(2)}ms`;
        if (out) out.textContent = line;
        if (typeof console !== "undefined") console.log(line);
        deltas = []; script = 0; t0 = now;
    }
    requestAnimationFrame(step);
}
if (mode !== "rest") requestAnimationFrame(step);
