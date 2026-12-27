/*
    The shell of the showcase : the pages register themselves, the sidebar lists them, and the
    one that is shown gets the title bar and its tools. Also what the pages share : small
    helpers to make elements, to animate, and the controls that aren't elements of HTML
    (slider, switch, segmented control).
*/
var Showcase = (function () {
    const pages = [];
    let current = null;
    /* What places a knob by its size : again once the sizes change (a layout of a phone, of a desktop) */
    const placed = [];

    /* {{{ Elements */
    /* el("div.card.big", { id: "x" }, [children or text]) */
    function el(spec, attributes, children) {
        const parts = spec.split(".");
        const node = document.createElement(parts[0] || "div");

        if (parts.length > 1) {
            node.className = parts.slice(1).join(" ");
        }

        if (attributes) {
            for (const name in attributes) {
                if (name === "style") {
                    node.style.cssText = attributes[name];
                } else if (name === "text") {
                    node.textContent = attributes[name];
                } else {
                    node.setAttribute(name, attributes[name]);
                }
            }
        }

        if (children !== undefined) {
            for (const child of [].concat(children)) {
                node.appendChild(typeof child == "string" ? document.createTextNode(child) : child);
            }
        }

        return node;
    }
    /* }}} */

    /* {{{ Animation */
    /* Calls step(0..1) at each frame for |duration| ms, for what isn't a style : returns a function that stops it */
    function tween(duration, step, done) {
        const animation = Animate.value(0, 1, { duration, ease: Animate.ease.outCubic }, step);

        animation.finished.then((whole) => {
            if (whole && done) {
                done();
            }
        });

        return () => animation.stop();
    }

    /* A loop that runs while its page is shown : loop(page, (now, dt) => ...) */
    function loop(page, step) {
        let last = 0;

        const frame = (now) => {
            if (current !== page || page.paused) {
                page.running = false;
                return;
            }

            step(now, last === 0 ? 16 : Math.min(now - last, 100));
            last = now;
            requestAnimationFrame(frame);
        };

        page.start = () => {
            page.paused = false;

            if (!page.running) {
                page.running = true;
                last = 0;
                requestAnimationFrame(frame);
            }
        };

        page.start();
    }

    /* Its loop stops after this frame, until start() */
    function pause(page) {
        page.paused = true;
    }

    /* Frames per second, averaged : meter() at each frame gives the number to show now and then */
    function meter() {
        let last = 0, sum = 0, count = 0, shown = 0;

        return (now) => {
            if (last !== 0) {
                sum += now - last;
                count++;
            }

            last = now;

            if (sum >= 500) {
                shown = Math.round(1000 * count / sum);
                sum = 0;
                count = 0;
            }

            return shown;
        };
    }
    /* }}} */

    /* {{{ Controls */
    /* A slider : slider({ min, max, value, width, change(value) }) gives its element, with a set(value) */
    function slider(options) {
        const fill = el("div.slider-fill");
        const knob = el("div.slider-knob");
        const root = el("div.slider", { tabindex: "0", style: `width: ${options.width || 160}px` },
                        [el("div.slider-track", null, [fill]), knob]);
        const span = options.max - options.min;
        let value = options.value;
        let drag = null;

        /* The knob is as big as the stylesheet says : 20 with a mouse, 28 on a touch screen */
        const size = () => knob.clientWidth || 20;
        const room = () => Math.max((root.clientWidth || options.width || 160) - size(), 1);

        function place() {
            const at = (value - options.min) / span * room();

            knob.style.left = `${at}px`;
            fill.style.width = `${at + size() / 2}px`;
        }

        function set(next, tell) {
            next = Math.min(Math.max(next, options.min), options.max);

            if (options.step) {
                next = Math.round(next / options.step) * options.step;
            }

            if (next !== value) {
                value = next;
                place();

                if (tell && options.change) {
                    options.change(value);
                }
            }
        }

        root.addEventListener("pointerdown", (event) => {
            let at = (value - options.min) / span * room();

            if (event.target !== knob) {
                /* The track and what fills it start where the slider does */
                at = event.offsetX - size() / 2;
                set(options.min + at / room() * span, true);
            }

            drag = { x: event.clientX, at };
            root.classList.add("pressed");
            event.preventDefault();
            root.focus();
        });

        document.addEventListener("pointermove", (event) => {
            if (drag !== null) {
                set(options.min + (drag.at + event.clientX - drag.x) / room() * span, true);
            }
        });

        document.addEventListener("pointerup", () => {
            drag = null;
            root.classList.remove("pressed");
        });

        root.addEventListener("keydown", (event) => {
            const step = options.step || span / 20;

            if (event.key === "ArrowLeft" || event.key === "ArrowDown") {
                set(value - step, true);
                event.preventDefault();
            } else if (event.key === "ArrowRight" || event.key === "ArrowUp") {
                set(value + step, true);
                event.preventDefault();
            }
        });

        root.set = (next) => set(next, false);
        root.place = place;
        Object.defineProperty(root, "value", { get: () => value });
        place();
        placed.push(place);

        return root;
    }

    /* A switch : toggle({ on, change(on) }) */
    function toggle(options) {
        const knob = el("div.switch-knob");
        const root = el("div.switch", { tabindex: "0" }, [knob]);
        let on = Boolean(options.on);

        /* The knob slides by a transition of the stylesheet, which knows its sizes */
        const show = () => root.classList.toggle("on", on);

        function flip() {
            on = !on;
            show();

            if (options.change) {
                options.change(on);
            }
        }

        root.addEventListener("click", flip);

        root.addEventListener("keydown", (event) => {
            if (event.key === " " || event.key === "Enter") {
                flip();
                event.preventDefault();
            }
        });

        Object.defineProperty(root, "on", { get: () => on });
        show();

        return root;
    }

    /* A segmented control : segments({ items: ["A", "B"], value: 0, change(index) }) */
    function segments(options) {
        const thumb = el("div.thumb");
        const root = el("div.segments", null, [thumb]);
        let value = options.value || 0, at = "";

        const buttons = options.items.map((item, index) => {
            const button = el("button", { type: "button" }, typeof item == "string" ? [item] : [item]);

            button.addEventListener("click", () => {
                if (index !== value) {
                    value = index;
                    show();

                    if (options.change) {
                        options.change(index);
                    }
                }
            });

            /* The field that is edited keeps the focus */
            button.addEventListener("mousedown", (event) => event.preventDefault());
            root.appendChild(button);

            return button;
        });

        function show() {
            buttons.forEach((button, index) => button.classList.toggle("on", index === value));
            place(true);
        }

        /* The thumb goes under the one that is chosen, by a spring; at once when the layout changes */
        function place(animated) {
            const button = buttons[value];

            if (!button || !button.offsetWidth) {
                thumb.style.opacity = "0";
                return;
            }

            const next = `${button.offsetLeft} ${button.offsetWidth} ${button.offsetHeight}`;

            if (next === at) {
                return;
            }

            const go = () => {
                thumb.style.left = `${button.offsetLeft}px`;
                thumb.style.width = `${button.offsetWidth}px`;
            };

            thumb.style.top = `${button.offsetTop}px`;
            thumb.style.height = `${button.offsetHeight}px`;
            thumb.style.opacity = "1";

            if (animated && at !== "") {
                Animate(Animate.spring({ stiffness: 420, damping: 34 }), go);
            } else {
                go();
            }

            at = next;
        }

        root.set = (index) => {
            value = index;
            show();
        };

        Object.defineProperty(root, "value", { get: () => value });
        show();
        placed.push(() => place(false));

        return root;
    }
    /* }}} */

    /* {{{ Pages */
    /* page({ id, title, subtitle, glyph, color, build(root, tools), shown(), hidden() }) */
    function page(definition) {
        pages.push(definition);
    }

    function show(id) {
        const next = pages.find((item) => item.id === id);

        if (!next || next === current) {
            return;
        }

        const previous = current;

        current = next;

        if (previous) {
            previous.root.classList.remove("shown");
            previous.tools.classList.remove("shown");
            previous.item.classList.remove("on");

            if (previous.hidden) {
                previous.hidden();
            }
        }

        if (!next.built) {
            next.built = true;
            next.build(next.root, next.tools);
        }

        next.root.classList.add("shown");
        next.tools.classList.add("shown");
        next.item.classList.add("on");
        document.getElementById("title").textContent = next.title;
        document.getElementById("subtitle").textContent = next.subtitle;

        if (next.start) {
            next.start();
        }

        if (next.shown) {
            next.shown();
        }

        fitBar();
    }

    /*
        The pages go under the title bar, which is as high as its tools need (they wrap in a narrow window) :
        its height is a variable of the stylesheet. A size is the one of the last layout, so it's read at the
        next frames.
    */
    let barHeight = 0, barChecks = 0;

    function fitBar() {
        const check = () => {
            const height = document.getElementById("bar").clientHeight + 1;

            if (height > 1 && height !== barHeight) {
                barHeight = height;
                document.documentElement.style.setProperty("--bar", `${height}px`);
            }

            /* The knobs of the sliders and switches, by their sizes once laid out */
            placed.forEach((place) => place());

            if (--barChecks > 0) {
                requestAnimationFrame(check);
            }
        };

        if (barChecks <= 0) {
            requestAnimationFrame(check);
        }

        barChecks = 4;
    }

    /*
        What the application costs, at the bottom of the sidebar : how many times a second the window is drawn,
        and how much of it. Nothing asks for a frame to know it (a requestAnimationFrame() would draw the fps
        it measures) : a timer reads the counters of nidium twice a second. An application at rest draws
        nothing, and says "idle". The frame that shows a new number is its own : it isn't counted.

        "Draw every frame" is for what a page costs when it's at rest : the window is then drawn at each
        refresh of the display, all of it, and the number is how fast this page can be drawn (never more than
        the display shows). The body, which is behind everything, goes from a color to another one nobody
        tells apart : what is over it has to be drawn again.
    */
    function perf() {
        const root = document.getElementById("perf");
        const rate = document.getElementById("rate"), share = document.getElementById("share");
        let last = document.getFrameStats(), lastTime = performance.now(), own = 0, shownRate = "idle", shownShare = "";
        let always = false, odd = false;

        function redraw() {
            if (!always) {
                document.body.style.backgroundColor = "";
                return;
            }

            odd = !odd;
            document.body.style.backgroundColor = odd ? "#f5f5f6" : "#f5f5f5";
            requestAnimationFrame(redraw);
        }

        document.getElementById("always").appendChild(toggle({ on: false, change: (on) => {
            always = on;
            root.classList.toggle("always", on);
            redraw();
        } }));

        setInterval(() => {
            const stats = document.getFrameStats(), now = performance.now();
            const drawn = stats.drawn - last.drawn - own;
            const pixels = stats.pixels - last.pixels;
            const all = window.innerWidth * window.innerHeight * (window.devicePixelRatio || 1) ** 2;
            const text = drawn <= 0 ? "idle" : `${Math.max(Math.round(drawn * 1000 / (now - lastTime)), 1)} fps`;
            const part = drawn <= 0 ? "" : `${Math.min(Math.max(Math.round(100 * pixels / ((drawn + own) * all)), 1), 100)}% of the window`;

            last = stats;
            lastTime = now;
            own = 0;

            if (text !== shownRate) {
                root.classList.toggle("busy", drawn > 0);
                rate.textContent = shownRate = text;
                own = 1;
            }

            if (part !== shownShare) {
                share.textContent = shownShare = part;
                own = 1;
            }
        }, 500);
    }

    /* The accent of the controls : a variable of the stylesheet, every rule that uses it follows */
    function accents(list) {
        const colors = [["Blue", "#0a7aff"], ["Purple", "#a550e7"], ["Pink", "#f74f9e"], ["Red", "#ff5257"],
                        ["Orange", "#f7821b"], ["Green", "#3fae3a"], ["Graphite", "#7d7d86"]];

        const dots = colors.map(([name, color], index) => {
            const dot = el("div", { tabindex: "0", title: name, style: `background: ${color}` });

            const choose = () => {
                dots.forEach((other) => other.classList.toggle("on", other === dot));
                document.documentElement.style.setProperty("--accent", color);
            };

            dot.addEventListener("click", choose);

            dot.addEventListener("keydown", (event) => {
                if (event.key === "Enter" || event.key === " ") {
                    choose();
                    event.preventDefault();
                }
            });

            dot.classList.toggle("on", index === 0);
            list.appendChild(dot);

            return dot;
        });
    }

    /* {{{ A phone : the list of the pages, and a page pushed over it */
    /*
        Held upright, a phone has the navigation of the applications of iOS : the list of the pages fills the
        screen, a page comes over it from the right, and goes back with the button of its bar or with a finger
        that pulls it from the left edge. Wider (a phone turned, a desktop), it's the sidebar and the page.
        Both are moved by a transform : what they have is drawn once, and nothing is laid out while they move.
    */
    const phone = window.matchMedia("(width < 700px)");
    let pushed = false, moving = null, sidebar = null, main = null;

    /* 0 : the page covers the list; 1 : it's out on the right, and the list is in its place */
    let place = 0;

    function slide(at) {
        const width = window.innerWidth;

        place = at;
        main.style.transform = `translateX(${at * width}px)`;
        /* The list goes a little to the left under the page, as in iOS */
        sidebar.style.transform = `translateX(${(at - 1) * width * 0.3}px)`;
    }

    /* Stopped where it is, for the finger that takes it */
    function hold() {
        if (moving) {
            const shown = /translateX\((-?[\d.]+)px/.exec(getComputedStyle(main).transform);

            moving.stop();
            moving = null;
            slide(shown ? Number(shown[1]) / Math.max(window.innerWidth, 1) : place);
        }
    }

    /* A spring that doesn't bounce : it takes over a page that is still moving without a jump */
    function move(to, done) {
        const animation = Animate(Animate.spring({ stiffness: 320, damping: 36 }), () => slide(to));

        moving = animation;

        animation.finished.then(() => {
            /* Another one took its place, or a finger did */
            if (moving === animation) {
                moving = null;

                if (done) {
                    done();
                }
            }
        });
    }

    /* The page that is shown again after it went back : its loop and what it does when shown */
    function resume(page) {
        if (page.start) {
            page.start();
        }

        if (page.shown) {
            page.shown();
        }
    }

    function open(id) {
        if (!phone.matches) {
            show(id);
            return;
        }

        const next = pages.find((item) => item.id === id);

        if (!next) {
            return;
        }

        if (next === current) {
            resume(next);
        } else {
            show(id);
        }

        pushed = true;
        document.documentElement.classList.add("pushed");
        move(0);
    }

    function back() {
        if (!phone.matches || !pushed) {
            return;
        }

        move(1, () => {
            pushed = false;
            document.documentElement.classList.remove("pushed");

            if (current) {
                pause(current);

                if (current.hidden) {
                    current.hidden();
                }
            }
        });
    }

    /* A finger from the left edge of a page pulls it, and lets it go back, or come again, when it's lifted */
    function edgeSwipe(edge) {
        let drag = null;

        edge.addEventListener("pointerdown", (event) => {
            if (!phone.matches || !pushed) {
                return;
            }

            hold();
            drag = { x: event.clientX, from: place, last: event.clientX, time: performance.now(), speed: 0 };
            event.preventDefault();
        });

        edge.addEventListener("pointermove", (event) => {
            if (drag === null) {
                return;
            }

            const now = performance.now();

            drag.speed = (event.clientX - drag.last) / Math.max(now - drag.time, 1);
            drag.last = event.clientX;
            drag.time = now;
            slide(Math.min(Math.max(drag.from + (event.clientX - drag.x) / window.innerWidth, 0), 1));
        });

        const release = () => {
            if (drag === null) {
                return;
            }

            const leave = place > 0.4 || drag.speed > 0.5;

            drag = null;

            if (leave) {
                back();
            } else {
                move(0);
            }
        };

        edge.addEventListener("pointerup", release);
        edge.addEventListener("pointercancel", release);
    }

    /* A chevron, drawn once : the one of a row of the list, and the one of the button that goes back */
    function chevron(color, width, height, line, left) {
        const scale = 3;
        const canvas = document.createElement("canvas");

        canvas.width = width * scale;
        canvas.height = height * scale;

        const ctx = canvas.getContext("2d");
        const inset = line;

        ctx.scale(scale, scale);
        ctx.strokeStyle = color;
        ctx.lineWidth = line;
        ctx.lineCap = "round";
        ctx.lineJoin = "round";
        ctx.beginPath();

        if (left) {
            ctx.moveTo(width - inset, inset);
            ctx.lineTo(inset, height / 2);
            ctx.lineTo(width - inset, height - inset);
        } else {
            ctx.moveTo(inset, inset);
            ctx.lineTo(width - inset, height / 2);
            ctx.lineTo(inset, height - inset);
        }

        ctx.stroke();

        return el("img.chevron", { src: canvas.toDataURL(), style: `width: ${width}px; height: ${height}px` });
    }

    /* The layout of a phone, or of a desktop : when the window is narrow, or wide again */
    function layout() {
        const on = phone.matches;
        const was = document.documentElement.classList.contains("phone");

        document.documentElement.classList.toggle("phone", on);

        if (on) {
            if (!was && !moving) {
                /* A page that was shown stays : a phone turned upright */
                pushed = current !== null;
                document.documentElement.classList.toggle("pushed", pushed);
            }

            if (!moving) {
                slide(pushed ? 0 : 1);
            }
        } else {
            hold();
            main.style.transform = "";
            sidebar.style.transform = "";
            document.documentElement.classList.remove("pushed");

            if (!current) {
                show(pages[0].id);
            } else if (!pushed) {
                resume(current);
            }

            pushed = false;
        }

        fitBar();
    }
    /* }}} */

    window.addEventListener("load", () => {
        const list = document.getElementById("pages");
        const content = document.getElementById("content");
        const tools = document.getElementById("tools");
        const backButton = document.getElementById("back");

        sidebar = document.getElementById("sidebar");
        main = document.getElementById("main");

        for (const item of pages) {
            item.root = el("div.page", { id: `page-${item.id}` });
            item.tools = el("div.tools");
            item.item = el("div.item", { tabindex: "0" }, [
                el("span.glyph", { style: `background: ${item.color}` }, [item.glyph]),
                el("span.cell", null, [el("span.label", null, [item.title]), chevron("rgba(60, 60, 67, 0.3)", 8, 14, 2, false)])
            ]);

            item.item.addEventListener("click", () => open(item.id));

            item.item.addEventListener("keydown", (event) => {
                if (event.key === "Enter" || event.key === " ") {
                    open(item.id);
                    event.preventDefault();
                }
            });

            list.appendChild(item.item);
            content.appendChild(item.root);
            tools.appendChild(item.tools);
        }

        backButton.appendChild(chevron("rgba(0, 0, 0, 0.85)", 11, 19, 2.4, true));
        backButton.addEventListener("click", back);

        backButton.addEventListener("keydown", (event) => {
            if (event.key === "Enter" || event.key === " ") {
                back();
                event.preventDefault();
            }
        });

        /* Where a finger pulls the page back : above the page, so that it doesn't scroll it */
        const edge = el("div", { id: "edge" });

        main.appendChild(edge);
        edgeSwipe(edge);

        /* cmd and a digit : a page; escape : back to the list, on a phone */
        window.addEventListener("keydown", (event) => {
            const index = Number(event.key) - 1;

            if (event.metaKey && index >= 0 && index < pages.length) {
                open(pages[index].id);
                event.preventDefault();
            } else if (event.key === "Escape") {
                back();
            }
        });

        /* Where the window has no title bar (<titlebar>hidden</titlebar> : macOS), the sidebar leaves room for its buttons */
        document.documentElement.classList.toggle("untitled", /mac/i.test(navigator.platform));
        accents(document.getElementById("accents"));
        perf();

        window.addEventListener("resize", () => {
            if (phone.matches && !moving) {
                slide(pushed ? 0 : 1);
            }

            fitBar();
        });

        phone.addEventListener("change", layout);
        layout();
    });
    /* }}} */

    return {
        el, tween, loop, pause, meter, slider, toggle, segments, page, show: open, back,
        get current() {
            return current;
        }
    };
})();
