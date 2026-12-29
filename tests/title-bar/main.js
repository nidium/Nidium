/*
    A window without title bar : its size, the room its buttons leave (env(titlebar-area-*)), where it's dragged from,
    and on Windows, where nidium draws the buttons, their colors.

        nidium tests/title-bar/index.nml

    Ends with 0 when all is as expected. With --stay it says what changes instead, and stays (to press the buttons).
*/

const failures = [];
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const check = (what, value, expected) => {
    if (JSON.stringify(value) !== JSON.stringify(expected)) {
        failures.push(`${what}: ${JSON.stringify(value)}, expected ${JSON.stringify(expected)}`);
    }
};
const windows = process.platform == "win32";

document.head.appendChild(document.createElement("style")).textContent = `
    body { margin: 0; background: #ffffff; font: 14px sans-serif }
    #bar { position: absolute; left: env(titlebar-area-x, 1px); top: env(titlebar-area-y, 2px);
           width: env(titlebar-area-width, 100px); height: env(titlebar-area-height, 20px); app-region: drag }
    #button { position: absolute; left: 100px; top: 4px; width: 60px; height: 24px; app-region: no-drag }
    #page { position: absolute; inset: 0 }
`;
document.body.innerHTML = `<div id="page"></div><div id="bar"><div id="button"></div></div>`;

const page = document.getElementById("page"), bar = document.getElementById("bar");
const rect = () => {
    const { x, y, width, height } = bar.getBoundingClientRect();

    return [x, y, width, height].map(Math.round);
};

/* The darkest and the lightest gray in the square of a button, from the right */
function button(index) {
    const ratio = devicePixelRatio, screen = document.getScreenData();
    let low = 255, high = 0;

    for (let y = Math.round(8 * ratio); y < 24 * ratio; y++) {
        for (let x = Math.round(screen.width - (46 * index + 31) * ratio); x < screen.width - (46 * index + 15) * ratio; x++) {
            const value = screen.data[(y * screen.width + x) * 4 + 1];

            low = Math.min(low, value);
            high = Math.max(high, value);
        }
    }

    return [low < 100 ? "dark" : low, high > 155 ? "light" : high].join();
}

const buttons = () => [button(0), button(1), button(2)];
const said = () => JSON.stringify({ window: [innerWidth, innerHeight], bar: rect(), maximized: window.isMaximized(), buttons: buttons() });

await wait(700);

if (process.argv.includes("--stay")) {
    let last = "";

    window.addEventListener("close", () => console.log("closed"));

    while (true) {
        const now = said();

        if (now !== last) {
            console.log(last = now);
        }

        await wait(50);
    }
}

const none = [0, 0, 600, 32], all = ["dark,light", "dark,light", "dark,light"];

check("window", [innerWidth, innerHeight], [600, 400]);
check("screen", [document.getScreenData().width, document.getScreenData().height], [600, 400].map((size) => size * devicePixelRatio));
check("drag", [[50, 10], [120, 10], [200, 10], [200, 100]].map(([x, y]) => window.dragsWindowAt(rect()[0] + x, y)), [true, false, true, false]);

if (windows) {
    check("area", rect(), [0, 0, 600 - 46 * 3, 32]);
    check("on white", buttons(), all);

    page.style.background = "#101010";
    await wait(200);
    check("on black", buttons(), all);

    window.titleBarButtons = "dark";
    await wait(200);
    check("dark on black", buttons().every((one) => !one.endsWith("light")), true);

    page.style.background = "";
    window.titleBarButtons = "light";
    await wait(200);
    check("light on white", buttons(), ["255,light", "255,light", "255,light"]);

    window.titleBarButtons = "auto";
    document.body.style.background = "#101010";
    await wait(200);
    check("on a black body", buttons(), all);
    document.body.style.background = "linear-gradient(#000, #111)";
    await wait(200);
    check("on a gradient", buttons(), all);
    document.body.style.background = "";
} else {
    const [x, y, width, height] = rect();

    /* The system resizes the window from its edges, and from further at its corners, whatever the bar says */
    const drags = (points) => points.map(([x, y]) => window.dragsWindowAt(x, y));

    bar.style.cssText = "left: 0; top: 0; width: 600px; height: 40px";
    await wait(100);
    check("edges", drags([[300, 0], [300, 2], [1, 30], [599, 30], [5, 5], [14, 6], [595, 5], [586, 6]]), Array(8).fill(false));
    check("inside them", drags([[300, 4], [20, 5], [580, 5], [5, 20], [595, 20], [12, 12], [588, 12]]), Array(7).fill(true));
    bar.style.cssText = "";
    await wait(100);
    check("area", [x > 50 && x < 100, y, x + width, height > 20 && height < 60], [true, 0, 600, true]);
}

window.titleBarButtons = "none";
await wait(200);
check("without buttons", windows ? rect() : [...rect().slice(0, 3), 32], none);
check("nothing there", buttons(), windows ? ["255,light", "255,light", "255,light"] : buttons());

window.titleBarButtons = "auto";
await wait(200);
window.innerWidth = 700;
await wait(400);
check("resized", rect()[0] + rect()[2], windows ? 700 - 46 * 3 : 700);

console.log(failures.length > 0 ? `TITLE BAR failed\n${failures.join("\n")}` : "TITLE BAR ok");
process.exit(failures.length > 0 ? 1 : 0);
