/*
    Many elements : a mosaic of thousands of <div>, each one a box of its own that the mouse
    paints, and a list of people that a search field filters.
*/
(function () {
    const { el, segments, loop, fitBar } = Showcase;
    const COUNTS = [1000, 4000, 10000], CELL = 14, PEOPLE = 1500;
    const palette = [];

    for (let i = 0; i < 36; i++) {
        palette.push(`hsl(${i * 10}, 85%, 60%)`);
    }

    const first = ["Ada", "Alan", "Grace", "Linus", "Margaret", "Dennis", "Barbara", "Ken", "Radia", "Edsger", "Hedy", "Claude",
                   "Katherine", "Donald", "Frances", "John", "Sophie", "Tim", "Anita", "Niklaus", "Joan", "Bjarne", "Lynn", "Guido"];
    const last = ["Lovelace", "Turing", "Hopper", "Torvalds", "Hamilton", "Ritchie", "Liskov", "Thompson", "Perlman", "Dijkstra",
                  "Lamarr", "Shannon", "Johnson", "Knuth", "Allen", "Backus", "Wilson", "Berners-Lee", "Borg", "Wirth", "Clarke",
                  "Stroustrup", "Conway", "van Rossum"];
    const teams = ["Design", "Engineering", "Research", "Support", "Sales", "Legal"];

    function build(root, tools) {
        const page = this;
        const note = el("span.note");

        /* {{{ The mosaic */
        const mosaic = el("div", { id: "mosaic" });
        const frame = el("div", { style: "flex: 1; min-height: 0; overflow-y: auto" }, [mosaic]);
        let cells = [], columns = 1;
        /* Rings that grow from where the mouse was pressed : { at, radius, hue } */
        let ripples = [];
        let hue = 0;

        function fill(count) {
            const started = performance.now();

            mosaic.textContent = "";
            cells = [];
            ripples = [];

            for (let i = 0; i < count; i++) {
                const cell = document.createElement("div");

                cell.style.background = "#e3e4e8";
                cells.push(cell);
                mosaic.appendChild(cell);
            }

            const created = performance.now() - started;

            /* Two frames later it's laid out and drawn */
            requestAnimationFrame(() => requestAnimationFrame(() => {
                columns = Math.max(Math.floor((mosaic.clientWidth - 24 + 2) / CELL), 1);
                note.textContent = `${count.toLocaleString("en")} elements: created in ${created.toFixed(0)} ms, `
                                 + `shown after ${(performance.now() - started).toFixed(0)} ms`;
                fitBar();
                ripples.push({ at: Math.floor(columns * 4.5), radius: 0, hue: 200 });
                page.start();
            }));
        }

        const indexOf = (target) => (target.parentNode === mosaic ? cells.indexOf(target) : -1);

        mosaic.addEventListener("mousemove", (event) => {
            if (event.target.parentNode === mosaic) {
                hue = (hue + 2) % 360;
                event.target.style.background = palette[Math.floor(hue / 10)];
            }
        });

        mosaic.addEventListener("mousedown", (event) => {
            const at = indexOf(event.target);

            if (at >= 0) {
                /* The window may have been resized since the cells were made */
                columns = Math.max(Math.floor((mosaic.clientWidth - 24 + 2) / CELL), 1);
                ripples.push({ at, radius: 0, hue });
                page.start();
            }
        });

        /* The cells a ring of this radius goes through */
        function ring(ripple, paint) {
            const cx = ripple.at % columns, cy = Math.floor(ripple.at / columns);
            const radius = ripple.radius;
            const rows = Math.ceil(cells.length / columns);
            let any = false;

            for (let y = Math.max(cy - radius, 0); y <= Math.min(cy + radius, rows - 1); y++) {
                /* On this row : what is in the disc of this radius and wasn't in the one before */
                const dy = y - cy;
                const outer = Math.floor(Math.sqrt(radius * radius - dy * dy));
                const inner = Math.abs(dy) > radius - 1 ? -1 : Math.floor(Math.sqrt((radius - 1) * (radius - 1) - dy * dy));

                for (let across = inner + 1; across <= outer; across++) {
                    for (const x of across === 0 ? [cx] : [cx - across, cx + across]) {
                        if (x >= 0 && x < columns && y * columns + x < cells.length) {
                            paint(cells[y * columns + x]);
                            any = true;
                        }
                    }
                }
            }

            return any || radius < 3;
        }

        loop(page, () => {
            if (ripples.length === 0) {
                /* At rest : no frame is asked */
                Showcase.pause(page);
                return;
            }

            ripples = ripples.filter((ripple) => {
                const color = palette[Math.floor(((ripple.hue + ripple.radius * 6) % 360) / 10)];

                ripple.radius++;

                return ring(ripple, (cell) => {
                    cell.style.background = color;
                }) && ripple.radius < 120;
            });
        });
        /* }}} */

        /* {{{ The list */
        const list = el("div", { id: "people", style: "flex: 1; min-height: 0; overflow-y: auto" });
        const search = el("input.field.search", { type: "search", placeholder: "Filter by name or team", style: "width: 220px" });
        const found = el("span.badge", null, [`${PEOPLE}`]);
        const people = [];

        for (let i = 0; i < PEOPLE; i++) {
            const name = `${first[(i * 7) % first.length]} ${last[(i * 11 + Math.floor(i / 24)) % last.length]}`;
            const team = teams[(i * 5 + Math.floor(i / 7)) % teams.length];
            const initials = name.split(" ").map((word) => word[0]).join("").slice(0, 2);
            const row = el("div.row", null, [
                el("span.avatar", { style: `background: hsl(${(i * 47) % 360}, 55%, 58%)` }, [initials]),
                el("div.who", null, [el("div", null, [name]),
                                     el("div.mail", null, [`${name.toLowerCase().replace(/[^a-z]+/g, ".")}@example.org`])]),
                el("span.badge", null, [team]),
                el("span.value", null, [`#${String(i + 1).padStart(4, "0")}`])
            ]);

            people.push({ row, key: `${name} ${team}`.toLowerCase(), shown: true });
            list.appendChild(row);
        }

        search.addEventListener("input", () => {
            const words = search.value.toLowerCase().split(/\s+/).filter(Boolean);
            let count = 0;

            for (const person of people) {
                const shown = words.every((word) => person.key.includes(word));

                if (shown !== person.shown) {
                    person.shown = shown;
                    person.row.style.display = shown ? "" : "none";
                }

                count += shown ? 1 : 0;
            }

            found.textContent = `${count}`;
            list.scrollTop = 0;
        });
        /* }}} */

        const amount = segments({ items: COUNTS.map((count) => count.toLocaleString("en")), value: 1,
                                  change: (index) => fill(COUNTS[index]) });

        tools.appendChild(note);
        tools.appendChild(amount);

        /* The mosaic and the list share the height of the window */
        root.appendChild(el("div.scroll.fill", null, [
            el("div.caption", null, ["A mosaic ", el("span.hint", null, ["  move the mouse to paint, press for a wave"])]),
            el("div.group.grow", { style: "overflow: hidden; min-height: 160px" }, [frame]),
            el("div.caption", { style: "display: flex; align-items: center; gap: 8px" },
               [el("span", { style: "flex: 1" }, [`A list of ${PEOPLE.toLocaleString("en")} people`]), found, search]),
            el("div.group.grow", { style: "overflow: hidden" }, [list])
        ]));

        fill(COUNTS[1]);
    }

    Showcase.page({
        id: "elements", title: "Many Elements", subtitle: "Thousands of boxes", glyph: "#",
        color: "linear-gradient(#63e6a2, #30d158)", build
    });
})();
