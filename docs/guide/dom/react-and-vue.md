---
title: React and Vue
---

# React and Vue

React 19 and Vue 3 run on the standard DOM without changes. nidium only reads ES modules (there is no
`require()`), so how an application gets them depends on what npm publishes and on what the sources are written
in:

- **With Vite** (the recommended way): `vite build` with `vite-plugin-nidium` writes an NML file and ES modules
  ([Building with Vite](../getting-started/vite.md)). It's needed for React, which npm publishes as CommonJS, and for JSX, TypeScript and
  the single file components of Vue (`.vue`).
- **Without a build**: Vue is published as ES modules, and nidium resolves npm packages itself (`node_modules`,
  `package.json` `exports`): an application imports it from `node_modules` and uses render functions or the
  compiler of templates that runs in the application.

This page gives a complete minimal setup for each, what is tested, and what to avoid.

- [With Vite](#with-vite)
- [React](#react)
- [Vue with single file components](#vue-with-single-file-components)
- [Vue without a build](#vue-without-a-build)
- [What is tested](#what-is-tested)
- [What an application must do differently](#what-an-application-must-do-differently)
- [Pitfalls](#pitfalls)

## With Vite

```
my-app/
  index.html           what Vite reads: becomes dist/index.nml
  src/main.tsx         (or main.ts and .vue files)
  vite.config.ts
  package.json
  node_modules/        npm install react react-dom (or vue), vite, and vite-plugin-nidium from tools/
```

```sh
npm create vite@latest my-app -- --template react-ts     # or vue-ts
cd my-app
npm install
npm install --save-dev /path/to/nidium/tools/vite-plugin-nidium
npx vite build
/path/to/nidium/bin/nidium.app/Contents/MacOS/nidium dist/index.nml
```

- The `index.html` of the application becomes `dist/index.nml`: its `<title>` is the title of the window, its
  scripts the `<assets>`, its stylesheets and its `<body>` the `<layout>`. It's read as XML would be: close the
  elements as an application writes them, not as any page of the web.
- The entry is a module script, which is deferred: it runs once the `<body>` is in the document, so it mounts the
  application at once.
- A Vite build is a production build: `process.env.NODE_ENV` is `"production"` in what it writes.
- `vite build --watch` with the `run: true` option starts nidium again after each build. The dev server of Vite
  (hot module replacement) doesn't work yet.

Options, and what the plugin does: [Building with Vite](../getting-started/vite.md).

## React

`vite.config.ts`:

```ts
import { defineConfig } from "vite";
import nidium from "vite-plugin-nidium";

export default defineConfig({
    plugins: [nidium({ width: 480, height: 640 })]
});
```

Vite compiles JSX and TypeScript by itself (`"jsx": "react-jsx"` in `tsconfig.json`): `@vitejs/plugin-react`,
which the `react-ts` template adds, can stay but isn't needed (it gives fast refresh to the dev server).

`index.html`:

```html
<!doctype html>
<html lang="en">
  <head>
    <meta charset="UTF-8" />
    <title>Todos</title>
  </head>
  <body>
    <div id="root"></div>
    <script type="module" src="/src/main.tsx"></script>
  </body>
</html>
```

`src/main.tsx`:

```tsx
import { useState } from "react";
import { createRoot } from "react-dom/client";
import "./style.css";

interface Todo { id: number; text: string; done: boolean; }

function App() {
    const [todos, setTodos] = useState<Todo[]>([{ id: 1, text: "milk", done: false }]);
    const [text, setText] = useState("");

    const add = () => {
        setTodos([...todos, { id: Date.now(), text, done: false }]);
        setText("");
    };
    const toggle = (id: number) => setTodos(todos.map((t) => (t.id == id ? { ...t, done: !t.done } : t)));

    return (
        <div>
            <div className="row">
                <input value={text} placeholder="what?" onChange={(e) => setText(e.target.value)}
                       onKeyDown={(e) => e.key == "Enter" && add()}/>
                <button onClick={add}>add</button>
            </div>
            <ul>
                {todos.map((t) => (
                    <li key={t.id} className={t.done ? "done" : ""}>
                        <span className="label" onClick={() => toggle(t.id)}>{t.text}</span>
                    </li>
                ))}
            </ul>
        </div>
    );
}

createRoot(document.getElementById("root")!).render(<App/>);
```

Hooks, keys, controlled inputs (`value` + `onChange`), `style` objects, `className`, events (React listens on
the root and gets the DOM events of nidium), effects and `unmount()` work. `document.title` set from an effect
changes the `<title>` element; use `window.title` for the window.

React can't be imported from `node_modules` without a build: npm publishes it as CommonJS, which nidium doesn't
read. Another bundler that writes ES modules (or a classic script) for the browser works too, with an NML file
written by hand; Vite with the plugin writes it.

## Vue with single file components

`vite.config.ts`:

```ts
import { defineConfig } from "vite";
import vue from "@vitejs/plugin-vue";
import nidium from "vite-plugin-nidium";

export default defineConfig({
    plugins: [vue(), nidium({ width: 480, height: 640 })]
});
```

`src/main.ts`:

```ts
import { createApp } from "vue";
import App from "./App.vue";

createApp(App).mount("#app");
```

`<template>`, `<script setup lang="ts">` and `<style scoped>` work. The compiler of Vue writes the parts of a
template that never change as HTML strings given to `innerHTML`, which nidium reads as XML (`<br>` isn't): the
plugin sets `hoistStatic: false` for `@vitejs/plugin-vue`, so every node is created one by one. Leave it so.
`vue-tsc --noEmit` checks the types of the components (Vite only removes them).

## Vue without a build

```
my-app/
  index.nml
  main.js
  package.json
  node_modules/        npm install vue
```

`index.nml`:

```xml
<application>
    <meta>
        <title>Counter</title>
        <viewport>480x640</viewport>
        <resizable>true</resizable>
    </meta>
    <assets>
        <script type="module" src="main.js"></script>
    </assets>
    <layout>
        <style>
            body { margin: 0; font: 15px system-ui; }
            .row { display: flex; gap: 8px; align-items: center; }
        </style>
        <div id="app"></div>
    </layout>
</application>
```

`main.js`, with render functions and the runtime build (`import ... from "vue"`):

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

createApp(App).mount("#app");
```

The module script runs once the `<layout>` is in the document: `#app` exists. With templates compiled at run time,
import the build that has the compiler (`vue.esm-browser.prod.js` for production):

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

createApp(App).mount("#app");
```

The compiler in the browser build never writes HTML strings for `innerHTML`: it works as it is (checked with 25
static paragraphs with `<br>` and an `<input disabled>`).

- Packages are found in the `node_modules` (or `modules`) of the directory of the importing file, then of its
  parents. The entry is `exports` of `package.json` (conditions `nidium`, `browser`, `import`, `module`,
  `default`), then `module`, `main`, `index.js`. See [Your first application](../getting-started/first-application.md) for modules in
  general.
- `process.env.NODE_ENV` is `"development"` unless the environment of the process sets it:
  `NODE_ENV=production ./bin/nidium.app/Contents/MacOS/nidium my-app/index.nml` gives the production build of Vue
  (smaller, faster, no warnings).
- Templates compiled in Node without `vite-plugin-nidium` (`@vue/compiler-sfc`, `@vitejs/plugin-vue` alone) need
  `hoistStatic: false`, which the plugin sets:

```js
// vite.config.js, without vite-plugin-nidium
import vue from "@vitejs/plugin-vue";
export default { plugins: [vue({ template: { compilerOptions: { hoistStatic: false } } })] };
```

## What is tested

The same todo application is written three times, and driven through the DOM by `tests/dom/apps/drive.js` in 8
stages, all passing:

- `tests/dom/apps/react-todo`: React 19.3 with JSX and TypeScript, a stylesheet imported by the module, built by
  Vite.
- `tests/dom/apps/vue-sfc`: Vue 3.5 with single file components (`<script setup lang="ts">`, `<style scoped>`, a
  static part the compiler would give to `innerHTML`), built by Vite.
- `tests/dom/apps/vue-todo`: Vue 3.5 from `node_modules`, render functions, no build.

1. **load**: the application starts (the framework is in the build, or imported from `node_modules`).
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

Run them with `tests/dom/run.sh targets` (`tests/dom/setup.sh` installs the packages first): it checks the types
of the two Vite applications (`tsc`, `vue-tsc`) and builds them before running them. They are the best examples of
driving an application from a test.

## What an application must do differently

What React and Vue need is there; what applications built with them often use may not be:

- **Network**: `fetch()` is there, without streams (`response.body` is `null`), and no `XMLHttpRequest`: axios
  uses the latter by default, give it its `fetch` adapter (`adapter: "fetch"`) ([Network](../system/network.md)).
- **Storage**: no `localStorage`: use `File`, `fs` or the `DB` module ([Files and storage](../system/files.md)).
- **Markup**: `dangerouslySetInnerHTML` and `v-html` need XML (`<br/>`).
- **Layout**: flexbox only, no grid, no `z-index`, no transforms, no CSS transitions: UI kits that rely on them
  look wrong. Vue's `<Transition>` and React animation libraries based on CSS transitions show the end state at
  once; animate with `requestAnimationFrame()` and inline styles.
- **Measuring**: no `getBoundingClientRect()`, `ResizeObserver`, `IntersectionObserver`, `MutationObserver`:
  tooltips, popovers, virtualized lists and autosizing components that measure don't work.
- **Portals** work (they are plain DOM nodes elsewhere), but a portal on `document.body` is drawn above only if
  it comes last in the body.
- **Icons**: inline `<svg>` is drawn (icon components work as they are), with `currentColor` for the color of
  the element. Classes that style what the `<svg>` has (`.heart path { fill: red }`) do nothing: give the
  colors as attributes, or through `currentColor`.
- **Routing**: there is one document, and `history` only keeps a state: use the memory mode of the routers.
  Vue Router works with `createMemoryHistory()` (`RouterLink`, `RouterView`, `router.back()`, `<KeepAlive>`),
  not with `createWebHistory()`. Pinia works as it is.
- **Parts loaded when they are needed** (`import()` of a component, the lazy routes of a router): Vite adds
  their stylesheet as a `<link>` and waits for its `load` event before it imports them, which nidium fires.
- **Packages**: a package that only has CommonJS files can't be imported without a build; Vite makes ES modules of
  them. Node's built-in modules (`fs`, `path`, `http`) don't exist: bundle for the browser.

## Pitfalls

- Mounting from a classic script (without `type="module"`): the container doesn't exist yet. Use a module script,
  or mount in `DOMContentLoaded`.
- `import React from "react"` without a build fails: React is CommonJS. Build with Vite.
- Vue templates precompiled without `hoistStatic: false` throw on their static parts (the plugin sets it).
- `import { createApp } from "vue"` is the runtime build: a `template` option is ignored (with a warning). Use
  render functions, `vue/dist/vue.esm-browser.js`, or single file components built by Vite.
- Development builds are much slower than production ones: measure with `NODE_ENV=production` (or a Vite build).
