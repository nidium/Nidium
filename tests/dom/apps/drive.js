/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Drives a todo application through the DOM only, like a user and a testing
    library would : the same stages for every framework. Prints one line :

        TARGET <name> <passed>/<total> [FAILED <stage>: <reason>]
*/

const STAGES = ["load", "render", "attributes", "click", "list", "input", "keys", "unmount"];

function report(name, passed, failure) {
    let line = `TARGET ${name} ${passed}/${STAGES.length}`;

    if (failure) {
        line += ` FAILED ${STAGES[passed]}: ${failure}`;
    }

    console.log(line);
}

function describe(value) {
    if (value !== null && typeof value == "object" && typeof value.nodeType == "number") {
        return `<${value.nodeName.toLowerCase()}${value.className ? "." + value.className : ""}>`
             + (value.textContent === null ? "" : JSON.stringify(value.textContent));
    }

    return JSON.stringify(value);
}

function expect(what, got, expected) {
    if (got !== expected) {
        throw new Error(`${what}: got ${describe(got)}, expected ${describe(expected)}`);
    }
}

/* Lets the framework flush what it scheduled (microtasks, tasks, a frame) */
function settle() {
    return new Promise((resolve) => setTimeout(resolve, 50));
}

function click(element) {
    element.dispatchEvent(new MouseEvent("click", { bubbles: true, cancelable: true, button: 0 }));
}

/* What typing in a field does : the frameworks listen to "input" */
function type(input, text) {
    const proto = Object.getPrototypeOf(input);
    const descriptor = Object.getOwnPropertyDescriptor(proto, "value");

    /* React tracks the value through the accessor of the prototype */
    descriptor.set.call(input, text);
    input.dispatchEvent(new Event("input", { bubbles: true }));
}

/* What nidium gets from the keyboard : text that was typed, and a key (its code) pressed and released */
function keys(text) {
    window.fireEvent("keypress", { char: text });
}

function press(keyCode) {
    window.fireEvent("keydown", { keyCode });
    window.fireEvent("keyup", { keyCode });
}

/*
    |load| imports the framework and returns { mount(container), unmount() }
*/
export async function drive(name, load) {
    let passed = 0;

    /* The scripts of <assets> run before the <layout> is in the document */
    if (document.readyState != "complete") {
        await new Promise((resolve) => window.addEventListener("ready", resolve));
    }

    let stage = async (fn) => {
        await fn();
        passed++;
    };

    try {
        let app, root;

        const $ = (selector) => root.querySelector(selector);
        const $$ = (selector) => Array.from(root.querySelectorAll(selector));
        const labels = () => $$("li .label").map((el) => el.textContent).join("|");

        await stage(async () => {
            app = await load();
        });

        await stage(async () => {
            root = document.getElementById("app");
            app.mount(root);
            await settle();

            expect("title", $("h1").textContent, "todos");
            expect("items", $$("li").length, 3);
            expect("labels", labels(), "milk|bread|eggs");
            expect("count", $(".count").textContent, "2 left");
            expect("list parent", $("li").parentNode, $("ul"));
            expect("empty", $(".empty"), null);
        });

        await stage(async () => {
            const items = $$("li");

            expect("class", items[0].className, "todo");
            expect("class of a done item", items[1].className, "todo done");
            expect("classList", items[1].classList.contains("done"), true);
            expect("data attribute", items[1].getAttribute("data-id"), "2");
            expect("style", items[1].style.opacity, "0.5");
            expect("tag", items[0].tagName, "LI");
            expect("document title", document.title, "2 left");
        });

        await stage(async () => {
            click($("li .label"));
            await settle();

            expect("class after click", $("li").className, "todo done");
            expect("count after click", $(".count").textContent, "1 left");
        });

        await stage(async () => {
            const before = $$("li");

            click($(".reverse"));
            await settle();
            expect("reversed", labels(), "eggs|bread|milk");
            /* A keyed list moves its nodes, it doesn't create them again */
            expect("same nodes", $$("li")[0], before[2]);

            click($$("li .remove")[1]);
            await settle();
            expect("removed", labels(), "eggs|milk");
            expect("removed node", before[1].parentNode, null);

            /* Vue renders later : the button of the first item is the same one until then */
            click($("li .remove"));
            await settle();
            click($("li .remove"));
            await settle();
            expect("no list", $("ul"), null);
            expect("empty message", $(".empty").textContent, "nothing to do");
        });

        await stage(async () => {
            const input = $("input");

            type(input, "tea");
            await settle();
            expect("value", input.value, "tea");

            click($(".add"));
            await settle();
            expect("added", labels(), "tea");
            expect("field cleared", input.value, "");
        });

        await stage(async () => {
            /* The user : the focus, the keyboard (only nidium lets a script be one) */
            const input = $("input");

            if (typeof window.fireEvent != "function") {
                return;
            }

            input.focus();
            expect("focus", document.activeElement, input);

            for (const text of ["j", "a", "m", "s", "🍓"]) {
                keys(text);
            }

            await settle();
            expect("typed", input.value, "jams🍓");

            /* The framework wrote the value it was given : the caret is still where it was */
            expect("caret", input.selectionStart, 6);

            press(8);
            press(8);
            await settle();
            expect("deleted", input.value, "jam");

            click($(".add"));
            await settle();
            expect("added", labels(), "tea|jam");
            expect("field cleared", input.value, "");
        });

        await stage(async () => {
            app.unmount();
            await settle();
            expect("children left", root.childNodes.length, 0);
        });

        report(name, passed);
    } catch (e) {
        report(name, passed, String(e && e.message ? e.message : e).split("\n")[0]);
    }

    if (typeof process != "undefined" && process.exit && !globalThis.__keepOpen) {
        setTimeout(() => process.exit(0), 50);
    }
}
