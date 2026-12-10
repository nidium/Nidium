/*
    What the display of a document has to do : the boxes of the elements are
    where the styles put them, painted as the styles say, follow the
    changes of the document, and the mouse events of their canvases become
    the ones of the DOM. Prints "DISPLAY <passed>/<checks>".
*/
const boxOf = (node) => node[Object.getOwnPropertySymbols(node).find((symbol) => symbol.description == "box")];
let screen = null;
let passed = 0, checks = 0;

function frames(count) {
    return new Promise((done) => {
        const step = () => (--count <= 0 ? done() : requestAnimationFrame(step));

        requestAnimationFrame(step);
    });
}

async function draw() {
    await frames(4);
    screen = document.getScreenData();
}

function pixel(x, y) {
    const ratio = screen.width / innerWidth;
    const i = (Math.round(y * ratio) * screen.width + Math.round(x * ratio)) * 4;

    return `${screen.data[i]},${screen.data[i + 1]},${screen.data[i + 2]}`;
}

function rect(node) {
    const d = boxOf(node).canvas.getDimensions();

    return `${d.aleft},${d.atop} ${d.width}x${d.height}`;
}

function check(what, value, expected) {
    checks++;

    if (value === expected) {
        passed++;
    } else {
        console.log(`  FAIL ${what}: ${value}, expected ${expected}`);
    }
}

window.addEventListener("load", async () => {
    try {
        const card = document.getElementById("card"), button = document.getElementById("btn");
        const long = document.getElementById("long"), checkbox = document.getElementById("cb");

        await draw();
        check("flex container", pixel(5, 5), "30,60,200");
        check("flex item", pixel(50, 25), "255,255,255");
        check("flex item with its class", pixel(200, 25), "255,200,0");
        check("border", pixel(22, 72), "200,0,0");
        check("background", pixel(30, 80), "0,160,0");
        check("absolute box", pixel(380, 280), "128,0,128");
        check("background of the body", pixel(395, 150), "240,240,240");
        check("block with margin, border and padding", rect(card), "20,70 360x47");
        check("text then inline element", boxOf(card.firstChild.firstChild).canvas.getDimensions().width
                                          == boxOf(card.firstChild.lastChild).canvas.getDimensions().left, true);
        check("inline-block keeps the width of its content", boxOf(button).canvas.getDimensions().width < 100, true);
        check("text on several lines", boxOf(long.firstChild).lines > 2, true);
        check("its box is as high", rect(long).endsWith(`x${boxOf(long.firstChild).lines * 19}`), true);

        /* The document changes */
        const extra = document.createElement("div");

        document.querySelector(".sel").classList.remove("sel");
        card.style.background = "rgb(0, 0, 255)";
        document.querySelector(".hidden").classList.remove("hidden");
        extra.style.cssText = "height: 20px; background: rgb(1, 2, 3)";
        document.body.insertBefore(extra, document.body.firstChild);
        await draw();
        check("inserted first", pixel(5, 5), "1,2,3");
        check("class removed", pixel(200, 45), "255,255,255");
        check("style attribute", pixel(30, 100), "0,0,255");
        check("display: none removed", rect(card), "20,90 360x66");
        extra.remove();
        await draw();
        check("removed", pixel(5, 5), "30,60,200");

        /* The mouse : what the canvases get from nidium */
        const viewport = boxOf(document).canvas;
        const mouse = (type, node, x, y) => viewport.fireEvent(type, { x, y, target: boxOf(node).canvas, which: 1 });
        const b = boxOf(button).canvas.getDimensions();
        const log = [];

        for (const type of ["pointerdown", "mousedown", "mouseup", "click", "mouseover", "mouseenter", "mouseout",
                            "mouseleave"]) {
            document.addEventListener(type, (ev) => log.push(`${type}:${ev.target.id || ev.target.localName}`), true);
        }

        button.addEventListener("click", () => {
            button.textContent = "Clicked";
        });

        mouse("mousemove", button.firstChild, b.aleft + 5, b.atop + 5);
        await draw();
        check(":hover", pixel(b.aleft + 2, b.atop + 2), "200,0,0");
        check(":hover of the ancestors", document.body.matches(":hover"), true);
        mouse("mousedown", button.firstChild, b.aleft + 5, b.atop + 5);
        await draw();
        check(":active", pixel(b.aleft + 2, b.atop + 2), "0,0,200");
        mouse("mouseup", button.firstChild, b.aleft + 5, b.atop + 5);
        await draw();
        check("click listener", button.textContent, "Clicked");
        check("events", log.join(" "), "mouseover:btn mouseenter:html mouseenter:body mouseenter:btn pointerdown:btn "
                                       + "mousedown:btn mouseup:btn click:btn");

        const c = boxOf(checkbox).canvas.getDimensions();

        mouse("mousemove", checkbox, c.aleft + 5, c.atop + 5);
        mouse("mousedown", checkbox, c.aleft + 5, c.atop + 5);
        mouse("mouseup", checkbox, c.aleft + 5, c.atop + 5);
        await draw();
        check("a click checks the box", checkbox.checked, true);
        check("which is painted", pixel(c.aleft + 6, c.atop + 6), "0,0,0");
    } catch (e) {
        console.log(`  FAIL ${e} ${e.stack}`);
    }

    console.log(`DISPLAY ${passed}/${checks}`);
    process.exit(0);
});
