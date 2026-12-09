// bench (see README.md): N small canvases, modes: static | move (change "left" every frame) | paint (redraw every frame)
//        | idle (static, and no script running : measures what an application at rest costs)
const arg = (name, def) => { const a = process.argv.find(v => v.startsWith("--" + name + "=")); return a ? a.split("=")[1] : def; };
const N = parseInt(arg("n", "200")), mode = arg("mode", "static"), size = parseInt(arg("size", "40"));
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
        const ctx = c.getContext("2d");
        ctx.fillStyle = `hsl(${(i * 7) % 360}, 70, 55)`;
        ctx.fillRect(0, 0, size, size);
        items.push([c, ctx, c.left]);
    }
    if (mode == "idle") return;
    let last = 0, n = 0, sum = 0, max = 0, js = 0, t = 0;
    const loop = (ts) => {
        const now = Date.now();
        if (last) { const d = now - last; sum += d; n++; if (d > max) max = d; }
        last = now;
        const t0 = Date.now();
        t++;
        if (mode == "move") for (const it of items) it[0].left = it[2] + (t % 20);
        if (mode == "paint") for (const it of items) { it[1].fillStyle = (t & 1) ? "#336699" : "#996633"; it[1].fillRect(0, 0, size, size); }
        js += Date.now() - t0;
        requestAnimationFrame(loop);
    };
    requestAnimationFrame(loop);
    setInterval(() => {
        if (n) console.log(`BENCH n=${N} mode=${mode} size=${size} frames=${n} avg=${(sum / n).toFixed(2)}ms max=${max}ms js=${(js / n).toFixed(3)}ms`);
        n = 0; sum = 0; max = 0; js = 0;
    }, 1000);
});
