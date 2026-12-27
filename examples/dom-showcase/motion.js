/*
    Animation, by who does the work. What only goes from a place to another, or never stops, is left to nidium : CSS
    (@keyframes, transitions, in showcase.css), Animate() with its springs, element.animate(). No script runs during
    their frames. What answers to the mouse at each frame (the field of dots, the dock) or changes the layout as it
    goes (the text between two columns) is a loop on requestAnimationFrame(), which only runs while its page is shown,
    and stops with the switch of the bar.
*/
(function () {
    const { el, slider, toggle, loop, meter } = Showcase;
    const TAU = Math.PI * 2;

    function build(root, tools) {
        const page = this;
        const fps = el("span.note", { style: "width: 52px; text-align: right" }, ["– fps"]);
        const countNote = el("span.note", { style: "width: 76px; text-align: right" }, [""]);
        let running = true;

        /* {{{ A field of springs : each dot is held to its place by a spring, the mouse pushes them, a click sends a wave */
        const STIFF = 90, DAMP = 9, PUSH = 5200, NEAR = 110, WAVE_SPEED = 520, WAVE_BAND = 38, WAVE_FAR = 760;
        const field = el("div.stage");
        const fieldCatcher = el("div.cover");
        const dots = [];
        const waves = [];
        const fieldSize = { width: 0, height: 0 };
        let wanted = 700, fieldPointer = null, lastWave = 0;

        /* The dots are a grid that fills the stage : as many as wanted, or nearly */
        function arrange() {
            const width = field.clientWidth || 700, height = field.clientHeight || 220;
            const columns = Math.max(Math.round(Math.sqrt(wanted * width / height)), 1);
            const rows = Math.max(Math.round(wanted / columns), 1);
            const count = columns * rows;
            const stepX = width / columns, stepY = height / rows;
            const base = Math.min(Math.max(Math.min(stepX, stepY) * 0.2, 2), 4);

            fieldSize.width = width;
            fieldSize.height = height;

            while (dots.length > count) {
                field.removeChild(dots.pop().node);
            }

            while (dots.length < count) {
                dots.push({ node: field.insertBefore(el("div.speck"), fieldCatcher), ox: 0, oy: 0, vx: 0, vy: 0 });
            }

            dots.forEach((dot, index) => {
                const column = index % columns, row = Math.floor(index / columns);

                dot.x = (column + 0.5) * stepX;
                dot.y = (row + 0.5) * stepY;
                dot.base = base;
                dot.place = dot.opacity = "";
                dot.node.style.width = dot.node.style.height = `${base * 2.7}px`;
                dot.node.style.background = `hsl(${Math.round(185 + 150 * column / Math.max(columns - 1, 1))}, 92%, 64%)`;
                show(dot);
            });

            countNote.textContent = `${count.toLocaleString("en-US")} dots`;
        }

        /* Only what changed is written : a dot at rest costs nothing */
        function show(dot) {
            const energy = Math.min(Math.hypot(dot.ox, dot.oy) / 36, 1);
            const opacity = (0.38 + 0.62 * energy).toFixed(2);
            /* Its box is as big as the dot gets : a transform moves it and makes it smaller, without the layout */
            const half = dot.base * 1.35;
            const place = `translate(${(dot.x + dot.ox - half).toFixed(1)}px, ${(dot.y + dot.oy - half).toFixed(1)}px) `
                        + `scale(${((1 + 1.7 * energy) / 2.7).toFixed(2)})`;
            const style = dot.node.style;

            if (place !== dot.place) {
                style.transform = dot.place = place;
            }

            if (opacity !== dot.opacity) {
                style.opacity = dot.opacity = opacity;
            }
        }

        const wave = (x, y, now) => waves.push({ x, y, start: now });

        fieldCatcher.addEventListener("mousemove", (event) => {
            fieldPointer = { x: event.offsetX, y: event.offsetY };
        });

        fieldCatcher.addEventListener("mouseleave", () => {
            fieldPointer = null;
        });

        fieldCatcher.addEventListener("mousedown", (event) => {
            wave(event.offsetX, event.offsetY, performance.now());
            lastWave = performance.now();
        });

        function springs(now, dt) {
            if (field.clientWidth !== fieldSize.width || field.clientHeight !== fieldSize.height) {
                arrange();
            }

            /* Nobody plays with it : a wave now and then */
            if (fieldPointer === null && now - lastWave > 2600) {
                lastWave = now;
                wave(fieldSize.width * (0.15 + 0.7 * Math.random()), fieldSize.height * (0.2 + 0.6 * Math.random()), now);
            }

            for (let i = waves.length - 1; i >= 0; i--) {
                waves[i].radius = (now - waves[i].start) / 1000 * WAVE_SPEED;
                waves[i].strength = 1 - waves[i].radius / WAVE_FAR;

                if (waves[i].strength <= 0) {
                    waves.splice(i, 1);
                }
            }

            const step = Math.min(dt, 34) / 1000;
            const pointer = fieldPointer;

            for (const dot of dots) {
                let fx = 0, fy = 0;
                const x = dot.x + dot.ox, y = dot.y + dot.oy;

                if (pointer !== null) {
                    const dx = x - pointer.x, dy = y - pointer.y;
                    const far = Math.hypot(dx, dy);

                    if (far < NEAR && far > 0.01) {
                        const force = PUSH * (1 - far / NEAR) * (1 - far / NEAR) / far;

                        fx += dx * force;
                        fy += dy * force;
                    }
                }

                for (const ring of waves) {
                    const dx = dot.x - ring.x, dy = dot.y - ring.y;
                    const far = Math.hypot(dx, dy);
                    const off = Math.abs(far - ring.radius);

                    if (off < WAVE_BAND && far > 0.01) {
                        const force = 3400 * ring.strength * (1 - off / WAVE_BAND) / far;

                        fx += dx * force;
                        fy += dy * force;
                    }
                }

                if (fx === 0 && fy === 0 && dot.ox === 0 && dot.oy === 0) {
                    continue;
                }

                dot.vx += (fx - STIFF * dot.ox - DAMP * dot.vx) * step;
                dot.vy += (fy - STIFF * dot.oy - DAMP * dot.vy) * step;
                dot.ox += dot.vx * step;
                dot.oy += dot.vy * step;

                if (fx === 0 && fy === 0 && Math.abs(dot.ox) + Math.abs(dot.oy) < 0.05 && Math.abs(dot.vx) + Math.abs(dot.vy) < 1.5) {
                    /* Home */
                    dot.ox = dot.oy = dot.vx = dot.vy = 0;
                }

                show(dot);
            }
        }

        field.appendChild(el("div.stage-hint", null, ["Move the mouse through it, click for a wave"]));
        field.appendChild(fieldCatcher);
        /* }}} */

        /* {{{ Tiles that grow under the mouse, on a glass that blurs what moves behind it */
        /*
            The size of a tile only depends on how far the mouse is from where the tile is at rest : not from
            where it is now, which the sizes change (the tiles would chase the mouse). What a tile gets is a
            raised cosine as wide as five tiles : whatever the place of the mouse, these add up to the same
            total, so the row keeps its width and its ends stay where they are while the mouse is inside.
        */
        const SMALL = 44, BIG = 86, GAP = 6, PITCH = SMALL + GAP, REACH = PITCH * 2.5;
        const apps = [["🧭", "Compass", "#5ac8fa", "#0a7aff"], ["✉️", "Mail", "#64d2ff", "#0a84ff"], ["🎵", "Music", "#ff6482", "#ff2d55"],
                      ["📷", "Camera", "#d0d3d9", "#8e8e93"], ["🗓", "Calendar", "#ffffff", "#e5e5ea"], ["📝", "Notes", "#ffe14d", "#ffcc00"],
                      ["🗺", "Maps", "#63e6a2", "#30d158"], ["⚙️", "Settings", "#b9bdc5", "#6d7078"], ["🎨", "Colors", "#da8fff", "#bf5af2"],
                      ["🚀", "Launch", "#ffb340", "#ff9500"]];
        const system = navigator.platform;
        const emoji = /mac|darwin|iphone|ipad/i.test(system) ? "Apple Color Emoji"
            : /win/i.test(system) ? "Segoe UI Emoji" : "Noto Color Emoji";

        /* A tile is a canvas painted once, at the size of the biggest : growing stretches it, nothing in it is laid out again */
        function picture(glyph, from, to) {
            const SIZE = 192;
            const canvas = document.createElement("canvas");

            canvas.width = canvas.height = SIZE;

            const ctx = canvas.getContext("2d");
            const fill = ctx.createLinearGradient(0, 0, 0, SIZE);

            /* The corners of .tile : what a canvas has painted isn't clipped by its border-radius */
            ctx.beginPath();
            ctx.roundRect(0, 0, SIZE, SIZE, SIZE * 0.225);
            ctx.clip();

            fill.addColorStop(0, from);
            fill.addColorStop(1, to);
            ctx.fillStyle = fill;
            ctx.fillRect(0, 0, SIZE, SIZE);

            const shine = ctx.createLinearGradient(0, 0, 0, SIZE * 0.5);

            shine.addColorStop(0, "rgba(255, 255, 255, 0.28)");
            shine.addColorStop(1, "rgba(255, 255, 255, 0)");
            ctx.fillStyle = shine;
            ctx.fillRect(0, 0, SIZE, SIZE * 0.5);

            ctx.font = `${Math.round(SIZE * 0.58)}px "${emoji}"`;
            ctx.textAlign = "center";
            ctx.textBaseline = "middle";
            ctx.fillStyle = "white";
            ctx.fillText(glyph, SIZE / 2, SIZE / 2);

            return canvas;
        }

        const dock = el("div", { id: "dock" });
        const dockCatcher = el("div.cover");
        const dockName = el("span", null, [""]);
        const dockLabel = el("div", { id: "dock-label" }, [dockName]);
        /* What the glass is over never stops : @keyframes, each in its own time */
        const blobs = [["#ffd86b", 190, 13], ["#ff7ac6", 230, 17], ["#7af0ff", 170, 11]].map(([color, size, time], index) =>
            el("div.blob", { style: `width: ${size}px; height: ${size}px; --time: ${time}s; animation-delay: ${-index * 5}s; `
                                  + `background: radial-gradient(circle, ${color}, rgba(255, 255, 255, 0) 68%)` }));
        const dockStage = el("div", { id: "dock-stage" }, blobs.concat([dock, dockLabel, dockCatcher]));
        const tiles = apps.map(([glyph, name, from, to]) => {
            const node = picture(glyph, from, to);

            node.className = "tile";
            node.style.cssText = `width: ${SMALL}px; height: ${SMALL}px`;

            dock.appendChild(node);

            return { node, name, size: SMALL, shown: "" };
        });
        let dockPointer = null, amount = 0, named = null;

        dockCatcher.addEventListener("mousemove", (event) => {
            dockPointer = { x: event.offsetX, y: event.offsetY };
        });

        dockCatcher.addEventListener("mouseleave", () => {
            dockPointer = null;
        });

        function magnify(now, dt) {
            const width = dockStage.clientWidth || 700, height = dockStage.clientHeight || 170;
            /* How much they grow : all the way once the mouse is at the height of the tiles, eased when it comes or goes */
            const reach = dockPointer === null ? 0 : Math.min(Math.max((dockPointer.y - (height - 150)) / 40, 0), 1);

            amount += (reach - amount) * (1 - Math.exp(-dt / 70));

            if (Math.abs(reach - amount) < 0.002) {
                amount = reach;
            }

            const first = width / 2 - (tiles.length - 1) / 2 * PITCH;
            let biggest = null, left = 0;

            tiles.forEach((tile, index) => {
                const far = dockPointer === null ? REACH : Math.abs(dockPointer.x - (first + index * PITCH));
                const near = far >= REACH ? 0 : 0.5 + 0.5 * Math.cos(far / REACH * Math.PI);

                tile.size = SMALL + (BIG - SMALL) * amount * near;

                if (biggest === null || tile.size > biggest.size) {
                    biggest = tile;
                }

                const size = tile.size.toFixed(2);

                if (size !== tile.shown) {
                    tile.shown = size;
                    tile.node.style.width = tile.node.style.height = `${size}px`;
                }
            });

            /* The name of the one under the mouse, over it : where it is comes from the sizes, the row is in the middle */
            const total = tiles.reduce((sum, tile) => sum + tile.size, 0) + GAP * (tiles.length - 1);
            const name = amount > 0.5 && biggest.size > SMALL + (BIG - SMALL) * 0.6 ? biggest.name : null;

            if (name !== named) {
                named = name;
                dockLabel.style.display = name === null ? "none" : "block";

                if (name !== null) {
                    dockName.textContent = name;
                }
            }

            if (name !== null) {
                left = (width - total) / 2;

                for (const tile of tiles) {
                    if (tile === biggest) {
                        break;
                    }

                    left += tile.size + GAP;
                }

                dockLabel.style.left = `${Math.round(left + biggest.size / 2 - 60)}px`;
                dockLabel.style.bottom = `${Math.round(16 + 8 + biggest.size + 10)}px`;
            }
        }
        /* }}} */

        /* {{{ Cards that go to their place : Animate() gives each one a spring, which takes it from wherever it is */
        const CARD_W = 58, CARD_H = 40, CARD_GAP = 10, CARDS = 24;
        const deck = el("div", { id: "deck" });
        const cards = [];
        let order = [], piled = false, deckWidth = 0, deckHeight = 0;

        for (let i = 0; i < CARDS; i++) {
            const hue = Math.round(i / CARDS * 330);
            const node = el("div.card", { style: `background: linear-gradient(160deg, hsl(${hue}, 88%, 66%), hsl(${(hue + 28) % 360}, 84%, 52%))` },
                            [String(i + 1)]);

            cards.push({ node, number: i, hue: (hue + 200) % 360 });
            order.push(i);
            deck.appendChild(node);
        }

        const pull = Animate.spring({ stiffness: 210, damping: 21 });

        /*
            Where each card goes, in the order asked : a card starts a little after the one before it. A window that is
            resized has no wave of cards (|animated| is false) : they follow.
        */
        function deal(animated = true) {
            const width = deck.clientWidth || 700;
            const columns = Math.max(Math.floor((width - 24 + CARD_GAP) / (CARD_W + CARD_GAP)), 1);
            const rows = piled ? 2 : Math.ceil(CARDS / columns);
            const left = (width - (columns * (CARD_W + CARD_GAP) - CARD_GAP)) / 2;
            const height = 24 + rows * (CARD_H + CARD_GAP) - CARD_GAP;

            deckWidth = width;

            if (height !== deckHeight) {
                deckHeight = height;
                deck.style.height = `${height}px`;
            }

            order.forEach((index, place) => {
                let x, y, turn = 0;

                if (piled) {
                    turn = ((place * 37) % 17) - 8;
                    x = Math.round(width / 2 - CARD_W / 2 + (place - CARDS / 2) * 5);
                    y = Math.round(12 + (rows * (CARD_H + CARD_GAP) - CARD_GAP - CARD_H) / 2 + Math.sin(place * 1.9) * 7);
                } else {
                    x = Math.round(left + (place % columns) * (CARD_W + CARD_GAP));
                    y = 12 + Math.floor(place / columns) * (CARD_H + CARD_GAP);
                }

                const go = () => {
                    cards[index].node.style.transform = `translate(${x}px, ${y}px) rotate(${turn}deg)`;
                };

                if (animated) {
                    Animate({ ease: pull, delay: place * 14 }, go);
                } else {
                    go();
                }
            });

            /* The last one of the order is the one above the others */
            if (piled) {
                order.forEach((index) => deck.appendChild(cards[index].node));
            }
        }

        const sorted = (by) => () => {
            piled = false;
            order = cards.map((card) => card.number).sort((a, b) => by(cards[a]) - by(cards[b]));
            deal();
        };

        const button = (label, action) => {
            const node = el("button.btn", { type: "button" }, [label]);

            node.addEventListener("click", action);

            return node;
        };

        const deckTools = el("div", { style: "display: flex; flex-wrap: wrap; gap: 8px; margin-left: auto" }, [
            button("Shuffle", () => {
                piled = false;

                for (let i = order.length - 1; i > 0; i--) {
                    const other = Math.floor(Math.random() * (i + 1));

                    [order[i], order[other]] = [order[other], order[i]];
                }

                deal();
            }),
            button("By number", sorted((card) => card.number)),
            button("By color", sorted((card) => card.hue)),
            button("Pile", () => {
                piled = !piled;
                deal();
            })
        ]);
        /* }}} */

        /* {{{ The easings, side by side : the same way, the same time, but for the springs, which take the one they need */
        const lanes = [
            ["linear", Animate.ease.linear], ["inOut", Animate.ease.inOut], ["outCubic", Animate.ease.outCubic],
            ["outBack", Animate.ease.outBack], ["outBounce", Animate.ease.outBounce],
            ["spring()", Animate.spring({ stiffness: 170, damping: 16 }), true], ["soft spring", Animate.spring({ stiffness: 60, damping: 12 }), true]
        ].map(([name, ease, free]) => {
            const runner = el("div.runner");
            const way = el("div.way", null, [runner]);

            return { ease, free, runner, way, node: el("div.lane", null, [el("span.label", null, [name]), way]) };
        });
        let far = false;

        function race() {
            far = !far;

            for (const { ease, free, runner, way } of lanes) {
                Animate(free ? { ease } : { duration: 900, ease }, () => {
                    runner.style.transform = far ? `translateX(${way.clientWidth - 18}px) rotate(180deg)` : "translateX(0px) rotate(0deg)";
                });
            }
        }

        const raceBox = el("div.lanes", null, lanes.map((lane) => lane.node));

        raceBox.addEventListener("click", race);
        /* }}} */

        /* {{{ element.animate() : a sequence made of keyframes, that can be paused, reversed, or gone through by hand */
        const LONG = 2400;
        const ball = el("div.ball");
        const scene = el("div.scene", null, [el("div.floor"), ball]);
        let film = null, filmed = 0, told = null;

        function shoot() {
            const at = film ? film.currentTime : 0;
            const across = Math.max(scene.clientWidth - 112, 100);
            const hop = (x, y, turn, squash = "") => `translate(${Math.round(across * x)}px, ${y}px) rotate(${turn}deg) ${squash}`;

            filmed = scene.clientWidth;

            if (film) {
                film.cancel();
            }

            film = ball.animate([
                { transform: hop(0, 0, 0), easing: "ease-out" },
                { transform: hop(0.17, -66, 120), easing: "ease-in" },
                { transform: hop(0.34, 0, 240, "scale(1.05, 0.9)"), easing: "ease-out" },
                { transform: hop(0.48, -42, 340), easing: "ease-in" },
                { transform: hop(0.62, 0, 440), easing: "ease-out" },
                { transform: hop(0.71, -20, 510), easing: "ease-in" },
                { transform: hop(0.8, 0, 580), easing: "ease-out" },
                { transform: hop(1, 0, 720) }
            ], { duration: LONG, fill: "both" });
            film.pause();
            film.currentTime = at;

            film.onfinish = () => {
                playButton.textContent = "Play";
                follow(false);
            };
        }

        /* The slider goes along while it plays */
        function follow(on) {
            clearInterval(told);
            told = on ? setInterval(() => scrub.set(film.currentTime), 50) : null;
            scrub.set(film.currentTime);
        }

        const scrub = slider({ min: 0, max: LONG, value: 0, width: 220, change: (value) => {
            film.pause();
            film.currentTime = value;
            playButton.textContent = "Play";
            clearInterval(told);
        } });
        const playButton = button("Play", () => {
            if (film.playState === "running") {
                film.pause();
                playButton.textContent = "Play";
                follow(false);
            } else {
                film.playbackRate = Math.abs(film.playbackRate);
                film.play();
                playButton.textContent = "Pause";
                follow(true);
            }
        });
        const reverseButton = button("Reverse", () => {
            film.reverse();
            playButton.textContent = "Pause";
            follow(true);
        });

        playButton.style.width = "64px";
        /* }}} */

        /* {{{ Two columns of text and what is between them, which moves : both are broken in lines again at each frame */
        const words = "A paragraph is laid out when its width changes, and only then. Here it changes at each frame: the two "
                    + "columns share the width of their box, what one gets the other loses, and every line of both is broken "
                    + "again, sixty times a second or more. Take the bar between them with the mouse to do it by hand.";
        const columnLeft = el("p.column", null, [words]);
        const columnRight = el("p.column", { style: "flex: 1; min-width: 0" }, [
            el("b", null, ["Shaped by HarfBuzz, "]), "broken in lines by the paragraphs of Skia: ",
            el("i", null, ["accents, ligatures, emoji 🧑‍🚀 and words of any size "]), "find their line again without the page noticing. ",
            el("span", { style: "color: var(--accent)" }, ["What is under the box doesn't move: "]), "its height is fixed."
        ]);
        const handle = el("div", { id: "split-handle" }, [el("div")]);
        const split = el("div", { id: "split" }, [columnLeft, handle, columnRight]);
        const splitNote = el("span.hint", null, [""]);
        /* What the two columns share : the box without its paddings nor the bar */
        const room = () => Math.max(split.clientWidth - 72, 100);
        let share = 0.5, held = null, letGo = 0, shownShare = "", splitStart = 0;

        handle.addEventListener("pointerdown", (event) => {
            held = { x: event.clientX, share };
            handle.classList.add("held");
            event.preventDefault();
        });

        document.addEventListener("pointermove", (event) => {
            if (held !== null) {
                share = Math.min(Math.max(held.share + (event.clientX - held.x) / room(), 0.18), 0.82);
            }
        });

        document.addEventListener("pointerup", () => {
            if (held !== null) {
                held = null;
                letGo = performance.now();
                handle.classList.remove("held");
            }
        });

        function wrap(now) {
            /* By itself, until somebody takes it, and again a while after it's let go, from where it was left */
            if (held === null && now - letGo > 2500) {
                if (splitStart === 0) {
                    splitStart = now - Math.asin(Math.min(Math.max((share - 0.5) / 0.3, -1), 1)) / 0.9 * 1000;
                }

                share = 0.5 + 0.3 * Math.sin((now - splitStart) / 1000 * 0.9);
            } else {
                splitStart = 0;
            }

            const width = Math.round(room() * share);
            const text = `${width}px`;

            if (text !== shownShare) {
                shownShare = text;
                columnLeft.style.width = text;
                splitNote.textContent = `  ${width} px and ${room() - width} px`;
            }
        }
        /* }}} */

        /* {{{ Small things that never stop : their @keyframes are in the stylesheet, only the clock is told the time */
        const bars = el("div.bars", null, Array.from({ length: 28 }, (_, i) =>
            el("div", { style: `--time: ${(0.42 + (i * 7 % 11) * 0.035).toFixed(3)}s; --late: ${(-(i * 5 % 13) * 0.11).toFixed(2)}s` })));
        const spinner = el("div.spinner", null, Array.from({ length: 10 }, (_, i) => {
            const angle = i / 10 * TAU;

            return el("div", { style: `left: ${(13 + Math.sin(angle) * 12).toFixed(1)}px; top: ${(13 - Math.cos(angle) * 12).toFixed(1)}px; `
                                    + `opacity: ${Math.max((i + 1) / 10, 0.12)}` });
        }));
        /* Rings that leave the same point one after the other */
        const ripple = el("div.ripple", null, [el("div"), el("div"), el("div"), el("span")]);
        /* Somebody is typing */
        const bubble = el("div.typing", null, [el("div"), el("div"), el("div")]);
        const hue = el("div.hue");
        const clock = el("div", { style: "font: 300 34px system-ui; letter-spacing: -0.5px; width: 150px" }, ["00:00.0"]);
        const track = el("div.progress", { style: "flex: 1" }, [el("div.sweep")]);
        let shownClock = "", start = 0;

        function tick(now) {
            if (start === 0) {
                start = now;
            }

            const tenths = Math.floor((now - start) / 100), seconds = Math.floor(tenths / 10);
            const text = `${String(Math.floor(seconds / 60)).padStart(2, "0")}:${String(seconds % 60).padStart(2, "0")}.${tenths % 10}`;

            if (text !== shownClock) {
                shownClock = text;
                clock.textContent = text;
            }
        }
        /* }}} */

        const count = slider({ min: 200, max: 4000, value: wanted, step: 100, width: 130, change: (value) => {
            wanted = value;
            arrange();
        } });
        const frames = meter();

        tools.appendChild(countNote);
        tools.appendChild(count);
        tools.appendChild(toggle({ on: true, change: (on) => {
            running = on;

            if (on) {
                page.start();
            } else {
                fps.textContent = "paused";
            }
        } }));
        tools.appendChild(fps);

        root.appendChild(el("div.scroll", null, [
            el("div.caption", null, ["Springs ", el("span.hint", null, ["  each dot is a <div> held to its place: the ones at rest aren't touched"])]),
            el("div.group", { style: "overflow: hidden" }, [field]),
            el("div.caption", null, ["Sizes that change, on glass ",
                                     el("span.hint", null, ["  the row is laid out again as the tiles grow, and blurs what goes behind it"])]),
            el("div.group", { style: "overflow: hidden" }, [dockStage]),
            el("div.caption", { style: "display: flex; align-items: center; gap: 8px" }, [
                el("span", null, ["Places ", el("span.hint", null, ["  Animate() and a spring take each card to its slot"])]), deckTools
            ]),
            el("div.group", { style: "overflow: hidden" }, [deck]),
            el("div.caption", { style: "display: flex; align-items: center; gap: 8px" }, [
                el("span", { style: "flex: 1" }, ["Easings ", el("span.hint", null, ["  Animate(), and no script during the frames"])]), button("Go", race)
            ]),
            el("div.group", null, [raceBox]),
            el("div.caption", null, ["A sequence ", el("span.hint", null, ["  element.animate(): played, reversed, or dragged with the slider"])]),
            el("div.group", { style: "overflow: hidden" }, [scene, el("div.row", null, [playButton, reverseButton, scrub])]),
            el("div.caption", null, ["Text that finds its lines again ", splitNote]),
            el("div.group", { style: "overflow: hidden" }, [split]),
            el("div.caption", null, ["What never stops ", el("span.hint", null, ["  @keyframes: they cost nothing once scrolled out of view"])]),
            el("div.group", null, [
                el("div.meters", null, [bars, spinner, ripple, bubble, hue, clock]),
                el("div.row", null, [el("span", null, ["A bar, by its transform"]), track])
            ])
        ]));

        arrange();

        let shownFps = -1;

        loop(page, (now, dt) => {
            if (!running) {
                /* Nothing asks for a frame anymore */
                Showcase.pause(page);
                return;
            }

            springs(now, dt);
            magnify(now, dt);
            wrap(now);
            tick(now);

            /* What is placed by the width of the page : again when it changes */
            if (deck.clientWidth !== deckWidth && deck.clientWidth > 0) {
                deal(deckWidth === 0);
            }

            if (scene.clientWidth !== filmed && scene.clientWidth > 0) {
                shoot();
            }

            const rate = frames(now);

            if (rate !== shownFps && rate > 0) {
                shownFps = rate;
                fps.textContent = `${rate} fps`;
            }
        });

        /* The page is left : nothing goes on for a slider nobody sees */
        this.rest = () => {
            if (film && film.playState === "running") {
                film.pause();
                playButton.textContent = "Play";
                follow(false);
            }
        };
        this.placed = () => count.place();
    }

    Showcase.page({
        id: "motion", title: "Animation", subtitle: "CSS, springs, and what follows the mouse", glyph: "≈",
        color: "linear-gradient(#da8fff, #bf5af2)", build,
        shown() {
            requestAnimationFrame(() => this.placed());
        },
        hidden() {
            this.rest();
        }
    });
})();
