# React and Vue

React 19 and Vue 3 run on the standard DOM as npm publishes them, without changes and without a bundler: nidium
resolves npm packages itself (`node_modules`, `package.json` `exports`), imports CommonJS files such as React,
and sets `process.env.NODE_ENV`. This page gives a complete minimal setup for each, what is tested, how to use a
bundler for JSX or single file components, and what to avoid.

- [Common setup](#common-setup)
- [React](#react)
- [Vue](#vue)
- [With a bundler](#with-a-bundler)
- [What is tested](#what-is-tested)
- [What an application must do differently](#what-an-application-must-do-differently)
- [Pitfalls](#pitfalls)

## Common setup

```
my-app/
  index.nml
  main.js
  package.json
  node_modules/        npm install react react-dom   (or: npm install vue)
```

- `<application dom="standard">` in `index.nml`, and the entry script in `<assets>` as a module.
- Packages are found in the `node_modules` (or `modules`) of the directory of the importing file, then of its
  parents. The entry is `exports` of `package.json` (conditions `nidium`, `browser`, `import`, `module`,
  `default` for `import`; `nidium`, `browser`, `require`, `default` for `require()`), then `module`, `main`,
  `index.js`. See [getting-started.md](../getting-started.md) for modules in general.
- A CommonJS file can be imported: what it exports is the default export, and its properties are named exports
  (`import React, { useState } from "react"` works).
- `process.env.NODE_ENV` is `"development"` unless the environment of the process sets it:
  `NODE_ENV=production ./bin/nidium.app/Contents/MacOS/nidium my-app/index.nml` gives the production builds of
  React and Vue (smaller, faster, no warnings).
- **The scripts of `<assets>` run before the `<layout>` is in the document**, module scripts included: mount the
  application in `DOMContentLoaded`.

## React

`index.nml`:

```xml
<application dom="standard">
    <meta>
        <title>Todos</title>
        <viewport>480x640</viewport>
        <resizable>true</resizable>
    </meta>
    <assets>
        <script type="module" src="main.js"></script>
    </assets>
    <layout>
        <style>
            body { margin: 0; font: 15px system-ui; }
            #root { padding: 20px; }
            .row { display: flex; gap: 8px; align-items: center; }
            .done { opacity: 0.5; }
            .done .label { text-decoration: line-through; }
        </style>
        <div id="root"></div>
    </layout>
</application>
```

`main.js` (no JSX: there is no compiler, `createElement` is `h`):

```js
import React, { useState } from "react";
import { createRoot } from "react-dom/client";

const h = React.createElement;

function App() {
    const [todos, setTodos] = useState([{ id: 1, text: "milk", done: false }]);
    const [text, setText] = useState("");

    const add = () => {
        setTodos([...todos, { id: Date.now(), text, done: false }]);
        setText("");
    };
    const toggle = (id) => setTodos(todos.map((t) => (t.id == id ? { ...t, done: !t.done } : t)));

    return h("div", null,
        h("div", { className: "row" },
            h("input", { value: text, placeholder: "what?", onChange: (e) => setText(e.target.value),
                         onKeyDown: (e) => e.key == "Enter" && add() }),
            h("button", { onClick: add }, "add")),
        h("ul", null, todos.map((t) =>
            h("li", { key: t.id, className: t.done ? "done" : "" },
                h("span", { className: "label", onClick: () => toggle(t.id) }, t.text)))));
}

document.addEventListener("DOMContentLoaded", () => {
    createRoot(document.getElementById("root")).render(h(App));
});
```

Hooks, keys, controlled inputs (`value` + `onChange`), `style` objects, `className`, events (React listens on
the root and gets the DOM events of nidium), effects and `unmount()` work. `document.title` set from an effect
changes the `<title>` element; use `window.title` for the window.

## Vue

With render functions and the runtime build (`import ... from "vue"`):

```js
import { createApp, h, ref, computed } from "vue";

const App = {
    setup() {
        const count = ref(0);
        const double = computed(() => count.value * 2);
        return () => h("div", { class: "row" }, [
            h("button", { onClick: () => count.value++ }, "+"),
            h("span", `${count.value} (double: ${double.value})`)
        ]);
    }
};

document.addEventListener("DOMContentLoaded", () => createApp(App).mount("#app"));
```

With templates compiled at run time, import the build that has the compiler (`vue.esm-browser.prod.js` for
production):

```js
import { createApp, ref } from "vue/dist/vue.esm-browser.js";

const App = {
    template: `
        <div class="card">
            <button @click="count--">-</button>
            <div class="count">{{ count }}</div>
            <button @click="count++">+</button>
            <div v-for="todo in todos" :key="todo.id" :class="{ done: todo.done }" @click="todo.done = !todo.done">
                {{ todo.text }}
            </div>
        </div>`,
    setup() {
        return { count: ref(3), todos: ref([{ id: 1, text: "Run Vue on nidium", done: false }]) };
    }
};

document.addEventListener("DOMContentLoaded", () => createApp(App).mount("#app"));
```

`~/dev/nidium-demo/vue` is such an application (counter, filters, a list), with its CSS in the `<layout>`.

**`hoistStatic: false` for precompiled templates.** The template compiler used by build tools in Node
(`@vue/compiler-sfc`, Vite's Vue plugin) turns large static parts of a template into HTML strings
(`<br>`, `<input disabled>`) that it gives to `innerHTML`. nidium reads markup as XML, so these throw a
`SyntaxError`. Compile with:

```js
// vite.config.js
import vue from "@vitejs/plugin-vue";
export default { plugins: [vue({ template: { compilerOptions: { hoistStatic: false } } })] };
```

The compiler in the browser build (`vue.esm-browser.js`, templates compiled at run time) never makes such
strings: it works as it is (checked with 25 static paragraphs with `<br>` and an `<input disabled>`). `v-html`
must be given well formed XML.

## With a bundler

JSX, TypeScript or `.vue` files need a compiler; the output is a plain script nidium runs. With esbuild, either
form works:

```sh
# a classic script: <script src="dist/app.js"></script>
esbuild src/main.jsx --bundle --format=iife --jsx=automatic \
    --define:process.env.NODE_ENV='"production"' --minify --outfile=dist/app.js

# a module: <script type="module" src="dist/app.mjs"></script>
esbuild src/main.jsx --bundle --format=esm --jsx=automatic --outfile=dist/app.mjs
```

Bundle for the browser (not Node): nidium has no Node built-ins (`fs`, `path`, `http` of Node). Keep the mounting
in `DOMContentLoaded`. Vite's library mode or Rollup work the same way; for Vue single file components, set
`hoistStatic: false` as above.

## What is tested

`tests/dom/apps/react-todo` and `tests/dom/apps/vue-todo` are the same todo application with React 19.3 and Vue
3.5, driven through the DOM by `tests/dom/apps/drive.js` in 8 stages, all passing:

1. **load**: the framework is imported from `node_modules`.
2. **render**: mounted on `#app`; the title, the items, the count, the structure are right.
3. **attributes**: `className`, `classList`, `data-*`, `style.opacity`, `tagName`, `document.title` from an effect.
4. **click**: a click toggles an item.
5. **list**: a keyed list is reversed (the same nodes move), items are removed, an empty message replaces the
   list.
6. **input**: typing in a controlled field (the `value` setter of the prototype, then `input`), adding an item
   clears it.
7. **keys**: the user types with the keyboard of nidium (focus, characters, an emoji, Backspace), the caret stays
   where it was.
8. **unmount**: nothing is left in the container.

Run them with `tests/dom/run.sh targets` (`tests/dom/setup.sh` installs the packages first). They are the best
examples of driving an application from a test.

## What an application must do differently

What React and Vue need is there; what applications built with them often use may not be:

- **Network**: no `fetch` nor `XMLHttpRequest`. Use the `HTTP` class of nidium ([native/network.md](../native/network.md)),
  or write a small `fetch()` over it for the libraries that want one.
- **Storage**: no `localStorage`: use `File`, `fs` or the `DB` class ([native/files.md](../native/files.md)).
- **Markup**: `dangerouslySetInnerHTML` and `v-html` need XML (`<br/>`).
- **Layout**: flexbox only, no grid, no `z-index`, no transforms, no CSS transitions: UI kits that rely on them
  look wrong. Vue's `<Transition>` and React animation libraries based on CSS transitions show the end state at
  once; animate with `requestAnimationFrame()` and inline styles.
- **Measuring**: no `getBoundingClientRect()`, `ResizeObserver`, `IntersectionObserver`, `MutationObserver`:
  tooltips, popovers, virtualized lists and autosizing components that measure don't work.
- **Portals** work (they are plain DOM nodes elsewhere), but a portal on `document.body` is drawn above only if
  it comes last in the body.
- **Icons**: inline `<svg>` draws nothing; use images or a font.
- **Routing**: there is one document and no `history`: route with state (a variable, a hash in memory), not with
  `history.pushState()`.

## Pitfalls

- Mounting from the top level of a module script: the container doesn't exist yet. Mount in
  `DOMContentLoaded`.
- Vue templates precompiled without `hoistStatic: false` throw on their static parts.
- `import { createApp } from "vue"` is the runtime build: a `template` option is ignored (with a warning). Use
  render functions, `vue/dist/vue.esm-browser.js`, or precompile.
- Development builds are much slower than production ones: measure with `NODE_ENV=production`.
- No JSX without a compiler: use `createElement`/`h`, or bundle.
