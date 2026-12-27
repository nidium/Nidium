/*
    Controls : the ones of a form, drawn as the ones of macOS. Buttons and text fields are the
    elements of HTML with a style ; the slider, the switch, the segmented control, the checkbox
    and the radio button are a few elements and their events (app.js).
*/
(function () {
    const { el, slider, toggle, segments, tween } = Showcase;

    /* Its controls are one group : on a phone it goes under the name, whole, when it doesn't fit beside it */
    function row(name, control, hint) {
        return el("div.row", null, [
            el("div.name", null, hint ? [name, el("div.hint", null, [hint])] : [name]),
            el("div.controls", null, [].concat(control))
        ]);
    }

    /* A checkbox or a radio button with its label : choice("check", "Label", on, change) */
    function choice(kind, label, on, change) {
        const box = el(`span.${kind}`, null, kind === "check" ? ["✓"] : [el("span.dot")]);
        const root = el("div.choice", { tabindex: "0" }, [box, label]);

        root.set = (value) => {
            on = value;
            box.classList.toggle("on", on);
        };

        const act = () => {
            if (kind === "radio" && on) {
                return;
            }

            root.set(!on);
            change(on);
        };

        root.addEventListener("click", act);

        root.addEventListener("keydown", (event) => {
            if (event.key === " ") {
                act();
                event.preventDefault();
            }
        });

        root.set(on);

        return root;
    }

    function build(root) {
        const said = el("span.value", null, ["Nothing yet"]);
        const say = (text) => {
            said.textContent = text;
        };

        /* {{{ Buttons */
        const push = (label, kind, action) => {
            const button = el(`button.btn${kind}`, { type: "button" }, [label]);

            button.addEventListener("click", action || (() => say(`${label} was clicked`)));

            return button;
        };

        const disabled = push("Disabled", "");

        disabled.disabled = true;

        const buttons = el("div.group", null, [
            row("Push buttons", [push("Cancel", ""), push("Save", ".primary")], "Return and the space bar click the one that has the focus"),
            row("Other looks", [push("?", ".round", () => say("Help was asked")), push("Delete…", ".danger"), disabled]),
            row("Last action", [said])
        ]);
        /* }}} */

        /* {{{ Choices */
        const wifi = el("span.value", null, ["On"]);
        const radios = ["Small", "Medium", "Large"].map((label, index) => choice("radio", label, index === 1, () => {
            radios.forEach((other, at) => other.set(at === index));
            say(`${label} was chosen`);
        }));

        const choices = el("div.group", null, [
            row("Switch", [wifi, toggle({ on: true, change: (on) => {
                wifi.textContent = on ? "On" : "Off";
            } })], "Slides when it's clicked"),
            row("Checkboxes", [choice("check", "Bold", true, (on) => say(`Bold is ${on ? "on" : "off"}`)),
                               choice("check", "Italic", false, (on) => say(`Italic is ${on ? "on" : "off"}`))]),
            row("Radio buttons", radios),
            row("Segmented control", [segments({ items: ["Day", "Week", "Month", "Year"], value: 1,
                                                 change: (index) => say(`Segment ${index + 1} was chosen`) })])
        ]);
        /* }}} */

        /* {{{ Values */
        const amount = el("span.value", null, ["40%"]);
        const bar = el("div");
        const progress = el("div.progress", { style: "width: 180px" }, [bar]);
        const number = el("span.value", { style: "width: 28px; text-align: right" }, ["3"]);
        let quantity = 3;

        const setAmount = (value) => {
            amount.textContent = `${Math.round(value)}%`;
            bar.style.width = `${value}%`;
        };

        const step = (by) => () => {
            quantity = Math.min(Math.max(quantity + by, 0), 99);
            number.textContent = `${quantity}`;
        };

        const run = push("Run", "", () => {
            const from = parseFloat(bar.style.width) || 0;

            tween(1200, (t) => setAmount(from + (100 - from) * t), () => say("The progress bar is full"));
        });

        const valuesGroup = el("div.group", null, [
            row("Slider", [amount, slider({ min: 0, max: 100, value: 40, width: 200, change: setAmount })],
                "Dragged with the mouse, moved with the arrows"),
            row("Progress bar", [run, progress]),
            row("Stepper", [number, el("div.segments", null, [push("−", "", step(-1)), push("+", "", step(1))])])
        ]);

        valuesGroup.querySelectorAll(".segments .btn").forEach((button) => {
            button.className = "";
        });

        setAmount(40);
        /* }}} */

        /* {{{ Text fields */
        const echo = el("span.value", null, [""]);
        const search = el("input.field.search", { type: "search", placeholder: "Search", style: "width: 200px" });

        search.addEventListener("input", () => {
            echo.textContent = search.value === "" ? "" : `Looking for "${search.value}"`;
        });

        const fields = el("div.group", null, [
            row("Text field", [el("input.field", { value: "Editable", style: "width: 200px" })]),
            row("Search field", [echo, search]),
            row("Secure field", [el("input.field", { type: "password", value: "secret", style: "width: 200px" })]),
            row("Disabled", [el("input.field", { value: "Can't be edited", disabled: "", style: "width: 200px; color: rgba(0, 0, 0, 0.3)" })]),
            el("div.pad", null, [el("textarea.field", { rows: "3", style: "display: block; width: 100%" },
                                    ["Several lines, in a field that scrolls its text when it has more than it shows.\nThe wheel moves it."])])
        ]);
        /* }}} */

        /* Two columns of groups in a wide window */
        root.appendChild(el("div.scroll", null, [el("div.columns", null, [
            el("div", null, [el("div.caption", null, ["Buttons"]), buttons, el("div.caption", null, ["Choices"]), choices]),
            el("div", null, [el("div.caption", null, ["Values"]), valuesGroup, el("div.caption", null, ["Text fields"]), fields])
        ])]));
    }

    Showcase.page({
        id: "controls", title: "Controls", subtitle: "What a form is made of", glyph: "⌘",
        color: "linear-gradient(#b0b4bb, #7c818a)", build
    });
})();
