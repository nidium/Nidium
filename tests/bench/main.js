// bench (see README.md): N small canvases, modes: static | move (change "left" every frame) | paint (redraw every frame)
//        | idle (static, and no script running : measures what an application at rest costs)
const arg = (name, def) => { const a = process.argv.find(v => v.startsWith("--" + name + "=")); return a ? a.split("=")[1] : def; };
const N = parseInt(arg("n", "200")), mode = arg("mode", "static"), size = parseInt(arg("size", "40"));
// --surface=0 : the canvases record what is drawn instead of having a surface (getContext("2d", { record: true }))
const ownSurface = arg("surface", "1") != "0";
window.addEventListener("ready", () => {
    // --secs=N : quit after N seconds (run.sh uses it)
    const secs = parseFloat(arg("secs", "0"));
    if (secs > 0) setTimeout(() => process.exit(0), secs * 1000);
    const items = [];
    const cols = Math.floor(960 / (size + 2));
    for (let i = 0; i < N; i++) {
        const c = new Canvas(size, size);
        c.position = "relative";
        c.left = (i % cols) * (size + 2);
        c.top = (Math.floor(i / cols) * (size + 2)) % 560;
        document.canvas.add(c);
        const ctx = c.getContext("2d", { record: !ownSurface });
        ctx.fillStyle = `hsl(${(i * 7) % 360}, 70, 55)`;
        ctx.fillRect(0, 0, size, size);
        items.push([c, ctx, c.left]);
    }
    if (mode == "idle") return;
    // Time between two frames, from the timestamps given to the requestAnimationFrame() callbacks.
    // "late" counts the frames that came more than 1.5 times the median interval after the previous one
    // (a missed refresh of the display), "sd" is the standard deviation of the intervals.
    let last = 0, deltas = [], js = 0, t = 0;
    const loop = (ts) => {
        if (last) deltas.push(ts - last);
        last = ts;
        const t0 = Date.now();
        t++;
        if (mode == "move") for (const it of items) it[0].left = it[2] + (t % 20);
        if (mode == "paint") for (const it of items) {
            // A canvas that records is cleared first, as the elements do : it would get a surface otherwise
            if (!ownSurface) it[0].clear();
            it[1].fillStyle = (t & 1) ? "#336699" : "#996633";
            it[1].fillRect(0, 0, size, size);
        }
        js += Date.now() - t0;
        requestAnimationFrame(loop);
    };
    requestAnimationFrame(loop);
    setInterval(() => {
        const n = deltas.length;
        if (n) {
            const sum = deltas.reduce((a, b) => a + b, 0), avg = sum / n, max = Math.max(...deltas);
            const median = deltas.slice().sort((a, b) => a - b)[n >> 1];
            const late = deltas.filter(d => d > median * 1.5).length;
            const sd = Math.sqrt(deltas.reduce((a, d) => a + (d - avg) * (d - avg), 0) / n);
            console.log(`BENCH n=${N} mode=${mode} size=${size} frames=${n} avg=${avg.toFixed(2)}ms max=${max.toFixed(1)}ms`
                + ` sd=${sd.toFixed(2)}ms late=${late} js=${(js / n).toFixed(3)}ms`);
        }
        deltas = []; js = 0;
    }, 1000);
});
