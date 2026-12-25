/*
    What an application has once its window went to a display with another scale (Windows).

        NIDIUM_CHANGE_SCALE=1500:1.5 nidium tests/display-scale/index.nml

    Reads the window before and after : the same thing has to be at the same place in points. Ends with 0 when it is.
*/
const failures = [], told = [];
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const check = (what, value, expected) => {
    if (JSON.stringify(value) !== JSON.stringify(expected)) {
        failures.push(`${what}: ${JSON.stringify(value)}, expected ${JSON.stringify(expected)}`);
    }
};

document.body.innerHTML = "";
document.body.style.cssText = "margin: 0; background: #ffffff; font: 40px sans-serif";

function box(name, left, top, style = "") {
    const element = document.createElement(name);

    element.style.cssText = `position: absolute; left: ${left}px; top: ${top}px; width: 80px; height: 80px; ${style}`;
    document.body.appendChild(element);

    return element;
}

box("div", 10, 10, "background: #ff0000; border-radius: 8px; box-shadow: 0 0 10px #000");
box("div", 110, 10).textContent = "\u2588\u2588\u2588";

const lined = box("div", 210, 10, "border: 1px solid #0000ff; box-sizing: border-box; background: #00ff00");

/* A bitmap keeps its size, whatever the display */
const bitmap = box("canvas", 10, 110);

bitmap.width = bitmap.height = 80;
bitmap.getContext("2d").fillStyle = "#ff00ff";
bitmap.getContext("2d").fillRect(0, 0, 80, 80);

/* Canvases that have the pixels of their box, drawn once : a record, and a surface. Half of each, and more once the scale changed */
function canvas(left, record) {
    const made = box("canvas", left, 110);

    made.setAttribute("autosize", "");

    const context = made.getContext("2d", { record });

    context.fillStyle = "#ff8000";
    context.save();
    context.beginPath();
    context.rect(0, 0, 80, 60);
    context.clip();
    context.translate(0, 40);
    context.fillRect(0, -40, 80, 40);

    return context;
}

const contexts = [canvas(110, true), canvas(210, false)];
const fitted = box("canvas", 310, 110);

fitted.setAttribute("autosize", "");

const gl = fitted.getContext("webgl");
const drawGL = () => {
    gl.clearColor(0, 1, 1, 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    requestAnimationFrame(drawGL);
};

drawGL();
addEventListener("resize", () => told.push("resize"));
matchMedia("(min-resolution: 1.2dppx)").addEventListener("change", (event) => told.push(`media ${event.matches}`));

function pixels() {
    const ratio = devicePixelRatio, screen = document.getScreenData();
    const at = (x, y) => {
        const index = (Math.floor(y * ratio) * screen.width + Math.floor(x * ratio)) * 4;

        /* A place in points is on a pixel, give or take the precision of the numbers */
        return Array.from(screen.data.slice(index, index + 3), (value) => Math.min(Math.round(value / 16) * 16, 255)).join();
    };

    return {
        size: [screen.width / ratio, screen.height / ratio].map(Math.round),
        box: [at(50, 50), at(12, 50), at(88, 50)],
        text: at(130, 35),
        lined: [at(210.4, 50), at(250, 50), at(289.8, 50), at(291, 50)],
        bitmap: [at(12, 112), at(88, 188), at(91, 150)],
        record: [at(112, 112), at(188, 148), at(150, 155), at(150, 175), at(191, 130)],
        surface: [at(212, 112), at(288, 148), at(250, 155), at(250, 175), at(291, 130)],
        webgl: [at(312, 112), at(388, 188), at(391, 150)]
    };
}

await wait(1000);

const first = devicePixelRatio, before = pixels();

check("colors", [before.box[0], before.text, before.lined[1], before.bitmap[0], before.record[0], before.surface[0], before.webgl[0]],
      ["255,0,0", "0,0,0", "0,255,0", "255,0,255", "255,128,0", "255,128,0", "0,255,255"]);

for (let i = 0; i < 50 && devicePixelRatio === first; i++) {
    await wait(100);
}

await wait(500);
check("changed", devicePixelRatio !== first, true);
check("pixels", pixels(), before);
check("told", told, first < 1.2 && devicePixelRatio > 1.2 ? ["media true", "resize"] : ["resize"]);

/* The matrix and the clip they had : 20 more points, the last 20 are clipped */
for (const context of contexts) {
    context.fillRect(0, 0, 80, 40);
}

await wait(300);

for (const [name, colors] of [["record", pixels().record], ["surface", pixels().surface]]) {
    check(`${name}, drawn again`, colors.slice(2, 4), ["255,128,0", "255,255,255"]);
}

console.log(failures.length > 0 ? `DISPLAY SCALE failed\n${failures.join("\n")}` : "DISPLAY SCALE ok");
process.exit(failures.length > 0 ? 1 : 0);
