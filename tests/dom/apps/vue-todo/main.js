/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/* Vue from npm, as published (ES modules). Render functions : there is no build step here */
import { drive } from "../drive.js";

drive("vue-todo", async () => {
    const { createApp, h, ref, computed, watchEffect, Fragment } = await import("vue");

    const Item = {
        props: ["todo"],
        emits: ["toggle", "remove"],
        setup(props, { emit }) {
            return () => h("li", {
                    class: ["todo", { done: props.todo.done }],
                    "data-id": props.todo.id,
                    style: { opacity: props.todo.done ? 0.5 : 1 }
                }, [
                    h("span", { class: "label", onClick: () => emit("toggle", props.todo.id) }, props.todo.text),
                    h("button", { class: "remove", onClick: () => emit("remove", props.todo.id) }, "x")
                ]);
        }
    };

    const App = {
        setup() {
            const todos = ref([
                { id: 1, text: "milk", done: false },
                { id: 2, text: "bread", done: true },
                { id: 3, text: "eggs", done: false }
            ]);
            const text = ref("");
            const left = computed(() => todos.value.filter((todo) => !todo.done).length);

            watchEffect(() => {
                document.title = left.value + " left";
            });

            const toggle = (id) => {
                const todo = todos.value.find((todo) => todo.id == id);
                todo.done = !todo.done;
            };
            const remove = (id) => {
                todos.value = todos.value.filter((todo) => todo.id != id);
            };
            const add = () => {
                todos.value.push({ id: Date.now(), text: text.value, done: false });
                text.value = "";
            };

            return () => h(Fragment, [
                h("h1", "todos"),
                h("div", { class: "new" }, [
                    h("input", { value: text.value, placeholder: "what?", onInput: (ev) => { text.value = ev.target.value; } }),
                    h("button", { class: "add", onClick: add }, "add"),
                    h("button", { class: "reverse", onClick: () => todos.value.reverse() }, "reverse")
                ]),
                todos.value.length
                    ? h("ul", todos.value.map((todo) => h(Item, { key: todo.id, todo, onToggle: toggle, onRemove: remove })))
                    : h("p", { class: "empty" }, "nothing to do"),
                h("p", { class: "count" }, left.value + " left")
            ]);
        }
    };

    let app;

    return {
        mount(container) {
            app = createApp(App);
            app.mount(container);
        },
        unmount() {
            app.unmount();
        }
    };
});
