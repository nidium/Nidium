/*
    What a display of the document has to do for somebody who uses it : the mouse becomes the events
    of the DOM, with :hover and :active, a click, the cursor ; a box scrolls ; a field is typed in ; an
    image and a <canvas> show. Only through what an application can ask : pixels of the window, events,
    the geometry elements tell. Prints "INTERACT <passed>/<checks>" : every display has to pass them all.
*/
let screen = null;
let passed = 0, checks = 0;

function frames(count) {
    return new Promise((done) => {
        const step = () => (--count <= 0 ? done() : requestAnimationFrame(step));

        requestAnimationFrame(step);
    });
}

async function draw() {
    await frames(5);
    screen = document.getScreenData();
}

function color(x, y) {
    const ratio = screen.width / innerWidth;
    const i = (Math.round(y * ratio) * screen.width + Math.round(x * ratio)) * 4;

    return [screen.data[i], screen.data[i + 1], screen.data[i + 2]];
}

function pixel(x, y) {
    return color(x, y).join(",");
}

/* The first x of a row, from |from| to |to|, where the pixel is this color : -1 for none */
function find(y, from, to, expected) {
    for (let x = from; x < to; x++) {
        if (pixel(x, y) === expected) {
            return x;
        }
    }

    return -1;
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
        /* The canvas of the window gets the events of the mouse : what nidium does with a real one */
        const boxOf = (node) => node[Object.getOwnPropertySymbols(node).find((symbol) => symbol.description == "box")];
        const viewport = boxOf(document).canvas;
        /*
            |over| : the element that is there, and where its box is. Nidium says which canvas an event of
            the mouse is on : a display whose boxes are canvases of JS reads it, the others find the element
            from the place.
        */
        const mouse = (type, x, y, over = null, left = 0, top = 0, keys = {}) => {
            const box = over === null ? undefined : boxOf(over);

            viewport.fireEvent(type, Object.assign({ x, y, which: 1, target: box === undefined ? viewport : box.canvas,
                                                     layerX: x - left, layerY: y - top }, keys));
        };
        const $ = (id) => document.getElementById(id);
        const button = $("btn"), field = $("field"), scroller = $("scroller"), link = $("link");
        const seen = [];

        for (const type of ["mouseenter", "mouseleave", "mousedown", "mouseup", "click", "pointerdown", "mousemove"]) {
            button.addEventListener(type, (e) => seen.push(`${type}@${e.offsetX},${e.offsetY}`));
        }

        document.getScreenData();
        await draw();

        /* {{{ Boxes */
        check("a button", pixel(50, 25), "0,0,200");
        check("a gradient, from red", color(12, 65)[0] > 200 && color(12, 65)[2] < 60, true);
        check("to blue", color(108, 65)[2] > 200 && color(108, 65)[0] < 60, true);
        check("a background placed at the center of its box", color(250, 30)[0] > 200 && color(250, 30)[2] < 60, true);
        check("and away from it", color(232, 12)[2] > 200 && color(232, 12)[0] < 60, true);
        check("the size of a box", `${$("sized").clientWidth}x${$("sized").clientHeight}`, "194x14");
        check("a text clamped to two lines", $("clamp").clientHeight, 40);
        check("the size of the document", document.documentElement.clientWidth, 400);
        /* }}} */

        /* {{{ The mouse */
        mouse("mousemove", 50, 25, button, 10, 10);
        await draw();
        check("hover", pixel(50, 25), "0,200,0");
        check("enter", seen.join(" "), "mouseenter@40,15 mousemove@40,15");
        /* On the canvas that is under the mouse : the one of the box, or of the window when nidium has the boxes */
        check("the cursor of what is hovered", (boxOf(button) || boxOf(document)).canvas.cursor, "pointer");

        mouse("mousedown", 50, 25, button, 10, 10);
        await draw();
        check("active", pixel(50, 25), "200,0,0");
        mouse("mouseup", 50, 25, button, 10, 10);
        await draw();
        check("released", pixel(50, 25), "0,200,0");
        check("a click", seen.slice(2).join(" "), "pointerdown@40,15 mousedown@40,15 mouseup@40,15 click@40,15");

        /* The modifier keys held, that the native events carry (until 2026-12-20 they were all false) */
        const pressed = [];
        const onKeys = (e) => pressed.push(`${e.type}:${e.shiftKey ? "shift" : ""}${e.ctrlKey ? "ctrl" : ""}` +
                                        `${e.altKey ? "alt" : ""}${e.metaKey ? "meta" : ""}`);
        button.addEventListener("mousedown", onKeys);
        button.addEventListener("click", onKeys);
        mouse("mousedown", 50, 25, button, 10, 10, { shiftKey: true, metaKey: true });
        mouse("mouseup", 50, 25, button, 10, 10, { shiftKey: true, metaKey: true });
        mouse("mousedown", 50, 25, button, 10, 10, { altKey: true });
        mouse("mouseup", 50, 25, button, 10, 10, { altKey: true });
        await draw();
        button.removeEventListener("mousedown", onKeys);
        button.removeEventListener("click", onKeys);
        check("the modifier keys of a click", pressed.join(" "), "mousedown:shiftmeta click:shiftmeta mousedown:alt click:alt");
        seen.length = 6;

        mouse("mousemove", 300, 25);
        await draw();
        check("not hovered anymore", pixel(50, 25), "0,0,200");
        check("leave", seen[seen.length - 1].startsWith("mouseleave"), true);
        check("the cursor of nothing", viewport.cursor, "default");

        /* A link in a text : where it is, its gray background tells */
        const texts = [];
        const at = find(350, 10, 300, "200,200,200");

        link.addEventListener("click", (e) => {
            texts.push("link");
            e.preventDefault();
        });
        $("text").addEventListener("click", () => texts.push("text"));

        check("a link in a text is drawn", at > 60, true);
        mouse("mousemove", at + 3, 350, $("text"), 10, 340);
        await draw();
        check("and hovered", `${document.querySelector("#link:hover") === link} ${pixel(at + 1, 342)}`, "true 255,255,0");
        mouse("mousedown", at + 3, 350, $("text"), 10, 340);
        mouse("mouseup", at + 3, 350, $("text"), 10, 340);
        check("and clicked, then what has it", texts.join(" "), "link text");
        mouse("mousemove", 300, 25);
        /* }}} */

        /* {{{ A class that takes the gradient away, and gives it back */
        $("grad").className = "at plain";
        await draw();
        check("no gradient anymore", pixel(60, 65), "9,8,7");
        $("grad").className = "at";
        await draw();
        check("the gradient again", color(12, 65)[0] > 200 && color(108, 65)[2] > 200, true);
        /* }}} */

        /* {{{ A field */
        const dark = (left, right, top, bottom) => {
            for (let y = top; y < bottom; y++) {
                for (let x = left; x < right; x++) {
                    const [r, g, b] = color(x, y);

                    if (r < 100 && g < 100 && b < 100) {
                        return true;
                    }
                }
            }

            return false;
        };

        check("the value of a field is drawn", dark(13, 50, 93, 112), true);
        check("on its background", pixel(150, 102), "255,255,255");
        mouse("mousedown", 100, 102, field, 10, 90);
        mouse("mouseup", 100, 102, field, 10, 90);
        await draw();
        check("a field that is clicked has the focus", document.activeElement === field, true);
        check("and its outline", pixel(8, 102), "255,0,255");

        const inputs = [];

        field.addEventListener("input", (e) => inputs.push(e.inputType));
        field.setSelectionRange(3, 3);
        window.fireEvent("keypress", { char: "d" });
        window.fireEvent("keypress", { char: "e" });
        check("typing", `${field.value} ${inputs.join(" ")}`, "abcde insertText insertText");
        window.fireEvent("keydown", { keyCode: 8 });
        check("deleting", field.value, "abcd");
        mouse("mousedown", 300, 500);
        mouse("mouseup", 300, 500);
        await draw();
        check("a press elsewhere takes the focus", document.activeElement === field, false);
        check("and the outline", pixel(8, 102), "240,240,240");
        /* }}} */

        /* {{{ Scrolling */
        let scrolls = 0;

        scroller.addEventListener("scroll", () => scrolls++);
        check("what a box scrolls", `${scroller.clientHeight} ${scroller.scrollHeight} ${scroller.scrollTop}`, "100 240 0");
        check("its first row", pixel(100, 150), "255,255,255");
        /* A notch of a wheel, towards the user */
        window.scrollWheel(100, 170, 0, 40, 1, 0);
        await draw();
        check("the wheel scrolls it", `${scroller.scrollTop} ${scrolls > 0}`, "40 true");
        check("the second row is at its top", pixel(100, 150), "200,220,255");
        scroller.scrollTop = 1000;
        await draw();
        check("kept in its limits", scroller.scrollTop, 140);
        scroller.scrollTop = 0;
        await draw();
        check("and back", `${scroller.scrollTop} ${pixel(100, 150)}`, "0 255,255,255");

        /* Its bar : shown while it scrolls, then under the mouse, where a press beside its thumb is a page */
        window.scrollWheel(100, 170, 0, 40, 1, 0);
        await draw();
        check("a bar shows while it scrolls", pixel(205, 150) !== pixel(100, 150), true);
        await new Promise((done) => setTimeout(done, 1500));
        await draw();
        check("and goes", pixel(205, 150), pixel(100, 150));
        mouse("mousemove", 205, 180, scroller, 10, 130);
        await draw();
        check("it comes back under the mouse, on a track", pixel(197, 225) !== pixel(100, 225), true);
        mouse("mousedown", 205, 225, scroller, 10, 130);
        mouse("mouseup", 205, 225, scroller, 10, 130);
        await draw();
        check("a press under its thumb is a page", scroller.scrollTop, 130);
        check("which nothing else gets", document.activeElement === document.body || document.activeElement === null, true);

        /* scrollIntoView() : rows of 40, a box of 100 that scrolls up to 140 */
        const rows = scroller.children;

        rows[5].scrollIntoView();
        await draw();
        check("scrollIntoView(), in its limits", scroller.scrollTop, 140);
        rows[0].scrollIntoView({ block: "nearest" });
        await draw();
        check("nearest, above", scroller.scrollTop, 0);
        rows[2].scrollIntoView({ block: "center" });
        await draw();
        check("center", scroller.scrollTop, 50);
        rows[3].scrollIntoView({ block: "nearest" });
        await draw();
        check("nearest, below", scroller.scrollTop, 60);
        rows[3].scrollIntoView({ block: "nearest" });
        await draw();
        check("nearest, already seen", scroller.scrollTop, 60);
        rows[2].scrollIntoView(false);
        await draw();
        check("false is the end", scroller.scrollTop, 20);

        /* The system's appearance and pointer, as the media queries see them */
        check("prefers-color-scheme is window.colorScheme",
              matchMedia("(prefers-color-scheme: dark)").matches, window.colorScheme === "dark");
        check("a desktop has a fine pointer that hovers", matchMedia("(pointer: fine) and (hover: hover)").matches, true);

        /* {{{ Fingers (window.touch() : as a touch screen gives them) */
        const seen2 = [];
        const record = (event) => seen2.push(event.pointerType ? `${event.type}:${event.pointerType}${event.isPrimary ? "" : "2"}` : event.type);
        const kinds = ["pointerdown", "pointerup", "pointercancel", "touchstart", "touchend", "touchmove", "touchcancel",
                       "mousedown", "mouseup", "click"];

        for (const kind of kinds) {
            button.addEventListener(kind, record);
        }

        await draw();
        window.touch("start", 1, 50, 25);
        window.touch("end", 1, 50, 25);
        await draw();
        /* As a browser does for a quick tap : the pointer and the touches, then the mouse (at the frame) */
        check("a tap", seen2.join(" "), "pointerdown:touch touchstart pointerup:touch touchend mousedown mouseup click");

        /* Kept by the document : no mouse */
        seen2.length = 0;
        const keep = (event) => event.preventDefault();

        button.addEventListener("touchstart", keep);
        window.touch("start", 1, 50, 25);
        window.touch("end", 1, 50, 25);
        await draw();
        check("a touchstart prevented makes no mouse", seen2.join(" "), "pointerdown:touch touchstart pointerup:touch touchend");
        button.removeEventListener("touchstart", keep);

        seen2.length = 0;
        button.style.touchAction = "none";
        await draw();
        window.touch("start", 1, 50, 25);
        window.touch("end", 1, 50, 25);
        await draw();
        check("touch-action: none makes no mouse", seen2.join(" "), "pointerdown:touch touchstart pointerup:touch touchend");
        button.style.touchAction = "";

        /* A second finger : another pointer, not the primary one */
        seen2.length = 0;
        const touched = [];

        button.addEventListener("touchstart", (event) => touched.push(`${event.touches.length}/${event.changedTouches[0].identifier}`));
        window.touch("start", 1, 50, 25);
        window.touch("start", 2, 60, 25);
        window.touch("end", 2, 60, 25);
        window.touch("end", 1, 50, 25);
        await draw();
        check("two fingers", seen2.filter((one) => one.startsWith("pointerdown")).join(" "), "pointerdown:touch pointerdown:touch2");
        check("their touches", touched.join(" "), "1/1 2/2");

        /* A long press : the menu, and no click */
        seen2.length = 0;
        button.addEventListener("contextmenu", record);
        window.touch("start", 1, 50, 25);
        await new Promise((done) => setTimeout(done, 650));
        window.touch("end", 1, 50, 25);
        await draw();
        check("a long press", seen2.filter((one) => one.startsWith("contextmenu") || one === "click").join(" "), "contextmenu:touch");

        /* A finger that drags the box that scrolls : it scrolls, its pointer is cancelled, its touches go on */
        const moved = [];

        scroller.scrollTop = 0;
        await draw();
        scroller.addEventListener("pointercancel", (event) => moved.push(event.type));
        scroller.addEventListener("touchmove", () => moved.length < 3 && moved.push("touchmove"));
        window.touch("start", 1, 100, 200);

        for (let y = 190; y >= 140; y -= 10) {
            window.touch("move", 1, 100, y);
            await draw();
        }

        window.touch("end", 1, 100, 140);
        await draw();
        check("a finger scrolls", scroller.scrollTop > 20, true);
        check("its pointer is cancelled, its touches go on", moved.includes("pointercancel") && moved.includes("touchmove"), true);

        /* touch-action along one axis : a finger that goes along the other one drags, its pointer goes on */
        const upwards = async () => {
            window.touch("start", 1, 100, 200);

            for (let y = 190; y >= 140; y -= 10) {
                window.touch("move", 1, 100, y);
                await draw();
            }

            window.touch("end", 1, 100, 140);
            await draw();
        };
        const panMoves = [];
        const countMove = (event) => panMoves.push(event.type);

        /* (A finger that comes down stops what the one before threw) */
        window.touch("start", 1, 100, 200);
        window.touch("end", 1, 100, 200);
        await draw();
        scroller.addEventListener("pointermove", countMove);
        scroller.scrollTop = 0;
        scroller.style.touchAction = "pan-x";
        moved.length = 0;
        await draw();
        await upwards();
        check("touch-action: pan-x, a finger that goes up scrolls nothing", scroller.scrollTop, 0);
        check("its pointer goes on", !moved.includes("pointercancel") && panMoves.length > 3, true);
        scroller.style.touchAction = "pan-y";
        await draw();
        await upwards();
        check("touch-action: pan-y, it scrolls", scroller.scrollTop > 20, true);
        scroller.style.touchAction = "";
        scroller.removeEventListener("pointermove", countMove);

        /* A finger gives the focus when it lifts from a tap : one that scrolls from a field doesn't focus it */
        const inner = document.createElement("input");

        inner.style.cssText = "display: block; width: 150px; height: 40px; border: 0; padding: 0; margin: 0;";
        scroller.insertBefore(inner, scroller.children[1]);
        window.touch("start", 1, 100, 200);
        window.touch("end", 1, 100, 200);
        scroller.scrollTop = 0;
        await draw();
        /* (it was a tap if nothing was thrown anymore : how long that lasts depends on the machine) */
        inner.blur();
        await draw();
        await upwards();
        check("a finger that scrolls from a field doesn't focus it", `${scroller.scrollTop > 20} ${document.activeElement === inner}`, "true false");
        window.touch("start", 1, 100, 200);
        window.touch("end", 1, 100, 200);
        scroller.scrollTop = 0;
        await draw();
        inner.blur();
        await draw();
        window.touch("start", 1, 100, 200);
        await draw();
        check("nor does one that comes down on it", document.activeElement === inner, false);
        window.touch("end", 1, 100, 200);
        await draw();
        check("a tap does", document.activeElement === inner, true);
        scroller.scrollTop = 0;
        await draw();
        window.touch("start", 1, 100, 225);

        for (let y = 215; y >= 165; y -= 10) {
            window.touch("move", 1, 100, y);
            await draw();
        }

        window.touch("end", 1, 100, 165);
        await draw();
        check("a finger that scrolls elsewhere leaves the focus where it is", `${scroller.scrollTop > 20} ${document.activeElement === inner}`, "true true");
        inner.remove();
        window.touch("start", 1, 100, 200);
        window.touch("end", 1, 100, 200);
        scroller.scrollTop = 0;
        await draw();
        /* }}} */

        /* {{{ setPointerCapture() : the pointer events go to what captured it, until it's let go */
        const captured = [];
        const capture = (event) => button.setPointerCapture(event.pointerId);
        const note = (event) => captured.push(`${event.type}:${event.target === button ? "btn" : "other"}`);
        const noted = ["gotpointercapture", "lostpointercapture", "pointermove", "pointerup"];

        mouse("mousemove", 50, 25);
        await draw();
        button.addEventListener("pointerdown", capture);

        for (const kind of noted) {
            document.addEventListener(kind, note);
        }

        mouse("mousedown", 50, 25);
        mouse("mousemove", 300, 300);
        const held = button.hasPointerCapture(1);

        mouse("mouseup", 300, 300);
        await draw();
        check("a captured pointer", `${held} ${captured.join(" ")}`,
              "true gotpointercapture:btn pointermove:btn pointerup:btn lostpointercapture:btn");
        check("let go once the button is up", button.hasPointerCapture(1), false);

        let refused = "";

        try {
            button.setPointerCapture(42);
        } catch (error) {
            refused = error.name;
        }

        check("a pointer that isn't there", refused, "NotFoundError");
        button.removeEventListener("pointerdown", capture);

        for (const kind of noted) {
            document.removeEventListener(kind, note);
        }

        /* }}} */

        {
            /* {{{ All of the mouse is for what captured it : the click is, not the button that was pressed and dragged */
            const sheet = document.createElement("div");
            const told = [];
            const tell = (event) => told.push(`${event.type}:${event.target.id}`);
            const kinds = ["mousemove", "mouseup", "click", "dblclick", "mouseover"];

            sheet.style.cssText = "position: absolute; left: 0; top: 0; width: 400px; height: 600px; background: white";
            sheet.innerHTML = "<div id='outer' style='height: 100px'><button id='held' style='width: 100px; height: 40px'></button></div>"
                + "<button id='other' style='width: 100px; height: 40px'></button>";
            document.body.append(sheet);
            await draw();

            for (const kind of kinds) {
                sheet.addEventListener(kind, tell);
            }

            const drag = (by) => {
                const hold = (event) => by.setPointerCapture(event.pointerId);

                told.length = 0;
                $("held").addEventListener("pointerdown", hold, { once: true });
            };

            mouse("mousemove", 50, 20);
            drag($("outer"));
            mouse("mousedown", 50, 20);
            mouse("mousemove", 60, 30);
            mouse("mouseup", 60, 30);
            mouse("dblclick", 60, 30);
            check("a click after a capture", told.join(" "),
                  "mouseover:outer mousemove:outer mouseup:outer click:outer mouseover:held dblclick:outer");

            /* What captured it has nothing of what was pressed, and the mouse is over something else */
            drag($("other"));
            mouse("mousedown", 50, 20);
            mouse("mousemove", 50, 60);
            check("the hover while it's captured", `${$("other").matches(":hover")} ${$("held").matches(":hover")}`, "true false");
            {
                let turned = "";

                sheet.addEventListener("wheel", (event) => { turned = event.target.id; }, { once: true });
                mouse("mousewheel", 50, 20, null, 0, 0, { xrel: 0, yrel: 1 });
                check("the wheel is for what is under it", `${turned} ${$("other").matches(":hover")}`, "held true");
            }
            mouse("mouseup", 50, 60);
            check("a click on what captured it", told.join(" "),
                  "mouseover:other mousemove:other mouseup:other click:other mouseover:outer");

            told.length = 0;
            mouse("mousemove", 50, 20);
            mouse("mousedown", 50, 20);
            mouse("mouseup", 50, 20);
            mouse("dblclick", 50, 20);
            check("and without a capture", told.join(" "), "mouseover:held mousemove:held mouseup:held click:held dblclick:held");

            /* The same with a finger, whose capture ends before the mouse it makes is released */
            drag($("outer"));
            window.touch("start", 1, 50, 20);
            await draw();
            window.touch("end", 1, 50, 20);
            await draw();
            check("a click of a finger that was captured", told.filter((one) => one.startsWith("click")).join(), "click:outer");
            told.length = 0;
            window.touch("start", 1, 50, 20);
            await draw();
            window.touch("end", 1, 50, 20);
            await draw();
            check("and of the next one", told.filter((one) => one.startsWith("click")).join(), "click:held");
            /* }}} */

            /* {{{ pointer-events: none : the mouse is for what is under it, but for what says "auto" */
            sheet.innerHTML = "<div id='under' style='height: 200px'></div>"
                + "<div id='veil' style='position: absolute; left: 0; top: 0; width: 300px; height: 200px; pointer-events: none'>"
                + "<p style='margin: 0; line-height: 20px'>text <a id='dead'>dead</a> <a id='live' style='pointer-events: auto'>live</a></p>"
                + "<button id='child' style='display: block; width: 100px; height: 40px'></button>"
                + "<button id='again' style='display: block; width: 100px; height: 40px; pointer-events: auto'></button></div>"
                + "<p id='line' style='margin: 0; line-height: 20px'><b id='bold'>one <i id='thin' style='pointer-events: none'>two</i></b></p>"
                + "<div id='below' style='position: relative; width: 200px; height: 60px; overflow-y: auto'><div style='height: 300px'></div>"
                + "</div><div id='roller' style='position: relative; top: -60px; width: 200px; height: 60px; overflow-y: auto; pointer-events: none'>"
                + "<div style='height: 300px'></div></div>";
            await draw();

            const who = (x, y) => {
                mouse("mousemove", x, y);

                return [...sheet.querySelectorAll(":hover")].pop()?.id;
            };
            const middle = (id) => {
                const rect = $(id).getBoundingClientRect();

                return [rect.left + rect.width / 2, rect.top + rect.height / 2];
            };

            check("a box that lets the mouse through", who(250, 150), "under");
            check("what it has too", who(...middle("child")), "under");
            check("its text", who(5, 10), "under");
            check("a span in it", who(...middle("dead")), "under");
            check("a span that says auto", who(...middle("live")), "live");
            check("a box that says auto", who(...middle("again")), "again");
            check("a span in a span : the one around it", who(...middle("thin")), "bold");
            check("inherited", getComputedStyle($("child")).pointerEvents, "none");

            const wheel = async () => {
                $("below").scrollTop = $("roller").scrollTop = 0;
                await draw();

                for (let i = 0; i < 3; i++) {
                    window.scrollWheel(50, $("below").getBoundingClientRect().top + 30, 0, 10);
                    await draw();
                }

                return `${$("below").scrollTop > 0} ${$("roller").scrollTop > 0}`;
            };

            check("the wheel scrolls what is under it", await wheel(), "true false");
            $("roller").style.pointerEvents = "";
            check("and it, once it has the mouse", await wheel(), "false true");

            told.length = 0;
            $("veil").style.pointerEvents = "auto";
            await draw();
            check("changed by a script", who(...middle("child")), "child");
            $("veil").style.pointerEvents = "none";
            await draw();
            told.length = 0;
            window.touch("start", 1, ...middle("child"));
            await draw();
            window.touch("end", 1, ...middle("child"));
            await draw();
            check("a finger goes through", told.filter((one) => one.startsWith("click")).join(), "click:under");
            sheet.remove();
            await draw();
            /* }}} */
        }
        mouse("mousemove", 300, 25);
        scroller.scrollTop = 0;
        await draw();
        /* }}} */

        /* {{{ What scripts ask of a style */
        const asked = getComputedStyle($("sized"));

        /* A percentage stays one : the computed value, not what the layout made of it */
        check("a computed value", `${asked.width} ${asked.height} ${asked.borderTopWidth} ${asked.boxSizing} ${asked.display}`, "50% 20px 3px border-box block");
        check("a shorthand", asked.padding, "5px");
        $("sized").style.setProperty("--tone", "rgb(1, 2, 3)");
        $("sized").style.width = "120px";
        check("known at once, without a frame", `${asked.width} ${asked.getPropertyValue("--tone")}`, "120px rgb(1, 2, 3)");
        $("sized").style.width = "";
        check("the one of the cursor", getComputedStyle(button).cursor, "pointer");

        /* Pseudo-elements : what the rules about one give, on what it inherits from its element */
        const before = getComputedStyle($("sized"), "::before"), after = getComputedStyle($("sized"), "::after");

        check("a pseudo-element", `${before.color} ${before.content} ${before.fontSize}`, 'rgb(1, 2, 3) "x" 14px');
        check("one no rule is about", `${after.color} ${after.fontSize} ${after.width}`, "rgb(0, 0, 0) 14px auto");
        check("the placeholder of a field", getComputedStyle(field, "::placeholder").color, "rgb(9, 9, 9)");
        check("with one colon, the ones that had one", getComputedStyle($("sized"), ":before").color, "rgb(1, 2, 3)");
        check("what isn't a pseudo-element has no style", `[${getComputedStyle($("sized"), "::nothing").color}]`, "[]");
        /* }}} */

        /* {{{ The name the web clamps a text with */
        $("clamp").style.cssText = "-webkit-line-clamp: 1";
        await draw();
        check("-webkit-line-clamp, in the style of an element", $("clamp").clientHeight, 20);
        /* }}} */

        /* {{{ What a window without title bar is dragged from */
        check("app-region: drag moves the window", `${window.dragsWindowAt(290, 395)} ${window.dragsWindowAt(20, 400)}`, "true true");
        check("but not a button in it", window.dragsWindowAt(130, 395), false);
        check("nor what is beside", window.dragsWindowAt(350, 395), false);
        $("bar").style.appRegion = "no-drag";
        await draw();
        check("a region that isn't one anymore", window.dragsWindowAt(290, 395), false);
        /* }}} */

        /* {{{ An image, a <canvas> */
        const picture = $("pic"), bitmap = $("draw");

        if (!picture.complete) {
            await new Promise((done) => picture.addEventListener("load", done));
        }

        const ctx = bitmap.getContext("2d");

        ctx.fillStyle = "rgb(0, 128, 0)";
        ctx.fillRect(0, 0, 30, 30);
        await draw();

        check("an image has its size", `${picture.clientWidth}x${picture.clientHeight}`, "40x20");
        check("and is drawn", pixel(20, 250) !== "240,240,240", true);
        check("not beside", pixel(60, 250), "240,240,240");
        check("a <canvas> has its size", `${bitmap.clientWidth}x${bitmap.clientHeight}`, "60x30");
        check("what is drawn on it", pixel(20, 285), "0,128,0");
        check("its background beside", pixel(60, 285), "255,255,0");
        /* }}} */

        /* {{{ line-clamp from a script, where an error comes from */
        $("clamp").style.lineClamp = "1";
        await draw();
        check("style.lineClamp", $("clamp").clientHeight, 20);

        const caught = await new Promise((done) => {
            window.addEventListener("error", (event) => {
                event.preventDefault();
                done(event);
            }, { once: true });
            setTimeout(() => { throw new Error("where"); }, 0);
        });

        check("the message of an error", caught.message, "where");
        check("its file", caught.filename.endsWith("interact.js"), true);
        check("its line", `${caught.lineno}`, /interact\.js:(\d+):\d+/.exec(caught.error.stack)[1]);
        check("its column", caught.colno > 1, true);
        /* }}} */

        /* {{{ What a review found (2026-12-22) */
        {
            const rectOf = (node) => node[Object.getOwnPropertySymbols(node).find((symbol) => symbol.description == "display node")].getBounds();
            const sheet = document.createElement("div");

            sheet.style.cssText = "position: absolute; left: 0; top: 0; width: 400px; height: 400px; background: white; font: 16px/20px Helvetica";
            document.body.append(sheet);

            const rows = (parent) => [...parent.children].map((child) => [child.textContent, rectOf(child).top])
                .sort((a, b) => a[1] - b[1]).map((row) => row[0]).join("");
            const row = (text) => {
                const node = document.createElement("div");

                node.textContent = text;

                return node;
            };
            const listOf = async () => {
                const list = document.createElement("div");

                list.append(row("X"), row("Y"));
                sheet.append(list);
                await draw();

                return list;
            };

            for (const [what, change, expected] of [
                ["prepend()", (list) => list.prepend(row("a"), row("b"), row("c")), "abcXY"],
                ["after()", (list) => list.firstChild.after(row("a"), row("b")), "XabY"],
                ["replaceWith()", (list) => list.firstChild.replaceWith(row("a"), row("b")), "abY"],
                ["insertAdjacentHTML()", (list) => list.insertAdjacentHTML("afterbegin", "<div>a</div><div>b</div>"), "abXY"],
                ["append()", (list) => list.append(row("a"), row("b")), "XYab"],
                ["prepend() of nodes that were displayed", (list) => list.prepend(list.lastChild, list.firstChild), "YX"]
            ]) {
                const list = await listOf();

                change(list);
                await draw();
                check(`several nodes at once, ${what}`, `${list.textContent} ${rows(list)}`, `${expected} ${expected}`);
                list.remove();
            }

            /* The wheel over a field that has more text than it shows is for its text */
            sheet.innerHTML = "<div id='around' style='height: 100px; overflow: auto'><textarea id='much' style='display: block; height: 40px'></textarea><div style='height: 400px'></div></div>";
            const around = document.getElementById("around"), much = document.getElementById("much");

            await draw();
            window.scrollWheel(20, 20, 0, 10);
            await draw();
            check("the wheel over a field with nothing more", around.scrollTop, 10);
            around.scrollTop = 0;
            much.value = "a\nb\nc\nd\ne\nf";
            await draw();
            window.scrollWheel(20, 20, 0, 10);
            await draw();
            check("over one that has more", around.scrollTop, 0);

            /* A control that is disabled */
            const heard = [];
            const at = (node) => {
                const { left, top, width, height } = rectOf(node);

                return { x: left + width / 2, y: top + height / 2, target: viewport, which: 1 };
            };

            sheet.innerHTML = "<button disabled=''><span>one</span></button><input type='checkbox' disabled=''/><button id='on'>two</button>";
            await draw();

            for (const type of ["mousedown", "mouseup", "click"]) {
                sheet.addEventListener(type, (event) => heard.push(`${event.target.localName} ${type}`));
            }

            for (const node of [sheet.querySelector("span"), sheet.querySelector("input"), document.getElementById("on")]) {
                viewport.fireEvent("mousedown", at(node));
                viewport.fireEvent("mouseup", at(node));
            }

            check("a control that is disabled isn't clicked", `${heard.join(", ")} ${sheet.querySelector("input").checked}`,
                  "button mousedown, button mouseup, button click false");

            /* What the mouse is on is removed : what it was in hears that the mouse leaves it */
            sheet.innerHTML = "<div id='p' style='height: 40px'><div id='c' style='height: 40px'>c</div></div><div id='q'>q</div>";
            await draw();
            const p = document.getElementById("p"), gone = document.getElementById("c"), q = document.getElementById("q"), left = [];

            viewport.fireEvent("mousemove", at(gone));
            p.addEventListener("mouseleave", () => left.push("leave"));
            sheet.addEventListener("mouseout", (event) => left.push(`out ${event.target.id}`));
            gone.remove();
            await draw();
            check(":hover of a node that was removed", `${gone.matches(":hover")} ${p.matches(":hover")}`, "false true");
            viewport.fireEvent("mousemove", at(q));
            check("the mouse leaves what had it", left.join(", "), "out p, leave");

            /* Two lists brought into view at once */
            sheet.innerHTML = "<div class='l' style='height: 40px; overflow: auto'><div style='height: 100px'></div><p>1</p></div>".repeat(2);
            await draw();
            const lists = [...sheet.querySelectorAll(".l")];

            lists.forEach((list) => list.lastChild.scrollIntoView());
            await draw();
            check("two scrollIntoView() in a frame", lists.every((list) => list.scrollTop > 50), true);

            /* The declarations of an element : what is set last wins */
            const own = document.createElement("div");

            own.style.background = "red";
            own.style.backgroundColor = "blue";
            own.style.background = "green";
            sheet.append(own);
            check("a shorthand set again", getComputedStyle(own).backgroundColor, "rgb(0, 128, 0)");
            own.style.marginTop = "5px";
            own.style.margin = "";
            check("a shorthand removed", own.style.cssText, "background: green;");
            own.setAttribute("style", "color: red !important; color: blue");
            own.style.width = "10px";
            check("what is important stays", own.style.color, "red");

            /* A list of choices */
            sheet.innerHTML = "<form><select><option>a</option><option selected=''>b</option><option>c</option></select></form>";
            const select = sheet.querySelector("select"), seen = [];
            const note = () => seen.push(`${select.selectedIndex}${select.value}${select.selectedOptions.length}`);

            note();
            select.value = "c";
            note();
            select.options[0].selected = true;
            note();
            select.value = "zz";
            note();
            sheet.firstChild.reset();
            note();
            select.options[1].removeAttribute("selected");
            note();
            select.options[0].disabled = true;
            note();
            select.options[1].remove();
            note();
            check("what a <select> has", seen.join(" "), "1b1 2c1 0a1 -10 1b1 0a1 1b1 1c1");

            /* The focus, and what it's in */
            sheet.innerHTML = "<div id='in'><p><input/></p></div><div id='out'></div>";
            sheet.querySelector("input").focus();
            check(":focus-within", `${["in", "out"].map((id) => document.getElementById(id).matches(":focus-within"))}`, "true,false");

            let stopped = 0;
            const stop = globalThis.stopTextInput;

            globalThis.stopTextInput = () => stopped++;
            document.getElementById("in").remove();
            await draw();
            globalThis.stopTextInput = stop;
            check("a field that is removed ends its input", stopped, 1);

            /* A listener that is removed isn't kept by its signal, which still aborts the others */
            const controller = new AbortController(), calls = [];
            const first = () => calls.push(1);

            sheet.addEventListener("x", first, { signal: controller.signal });
            sheet.addEventListener("x", () => calls.push(2), { signal: controller.signal });
            sheet.removeEventListener("x", first);
            sheet.dispatchEvent(new Event("x"));
            controller.abort();
            sheet.dispatchEvent(new Event("x"));
            check("a signal of two listeners", calls.join(), "2");

            /* What nidium draws */
            const dark = (node) => {
                const { left, top, width, height } = rectOf(node), ratio = screen.width / innerWidth;
                let sum = 0;

                for (let y = Math.round(top * ratio); y < (top + height) * ratio; y++) {
                    for (let x = Math.round(left * ratio); x < (left + width) * ratio; x++) {
                        sum += 255 - screen.data[(y * screen.width + x) * 4];
                    }
                }

                return Math.round(sum / 255);
            };
            const looks = async (style) => {
                sheet.innerHTML = `<div style="width: 200px; height: 40px"><span style="${style}">MMMM</span></div>`;
                await draw();

                return dark(sheet.firstChild);
            };
            const bare = await looks(""), lined = await looks("text-decoration: underline");

            check("a line that is transparent", `${lined > bare} ${await looks("text-decoration: underline transparent")}`, `true ${bare}`);
            check("a shadow that is transparent", await looks("text-shadow: 3px 3px 0 transparent"), bare);
            check("opacity: 0 on a text in a line", await looks("opacity: 0; text-decoration: underline; background: red"), 0);

            const half = await looks("opacity: 0.5");

            check("opacity: 0.5", Math.abs(half - bare / 2) < bare / 20, true);

            /* What is transparent has the mouse, what isn't visible doesn't */
            sheet.innerHTML = "<div id='a' style='opacity: 0; height: 40px'></div><div id='b' style='visibility: hidden; height: 40px'>b</div>";
            await draw();
            const under = ["a", "b"].map((id) => {
                viewport.fireEvent("mousemove", at(document.getElementById(id)));

                return document.getElementById(id).matches(":hover");
            });

            check("who has the mouse", under.join(), "true,false");

            /* An image sized and moved at once */
            sheet.innerHTML = "<div><img width='30' height='30'/></div><p></p>";
            await draw();
            const image = sheet.querySelector("img");

            image.width = image.height = 60;
            sheet.lastChild.append(sheet.firstChild);
            await draw();
            check("an image sized as it's moved", `${rectOf(image).width}`, "60");
            sheet.remove();
        }
        /* }}} */

        /* {{{ The mouse of the system (window.mouse()) : who gets it, and when */
        {
            const host = document.createElement("div"), frame = () => new Promise((done) => requestAnimationFrame(done));

            host.style.cssText = "position: fixed; left: 0; top: 0; width: 400px; height: 400px; background: #fff";
            document.body.append(host);

            const show = async (html) => {
                host.innerHTML = html;
                await draw();
                await draw();
            };
            /* What is said to be there, by an event that went all the way */
            const at = async (x, y) => {
                let id = "nothing";
                const listen = (e) => { id = e.target.id || "host"; };

                host.addEventListener("pointermove", listen);
                window.mouse("move", x, y);
                await frame();
                host.removeEventListener("pointermove", listen);

                return id;
            };

            await show("<div id='a' style='position: absolute; left: 0; top: 0; width: 20px; height: 20px; background: rgb(0, 0, 200)'></div>");

            const a = document.getElementById("a"), heard = [];

            host.addEventListener("pointermove", (e) => {
                heard.push(e.clientX);
                a.style.left = e.clientX + "px";
            });

            /* Before the callbacks of the frame that follows, and what it changes is in the picture of this frame */
            for (const x of [100, 140, 180]) {
                window.mouse("move", x, 10);
                await frame();
                check(`a move is heard by the next frame, ${x}`, heard.at(-1), x);
                document.getScreenData();
                check(`what follows the mouse is there at this frame, ${x}`, a.getBoundingClientRect().left, x);
            }

            /* All of them, in their order */
            heard.length = 0;
            [10, 20, 30].forEach((x) => window.mouse("move", x, 10));
            await frame();
            check("several moves in a frame", heard.join(), "10,20,30");

            /* A button that is held keeps the mouse, out of the window too */
            const drag = [];

            await show("<div id='d' style='width: 50px; height: 50px; background: rgb(0, 200, 0)'></div>");
            const d = document.getElementById("d");

            d.addEventListener("pointerdown", (e) => { d.setPointerCapture(e.pointerId); drag.push("down"); });
            d.addEventListener("pointermove", (e) => { if (e.buttons) drag.push(e.clientX); });
            d.addEventListener("pointerup", () => drag.push("up"));
            d.addEventListener("click", () => drag.push("click"));
            window.mouse("move", 20, 20);
            window.mouse("down", 20, 20);
            window.mouse("move", 200, 20);
            window.mouse("move", -30, 20);
            window.mouse("up", -30, 20);
            await frame();
            check("a drag out of the window, in one frame", drag.filter((what) => what !== "click").join(), "down,200,-30,up");

            await show(`<div id='turned' style='position: absolute; left: 100px; top: 100px; width: 100px; height: 20px; transform: rotate(90deg); background: red'></div>
                <div id='clip' style='position: absolute; left: 0; top: 200px; width: 50px; height: 50px; overflow: hidden'><div id='in' style='width: 200px; height: 200px'></div></div>
                <div id='open' style='position: absolute; left: 0; top: 270px; width: 20px; height: 20px'><div id='out' style='position: absolute; left: 60px; top: 0; width: 20px; height: 20px'></div></div>
                <div id='low' style='position: absolute; left: 200px; top: 200px; width: 50px; height: 50px'></div>
                <div id='none' style='position: absolute; left: 200px; top: 200px; width: 50px; height: 50px; pointer-events: none'></div>`);
            check("turned", await at(150, 70), "turned");
            check("where it was before it's turned", await at(105, 105), "host");
            check("in what clips", await at(40, 240), "in");
            check("clipped", await at(60, 240), "host");
            check("out of its parent", await at(70, 280), "out");
            check("under what has no mouse", await at(220, 220), "low");

            /* A long list that scrolls, whose rows are found without going through all of them */
            await show(`<div id='list' style='position: absolute; left: 0; top: 0; width: 200px; height: 200px; overflow: auto'>
                ${Array.from({ length: 500 }, (_, i) => `<div id='row${i}' style='height: 20px'></div>`).join("")}</div>`);
            check("a row", await at(50, 45), "row2");
            document.getElementById("list").scrollTop = 6000;
            await draw();
            check("a row, scrolled", await at(50, 45), "row302");
            document.getElementById("list").scrollTop = 0;
            await draw();
            check("a row, scrolled back", await at(50, 199), "row9");

            /* The canvas that has the mouse goes while it's told */
            await show("<div id='gone' style='width: 50px; height: 50px'></div>");
            document.getElementById("gone").addEventListener("pointermove", () => { host.innerHTML = "<div id='after' style='width: 50px; height: 50px'></div>"; });
            window.mouse("move", 10, 10);
            window.mouse("move", 11, 11);
            await frame();
            await draw();
            check("after an element that a move removes", await at(12, 12), "after");
            host.remove();
        }
        /* }}} */
    } catch (e) {
        console.log("  FAIL exception: " + e + "\n" + e.stack);
    }

    console.log(`INTERACT ${passed}/${checks}`);
    process.exit(0);
});
