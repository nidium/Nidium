/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    A long list that scrolls : --n rows of 400x40 in a container of 400x800 (20 in sight), scrolled
    by --speed points a frame, down then up. Each row makes its 2D context in its first "paint" event:
    --record=1 a context that records (its picture is kept, a row that shows again needs no JS;
    costly to draw, it's kept in a texture while it's in sight), --record=0 one with a surface (the
    surfaces of the rows that left are given to the ones that come, which are painted again).
    --row=simple (a background, a text, a square) or app (a card with a shadow, an avatar with a
    gradient, two lines of text, a sparkline, a star, a badge). --secs=N quits after N seconds.

    Prints each second the frames, the "paint" and "contextlost" events and what a paint cost. Run
    it with NIDIUM_NATIVE_PROFILE=5 for the time of a frame, and read the memory of the process
    (footprint -p <pid> on macOS) while it runs.

        nidium tests/bench/list/index.nml --n=3000 --speed=40 --row=app --record=1
*/
const arg = (name, def) => {
    const a = process.argv.find((v) => v.startsWith("--" + name + "="));
    return a ? a.split("=")[1] : def;
};
const N = parseInt(arg("n", "2000")), speed = parseFloat(arg("speed", "20"));
const record = arg("record", "1") != "0", app = arg("row", "app") == "app";

let paints = 0, lost = 0, paintMs = 0;

function simple(ctx, i) {
    ctx.clearRect(0, 0, 400, 40);
    ctx.fillStyle = i & 1 ? "#f4f4f8" : "#ffffff";
    ctx.fillRect(0, 0, 400, 40);
    ctx.fillStyle = "#336";
    ctx.font = "14px sans-serif";
    ctx.fillText(`Row ${i}: some text to draw`, 12, 25);
    ctx.fillStyle = "#c33";
    ctx.fillRect(360, 12, 16, 16);
}

// Paths, a shadow and gradients : the record costs far more than what is kept in a texture
function row(ctx, i) {
    ctx.clearRect(0, 0, 400, 40);

    ctx.save();
    ctx.shadowColor = "rgba(0,0,0,0.25)";
    ctx.shadowBlur = 4;
    ctx.shadowOffsetY = 1;
    ctx.fillStyle = "#ffffff";
    ctx.beginPath();
    ctx.roundRect(4, 3, 392, 34, 6);
    ctx.fill();
    ctx.restore();

    const hue = (i * 37) % 360;
    const g = ctx.createRadialGradient(22, 16, 2, 24, 20, 14);
    g.addColorStop(0, `hsl(${hue}, 70%, 70%)`);
    g.addColorStop(1, `hsl(${hue}, 60%, 40%)`);
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.arc(24, 20, 13, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = "#fff";
    ctx.font = "bold 11px sans-serif";
    ctx.textAlign = "center";
    ctx.fillText(String.fromCharCode(65 + (i % 26)) + String.fromCharCode(65 + ((i * 7) % 26)), 24, 24);

    ctx.textAlign = "left";
    ctx.fillStyle = "#223";
    ctx.font = "bold 13px sans-serif";
    ctx.fillText(`Contact number ${i}`, 44, 17);
    ctx.fillStyle = "#778";
    ctx.font = "11px sans-serif";
    ctx.fillText(`Last seen ${i % 59} minutes ago · Paris, France`, 44, 31);

    ctx.strokeStyle = "#3a7";
    ctx.lineWidth = 1.5;
    ctx.lineJoin = "round";
    ctx.beginPath();
    for (let k = 0; k < 24; k++) {
        const y = 20 + Math.sin(i * 0.7 + k * 0.6) * 7 + Math.cos(k * 1.3 + i) * 3;
        k ? ctx.lineTo(270 + k * 3, y) : ctx.moveTo(270, y);
    }
    ctx.stroke();

    ctx.fillStyle = i % 3 ? "#ccc" : "#fb3";
    ctx.beginPath();
    for (let k = 0; k < 10; k++) {
        const r = k & 1 ? 3 : 7, a = -Math.PI / 2 + (k * Math.PI) / 5;
        ctx[k ? "lineTo" : "moveTo"](352 + Math.cos(a) * r, 20 + Math.sin(a) * r);
    }
    ctx.closePath();
    ctx.fill();

    ctx.fillStyle = "#e44";
    ctx.beginPath();
    ctx.roundRect(368, 12, 22, 16, 8);
    ctx.fill();
    ctx.fillStyle = "#fff";
    ctx.font = "bold 10px sans-serif";
    ctx.textAlign = "center";
    ctx.fillText(String(i % 99), 379, 24);
}

window.addEventListener("ready", () => {
    const secs = parseFloat(arg("secs", "0"));
    if (secs > 0) setTimeout(() => process.exit(0), secs * 1000);

    const list = new Canvas({ layout: { width: 400, height: 800, flexDirection: "column", overflow: "scroll" } });
    list.scrollableY = true;
    document.canvas.add(list);

    for (let i = 0; i < N; i++) {
        const canvas = new Canvas({ layout: { width: 400, height: 40, flexShrink: 0 } });
        let ctx = null;

        canvas.addEventListener("paint", () => {
            const start = performance.now();

            paints++;
            ctx = ctx || canvas.getContext("2d", { record });
            (app ? row : simple)(ctx, i);
            paintMs += performance.now() - start;
        });
        // Its surface went to another row : it's painted again, on a new context, when it shows
        canvas.addEventListener("contextlost", () => {
            lost++;
            ctx = null;
        });
        list.add(canvas);
    }

    const max = N * 40 - 800;
    let dir = 1, frames = 0;

    const scroll = () => {
        frames++;
        let top = list.scrollTop + dir * speed;
        if (top >= max || top <= 0) {
            dir = -dir;
            top = Math.max(0, Math.min(max, top));
        }
        list.scrollTop = top;
        requestAnimationFrame(scroll);
    };
    requestAnimationFrame(scroll);

    setInterval(() => {
        console.log(`BENCH list n=${N} record=${record ? 1 : 0} row=${app ? "app" : "simple"} frames=${frames}`
            + ` paints=${paints} paint=${paints ? (paintMs / paints).toFixed(3) : 0}ms contextlost=${lost}`);
        frames = paints = lost = paintMs = 0;
    }, 1000);
});
