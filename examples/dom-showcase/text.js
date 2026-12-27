/*
    Text editing : a rich text editor on a <textarea>, and plain fields.

    The field of the editor stays a plain one : its value, its selection, the keys, the
    clipboard and the input methods are the ones of any text field. What is rich is here : a
    number for each character (UTF-16 code unit) of the value says how it looks, and
    "textFormats" (of nidium, not of the web) gives the field the parts that have a look of
    their own.
*/
(function () {
    const { el, segments } = Showcase;
    const BOLD = 1, ITALIC = 2, UNDERLINE = 4, STRIKE = 8, HIGHLIGHT = 16, LARGE = 32;
    /* Two bits for the color : 0 is the one of the field */
    const COLOR = 64, COLORS = 3 * COLOR;
    const palette = [null, "#e0383e", "#0a7aff", "#28a745"];

    function build(root, tools) {
        /* {{{ What is shown */
        const editor = el("textarea", { id: "rich", rows: "9" });
        const markup = el("p", { id: "markup" });
        const log = el("p", { id: "log", text: "The events of the fields are listed here." });
        const count = el("span.note");
        const marksBar = el("div.segments");
        const buttons = [];

        const button = (label, title, action, test) => {
            const node = el("button", { type: "button", title }, [label]);

            node.addEventListener("mousedown", (event) => event.preventDefault());

            node.addEventListener("click", () => {
                action();
                editor.focus();
            });

            buttons.push({ node, test });

            return node;
        };

        const styled = (tag, text) => el(tag, null, [text]);

        for (const [label, title, bit] of [[styled("b", "B"), "Bold", BOLD], [styled("i", "I"), "Italic", ITALIC],
                                           [styled("u", "U"), "Underline", UNDERLINE], [styled("s", "S"), "Strike", STRIKE]]) {
            marksBar.appendChild(button(label, title, () => toggle(bit), (mask) => (mask & bit) !== 0));
        }

        const colorsBar = el("div.segments");

        for (let index = 1; index < palette.length; index++) {
            colorsBar.appendChild(button(el("span.swatch", { style: `background: ${palette[index]}` }), "Color",
                                         () => color(index), (mask) => (mask & COLORS) === index * COLOR));
        }

        const looksBar = el("div.segments", null, [
            button(el("span", { style: "background: #ffe066" }, ["H"]), "Highlight", () => toggle(HIGHLIGHT),
                   (mask) => (mask & HIGHLIGHT) !== 0),
            button(el("span", { style: "font-size: 15px" }, ["A"]), "Large", () => toggle(LARGE), (mask) => (mask & LARGE) !== 0)
        ]);

        const clear = el("button.btn", { type: "button" }, ["Clear Formatting"]);

        clear.addEventListener("mousedown", (event) => event.preventDefault());

        clear.addEventListener("click", () => {
            const all = editor.selectionStart === editor.selectionEnd;

            setMarks(all ? 0 : editor.selectionStart, all ? marks.length : editor.selectionEnd, () => 0);
            pending = null;
            show();
            editor.focus();
        });

        const name = el("input.field", { id: "name", placeholder: "Return submits", style: "width: 220px" });
        const secret = el("input.field", { id: "secret", type: "password", placeholder: "Password", style: "width: 220px" });
        const send = el("button.btn.primary", { type: "submit" }, ["Send"]);
        const form = el("form", null, [
            el("div.row", null, [el("span.name", null, ["Name"]), name]),
            el("div.row", null, [el("span.name", null, ["Password"]), secret]),
            el("div.row", null, [el("span.name.hint", null, ["Tab goes from a field to the next, Return sends."]), send])
        ]);

        tools.appendChild(count);

        /* The editor and its markup, then the fields : side by side in a wide window */
        root.appendChild(el("div.scroll", null, [el("div.columns", null, [
            el("div", null, [
                el("div.caption", null, ["Rich text ", el("span.hint", null, ["  select, then use the buttons or ⌘B, ⌘I, ⌘U"])]),
                el("div.group", { id: "rich-box" }, [
                    el("div", { id: "editor-tools" }, [marksBar, colorsBar, looksBar, el("span", { style: "flex: 1" }), clear]),
                    editor
                ]),
                el("div.caption", null, ["As markup"]),
                el("div.group", null, [markup])
            ]),
            el("div", null, [
                el("div.caption", null, ["Fields"]),
                el("div.group", null, [form]),
                el("div.caption", null, ["Events"]),
                el("div.group", null, [log])
            ])
        ])]));
        /* }}} */

        /* {{{ The model */
        /* How each character looks, and the value they are the ones of */
        let marks = [];
        let text = "";
        /* What the next characters typed at |at| get, chosen with the buttons while nothing is selected */
        let pending = null;

        function lookAt(offset) {
            if (pending !== null && pending.at === offset) {
                return pending.mask;
            }

            /* As what is before, or what follows at the start of a line */
            if (offset > 0 && text[offset - 1] !== "\n") {
                return marks[offset - 1];
            }

            return offset < marks.length && text[offset] !== "\n" ? marks[offset] : 0;
        }

        /* The value changed : finds what was replaced, and gives the new characters their look */
        function edited() {
            const value = editor.value;
            const caret = editor.selectionEnd;
            const before = text.length, after = value.length;
            let suffix = 0;

            /* What follows the caret wasn't touched by what was typed or deleted */
            if (editor.selectionStart === caret && after - caret <= before
                && value.slice(caret) === text.slice(before - (after - caret))) {
                suffix = after - caret;
            } else {
                while (suffix < before && suffix < after && text[before - 1 - suffix] === value[after - 1 - suffix]) {
                    suffix++;
                }
            }

            let prefix = 0;
            const most = Math.min(before, after) - suffix;

            while (prefix < most && text[prefix] === value[prefix]) {
                prefix++;
            }

            const removed = before - suffix - prefix, added = after - suffix - prefix;
            /* What replaces something looks like it (a text being composed is replaced as it changes) */
            const look = pending !== null && pending.at === prefix ? pending.mask
                : (removed > 0 ? marks[prefix] : lookAt(prefix));

            marks = marks.slice(0, prefix).concat(new Array(added).fill(look), marks.slice(before - suffix));
            text = value;
            pending = null;

            show();
        }

        function setMarks(start, end, change) {
            for (let i = start; i < end; i++) {
                marks[i] = change(marks[i]);
            }
        }

        /* What all the characters of the selection have, or what would be typed at the caret */
        function current() {
            const start = editor.selectionStart, end = editor.selectionEnd;

            if (start === end) {
                return lookAt(start);
            }

            let all = ~0, tint = marks[start] & COLORS;

            for (let i = start; i < end; i++) {
                all &= marks[i];

                if ((marks[i] & COLORS) !== tint) {
                    tint = 0;
                }
            }

            return (all & ~COLORS) | tint;
        }

        function change(update) {
            const start = editor.selectionStart, end = editor.selectionEnd;

            if (start === end) {
                pending = { at: start, mask: update(lookAt(start)) };
            } else {
                setMarks(start, end, update);
            }

            show();
        }

        function toggle(bit) {
            const on = (current() & bit) !== 0;

            change((mask) => (on ? mask & ~bit : mask | bit));
        }

        function color(index) {
            const same = (current() & COLORS) === index * COLOR;

            change((mask) => (mask & ~COLORS) | (same ? 0 : index * COLOR));
        }
        /* }}} */

        /* {{{ From the model to the field */
        function formatOf(mask, start, end) {
            const format = { start, end };

            if (mask & BOLD) format.bold = true;
            if (mask & ITALIC) format.italic = true;
            if (mask & UNDERLINE) format.underline = true;
            if (mask & STRIKE) format.strike = true;
            if (mask & HIGHLIGHT) format.background = "#ffe066";
            if (mask & LARGE) format.size = 22;
            if (mask & COLORS) format.color = palette[(mask & COLORS) / COLOR];

            return format;
        }

        const escape = (part) => part.replace(/&/g, "&amp;").replace(/</g, "&lt;");

        function tagged(mask, part) {
            let out = escape(part);

            if (mask & BOLD) out = `<b>${out}</b>`;
            if (mask & ITALIC) out = `<i>${out}</i>`;
            if (mask & UNDERLINE) out = `<u>${out}</u>`;
            if (mask & STRIKE) out = `<s>${out}</s>`;
            if (mask & HIGHLIGHT) out = `<mark>${out}</mark>`;

            const style = [mask & COLORS ? `color: ${palette[(mask & COLORS) / COLOR]}` : "", mask & LARGE ? "font-size: 22px" : ""]
                .filter(Boolean).join("; ");

            return style === "" ? out : `<span style="${style}">${out}</span>`;
        }

        const graphemes = new Intl.Segmenter(undefined, { granularity: "grapheme" });

        function show() {
            const formats = [];
            let html = "";

            for (let start = 0, i = 1; i <= text.length; i++) {
                if (i === text.length || marks[i] !== marks[start]) {
                    if (marks[start] !== 0) {
                        formats.push(formatOf(marks[start], start, i));
                    }

                    html += tagged(marks[start], text.slice(start, i));
                    start = i;
                }
            }

            editor.textFormats = formats;
            markup.textContent = html;
            count.textContent = `${[...graphemes.segment(text)].length} characters, ${formats.length} styled parts`;
            lights();
        }

        function lights() {
            const mask = editor.value === text ? current() : 0;

            for (const item of buttons) {
                item.node.classList.toggle("on", item.test(mask));
            }
        }
        /* }}} */

        /* {{{ Events */
        editor.addEventListener("input", edited);

        /* Where the caret is tells what the buttons show */
        for (const type of ["keyup", "mouseup", "focus"]) {
            editor.addEventListener(type, () => {
                if (pending !== null && (pending.at !== editor.selectionStart || editor.selectionStart !== editor.selectionEnd)) {
                    pending = null;
                }

                lights();
            });
        }

        editor.addEventListener("keydown", (event) => {
            const bit = { b: BOLD, i: ITALIC, u: UNDERLINE }[event.key.toLowerCase()];

            /* cmd on a mac, where ctrl+B moves the caret */
            if (bit !== undefined && event.metaKey && !event.altKey) {
                event.preventDefault();
                toggle(bit);
            }
        });

        const lines = [];

        function tell(line) {
            lines.push(line);

            while (lines.length > 6) {
                lines.shift();
            }

            log.textContent = lines.join("\n");
        }

        root.addEventListener("input", (event) => {
            tell(`input   ${event.target.id}  ${event.inputType}${event.data ? `  "${event.data}"` : ""}`);
        });

        for (const type of ["change", "compositionstart", "compositionend", "copy", "cut", "paste"]) {
            root.addEventListener(type, (event) => tell(`${type}  ${event.target.id}`));
        }

        form.addEventListener("submit", (event) => {
            event.preventDefault();
            tell(`submit  name "${name.value}", a password of ${secret.value.length} characters`);
        });
        /* }}} */

        /* {{{ Something to start with */
        editor.value = "Rich text in a text field\n"
                     + "Select some words, then use the buttons, or ⌘B, ⌘I and ⌘U.\n"
                     + "What you type looks like what is before it. Accents and emoji stay whole 👩‍🚀, a text that is "
                     + "composed is underlined, and the selection follows letters of any size.";
        text = editor.value;
        marks = new Array(text.length).fill(0);

        const mark = (words, mask) => {
            const start = text.indexOf(words);

            setMarks(start, start + words.length, (old) => old | mask);
        };

        mark("Rich text in a text field", BOLD | LARGE);
        mark("buttons", 2 * COLOR | BOLD);
        mark("⌘B", BOLD);
        mark("⌘I", ITALIC);
        mark("⌘U", UNDERLINE);
        mark("looks like", ITALIC | COLOR);
        mark("stay whole", HIGHLIGHT);
        mark("underlined", UNDERLINE);
        mark("any size", LARGE | 3 * COLOR);

        editor.setSelectionRange(text.length, text.length);
        show();
        /* }}} */

        this.focus = () => editor.focus();
    }

    Showcase.page({
        id: "text", title: "Text Editing", subtitle: "Fields, and a rich text editor", glyph: "A",
        color: "linear-gradient(#5ac8fa, #0a7aff)", build,
        shown() {
            this.focus();
        }
    });
})();
