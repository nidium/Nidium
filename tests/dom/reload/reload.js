/*
    Loaded again and again by run.sh (a SIGHUP, what Cmd+R does) : each time it has to draw the same picture as the first
    time, and nothing of the application that ended may come back. It says what it drew once it has been still for a while
    (the boxes that are costly to draw are kept as textures by then).
*/
const at = (screen, x, y) => {
    const i = (Math.round(y * screen.height / innerHeight) * screen.width + Math.round(x * screen.width / innerWidth)) * 4;

    return [...screen.data.slice(i, i + 3)].join();
};

/* Asked and not waited for : what is answered once the application is gone */
const pending = async () => {
    const device = await (await navigator.gpu.requestAdapter()).requestDevice();
    const module = device.createShaderModule({ code: `
        @vertex fn vs(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f { return vec4f(f32(i), 0, 0, 1); }
        @fragment fn fs() -> @location(0) vec4f { return vec4f(${Math.random()}); }` });

    for (;;) {
        await Promise.all([module.getCompilationInfo(), device.queue.onSubmittedWorkDone(), device.createRenderPipelineAsync({
            layout: "auto", vertex: { module }, fragment: { module, targets: [{ format: "bgra8unorm" }] } })]);
    }
};

if (navigator.gpu) {
    pending().catch(() => {});
}

fetch("http://127.0.0.1:1/").catch(() => {});

/* Timers of any delay : none may run once the application is gone, whatever the order they are kept in */
for (let i = 0; i < 300; i++) {
    setTimeout(() => {}, Math.random() * 3000);
    setInterval(() => {}, 100 + Math.random() * 3000);
}

for (let i = 0; i < 40; i++) {
    await new Promise((resolve) => requestAnimationFrame(resolve));
}

/* The one before is written, and its database is closed */
localStorage.setItem("reloads", Number(localStorage.getItem("reloads")) + 1);
console.log(`STORED ${localStorage.getItem("reloads")}`);

const screen = document.getScreenData();

console.log(`PICTURE ${[[60, 60], [160, 60], [160, 103], [260, 60], [60, 210]].map(([x, y]) => at(screen, x, y)).join(" ")}`);
