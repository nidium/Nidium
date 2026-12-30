/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/* React from npm (CommonJS) with JSX and TypeScript, built by Vite (@nidium/vite-plugin) */
import { useEffect, useMemo, useState } from "react";
import { createRoot, type Root } from "react-dom/client";

import { drive } from "../../drive.js";
import "./style.css";

interface Todo {
    id: number;
    text: string;
    done: boolean;
}

interface ItemProps {
    todo: Todo;
    onToggle(id: number): void;
    onRemove(id: number): void;
}

function Item({ todo, onToggle, onRemove }: ItemProps) {
    return (
        <li className={todo.done ? "todo done" : "todo"} data-id={todo.id} style={{ opacity: todo.done ? 0.5 : 1 }}>
            <span className="label" onClick={() => onToggle(todo.id)}>{todo.text}</span>
            <button className="remove" onClick={() => onRemove(todo.id)}>x</button>
        </li>
    );
}

function App() {
    const [todos, setTodos] = useState<Todo[]>([
        { id: 1, text: "milk", done: false },
        { id: 2, text: "bread", done: true },
        { id: 3, text: "eggs", done: false }
    ]);
    const [text, setText] = useState("");
    const left = useMemo(() => todos.filter((todo) => !todo.done).length, [todos]);

    useEffect(() => {
        document.title = left + " left";
    }, [left]);

    const toggle = (id: number) => setTodos(todos.map((todo) => todo.id == id ? { ...todo, done: !todo.done } : todo));
    const remove = (id: number) => setTodos(todos.filter((todo) => todo.id != id));
    const add = () => {
        setTodos([...todos, { id: Date.now(), text, done: false }]);
        setText("");
    };

    return (
        <>
            <h1>todos</h1>
            <div className="new">
                <input value={text} placeholder="what?" onChange={(ev) => setText(ev.target.value)}/>
                <button className="add" onClick={add}>add</button>
                <button className="reverse" onClick={() => setTodos([...todos].reverse())}>reverse</button>
            </div>
            {todos.length
                ? <ul>{todos.map((todo) => <Item key={todo.id} todo={todo} onToggle={toggle} onRemove={remove}/>)}</ul>
                : <p className="empty">nothing to do</p>}
            <p className="count">{left} left</p>
        </>
    );
}

drive("react-todo", async () => {
    let root: Root;

    return {
        mount(container) {
            root = createRoot(container);
            root.render(<App/>);
        },
        unmount() {
            root.unmount();
        }
    };
});
