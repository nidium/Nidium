/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/* React from npm, as published (CommonJS). No JSX : there is no build step here */
import { drive } from "../drive.js";

drive("react-todo", async () => {
    const React = require("react");
    const { createRoot } = require("react-dom/client");

    const h = React.createElement;
    const { useState, useEffect, useMemo, Fragment } = React;

    function Item({ todo, onToggle, onRemove }) {
        return h("li", {
                className: todo.done ? "todo done" : "todo",
                "data-id": todo.id,
                style: { opacity: todo.done ? 0.5 : 1 }
            },
            h("span", { className: "label", onClick: () => onToggle(todo.id) }, todo.text),
            h("button", { className: "remove", onClick: () => onRemove(todo.id) }, "x"));
    }

    function App() {
        const [todos, setTodos] = useState([
            { id: 1, text: "milk", done: false },
            { id: 2, text: "bread", done: true },
            { id: 3, text: "eggs", done: false }
        ]);
        const [text, setText] = useState("");
        const left = useMemo(() => todos.filter((todo) => !todo.done).length, [todos]);

        useEffect(() => {
            document.title = left + " left";
        }, [left]);

        const toggle = (id) => setTodos(todos.map((todo) => todo.id == id ? { ...todo, done: !todo.done } : todo));
        const remove = (id) => setTodos(todos.filter((todo) => todo.id != id));
        const add = () => {
            setTodos([...todos, { id: Date.now(), text, done: false }]);
            setText("");
        };

        return h(Fragment, null,
            h("h1", null, "todos"),
            h("div", { className: "new" },
                h("input", { value: text, placeholder: "what?", onChange: (ev) => setText(ev.target.value) }),
                h("button", { className: "add", onClick: add }, "add"),
                h("button", { className: "reverse", onClick: () => setTodos([...todos].reverse()) }, "reverse")),
            todos.length
                ? h("ul", null, todos.map((todo) => h(Item, { key: todo.id, todo, onToggle: toggle, onRemove: remove })))
                : h("p", { className: "empty" }, "nothing to do"),
            h("p", { className: "count" }, left, " left"));
    }

    let root;

    return {
        mount(container) {
            root = createRoot(container);
            root.render(h(App));
        },
        unmount() {
            root.unmount();
        }
    };
});
