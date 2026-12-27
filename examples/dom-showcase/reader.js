/*
    Long text : a document of a few hundred paragraphs in a box that scrolls, with a size of
    text that changes. Every size of the article is in "em" : zooming is one font-size, and
    the layout of all the paragraphs again.
*/
(function () {
    const { el, slider, segments, tween } = Showcase;
    const CHAPTERS = 48, SIZES = [9, 40], START = 15;

    /* {{{ The text */
    /* The same text at each run : a small generator of numbers */
    function generator(seed) {
        return () => {
            seed = (seed * 1664525 + 1013904223) >>> 0;

            return seed / 4294967296;
        };
    }

    const subjects = ["A paragraph", "The line breaker", "A glyph", "The layout", "Every box", "A run of text", "The caret",
                      "A font", "The window", "A frame", "The scroller", "An emoji", "The shaper", "A ligature", "The baseline"];
    const verbs = ["is measured before", "waits for", "follows", "never touches", "is drawn after", "knows the width of",
                   "is laid out again with", "shares its style with", "ends where it meets", "gives its height to",
                   "is cached until", "moves with", "is clipped by", "is the parent of", "comes back for"];
    const objects = ["the box that contains it", "the next frame", "its neighbours on the line", "the last word that fits",
                     "the text around it", "a column of other paragraphs", "the edge of the window", "what the wheel scrolled",
                     "the fonts of the system", "a change of size", "the letters of another script", "the paragraph before",
                     "the canvas it's drawn on", "a style it inherits", "the end of the document"];
    const endings = ["", "", "", ", which is all it needs", ", and nothing else moves", ", as it should", ", once per frame",
                     ", whatever the zoom", ", without asking twice", ", in a fraction of a millisecond"];
    const links = ["And so", "Still", "Then", "Meanwhile", "In short", "Of course", "Later", "Here"];
    const titles = ["Measure", "Lines", "Words", "Letters", "Boxes", "Frames", "Scrolling", "Fonts", "Fallbacks", "Carets",
                    "Selections", "Styles", "Spans", "Atoms", "Baselines", "Margins"];
    const worlds = [
        "Le texte est mis en forme par HarfBuzz : les accents, les ligatures et l’œil du « fi » sont à leur place.",
        "日本語のテキストも同じ段落に入ります。行は文字の間で折り返されます。",
        "النص العربي يُكتب من اليمين إلى اليسار، والحروف تتصل ببعضها.",
        "Ελληνικά, кириллица, עברית, हिन्दी and 한국어 share a line, each with a font that has its letters.",
        "Emoji stay whole: 👩‍🚀 🧑🏽‍💻 🏳️‍🌈 👨‍👩‍👧‍👦 🇫🇷 are one character each for the caret."
    ];

    function sentence(random, first) {
        const pick = (list) => list[Math.floor(random() * list.length)];
        let text = `${pick(subjects)} ${pick(verbs)} ${pick(objects)}${pick(endings)}.`;

        if (!first && random() < 0.3) {
            text = `${pick(links)}, ${text[0].toLowerCase()}${text.slice(1)}`;
        }

        return text;
    }

    function paragraph(random) {
        const count = 3 + Math.floor(random() * 5);
        const parts = [];

        for (let i = 0; i < count; i++) {
            parts.push(sentence(random, i === 0));
        }

        return parts.join(" ");
    }

    /* A paragraph with a few words that have a look of their own : spans in the same paragraph of Skia */
    function decorated(random) {
        const text = paragraph(random);
        const words = text.split(" ");
        const at = 2 + Math.floor(random() * Math.max(words.length - 8, 1));
        const tag = ["b", "i", "code", "a"][Math.floor(random() * 4)];
        const inside = el(tag, tag === "a" ? { href: "#" } : null, [words.slice(at, at + 3).join(" ")]);

        return el("p", null, [`${words.slice(0, at).join(" ")} `, inside, ` ${words.slice(at + 3).join(" ")}`]);
    }

    function write(article) {
        const random = generator(2026);
        let paragraphs = 0, words = 0;

        const add = (node) => {
            article.appendChild(node);
            words += node.textContent.split(/\s+/).length;
        };

        add(el("h1", null, ["A Long Walk Through a Paragraph"]));
        add(el("p.byline", null, [`${CHAPTERS} chapters, written by a random number generator`]));
        add(el("p.lede", null, ["This document only exists to be long. Scroll it with the wheel or the trackpad, and change "
                                + "the size of its text with the slider, ⌘+ and ⌘−: every paragraph is broken in lines again."]));

        for (let chapter = 1; chapter <= CHAPTERS; chapter++) {
            add(el("h2", null, [`${chapter}. ${titles[(chapter - 1) % titles.length]}${chapter > titles.length ? `, again` : ""}`]));

            const count = 5 + Math.floor(random() * 4);

            for (let i = 0; i < count; i++) {
                add(i % 3 === 1 ? decorated(random) : el("p", null, [paragraph(random)]));
                paragraphs++;
            }

            if (chapter % 4 === 1) {
                add(el("blockquote", null, [el("p", null, [sentence(random, true)])]));
            }

            if (chapter % 5 === 2) {
                add(el("p.world", null, [worlds[Math.floor(chapter / 5) % worlds.length]]));
                paragraphs++;
            }
        }

        add(el("p.byline", { style: "margin-top: 3em; text-align: center" }, ["The end."]));

        return { paragraphs, words };
    }
    /* }}} */

    function build(root, tools) {
        const article = el("div", { id: "article" });
        const reader = el("div", { id: "reader" }, [article]);
        const where = el("span.note", { style: "width: 36px; text-align: right" }, ["0%"]);
        const sizeNote = el("span.note", { style: "width: 40px" }, [`${START} px`]);
        let size = START, measure = 680, stop = null;

        const started = performance.now();
        const stats = write(article);
        const built = performance.now() - started;

        /*
            What is read stays where it is while the size changes : the paragraph at the top of the view, and how much of it
            is above. The text is looked for in a few steps (a paragraph far from the view isn't laid out until it's asked).
        */
        const top = () => reader.getBoundingClientRect().top + parseFloat(getComputedStyle(reader).paddingTop);

        function reading() {
            const parts = article.children, line = top();
            let low = 0, high = parts.length - 1;

            while (low < high) {
                const middle = (low + high) >> 1;

                if (parts[middle].getBoundingClientRect().bottom > line) {
                    high = middle;
                } else {
                    low = middle + 1;
                }
            }

            const box = parts[low].getBoundingClientRect();

            return { node: parts[low], above: (line - box.top) / box.height };
        }

        function apply(place = reading()) {
            article.style.fontSize = `${size}px`;
            /* The width of the column follows the size of its text : the lines keep their number of letters */
            article.style.maxWidth = `${Math.round(measure * size / START)}px`;
            sizeNote.textContent = `${Math.round(size)} px`;

            if (reader.scrollTop > 0) {
                const box = place.node.getBoundingClientRect();

                reader.scrollTop += box.top + place.above * box.height - top();
            }
        }

        const zoom = slider({ min: SIZES[0], max: SIZES[1], value: size, width: 150, change: (value) => {
            if (stop) {
                stop();
                stop = null;
            }

            size = value;
            apply();
        } });

        /* To a size, through the ones between : the text grows under the eyes */
        function zoomTo(target) {
            target = Math.min(Math.max(target, SIZES[0]), SIZES[1]);

            if (stop) {
                stop();
            }

            const from = size, place = reading();

            stop = tween(220, (t) => {
                size = from + (target - from) * t;
                zoom.set(size);
                apply(place);
            }, () => {
                stop = null;
            });
        }

        const smaller = el("button.btn", { type: "button", title: "Smaller" }, ["A"]);
        const bigger = el("button.btn", { type: "button", title: "Bigger", style: "font-size: 16px" }, ["A"]);

        smaller.style.fontSize = "10px";
        smaller.addEventListener("click", () => zoomTo(size / 1.25));
        bigger.addEventListener("click", () => zoomTo(size * 1.25));

        const face = segments({ items: ["Sans", "Serif", "Mono"], value: 0, change: (index) => {
            article.style.fontFamily = ["system-ui", "'New York', 'Iowan Old Style', Georgia, serif", "ui-monospace"][index];
        } });

        const column = segments({ items: ["Narrow", "Wide"], value: 0, change: (index) => {
            measure = index === 0 ? 680 : 1400;
            apply();
        } });

        const topButton = el("button.btn", { type: "button" }, ["Top"]);
        const endButton = el("button.btn", { type: "button" }, ["End"]);

        /* Scrolls there in a few frames */
        function glide(to) {
            const from = reader.scrollTop;

            tween(450, (t) => {
                reader.scrollTop = from + (to() - from) * t;
            });
        }

        topButton.addEventListener("click", () => glide(() => 0));
        endButton.addEventListener("click", () => glide(() => reader.scrollHeight - reader.clientHeight));

        reader.addEventListener("scroll", () => {
            const most = reader.scrollHeight - reader.clientHeight;

            where.textContent = `${most > 0 ? Math.round(100 * reader.scrollTop / most) : 0}%`;
        });

        window.addEventListener("keydown", (event) => {
            if (Showcase.current.id !== "reader" || !event.metaKey) {
                return;
            }

            if (event.key === "=" || event.key === "+") {
                zoomTo(size * 1.25);
                event.preventDefault();
            } else if (event.key === "-") {
                zoomTo(size / 1.25);
                event.preventDefault();
            } else if (event.key === "0") {
                zoomTo(START);
                event.preventDefault();
            }
        });

        for (const node of [face, column, smaller, zoom, bigger, sizeNote]) {
            tools.appendChild(node);
        }

        root.appendChild(reader);
        root.appendChild(el("div.footer", null, [
            el("span.hint", null, [`${stats.paragraphs} paragraphs, ${stats.words.toLocaleString("en")} words, `
                                   + `created in ${built.toFixed(0)} ms. ⌘+ and ⌘− change the size, ⌘0 puts it back.`]),
            where, topButton, endButton
        ]));

        apply();
    }

    Showcase.page({
        id: "reader", title: "Long Text", subtitle: "A document that scrolls, at any size", glyph: "¶",
        color: "linear-gradient(#ffb340, #ff9500)", build
    });
})();
