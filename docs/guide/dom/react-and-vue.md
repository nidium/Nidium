---
title: React and Vue
---

# React and Vue

nidium isn't built on Chromium, WebKit or any other browser, yet React and Vue run on it out of the box. nidium
comes with its own DOM, which is minimal: elements, events, styles, text fields. That's all these frameworks need, so you
use the packages published on npm, unmodified, and write your components as you would for the web. nidium draws them
natively, without a web view.

React 19 and Vue 3 are part of nidium's tests. Others that create standard DOM nodes, such as Preact, Solid
and Svelte, [run too](#other-frameworks).

A minimal DOM also means that some of what applications use in a browser isn't there: see [what an application must do
differently](#what-an-application-must-do-differently) before you port an existing one.

## Choosing a setup

- **With Vite** (recommended): `@nidium/vite-plugin` builds your project into an application nidium opens, and gives you
  hot reload during development. It's the way to use React, JSX, TypeScript and Vue single file components (`.vue`).
- **Without a build**: Vue can be imported directly from `node_modules`, with render functions or templates compiled
  when the application runs.

On this page:

- [With Vite](#with-vite)
- [React](#react)
- [Vue with single file components](#vue-with-single-file-components)
- [Vue without a build](#vue-without-a-build)
- [Other frameworks](#other-frameworks)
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
  node_modules/        npm install react react-dom (or vue), vite and @nidium/vite-plugin
```

```sh
npm create vite@latest my-app -- --template react-ts     # or vue-ts
cd my-app
npm install
npm install --save-dev @nidium/vite-plugin
npx vite build
/path/to/nidium/bin/nidium.app/Contents/MacOS/nidium dist/index.nml     # nidium dist/index.nml with an installed nidium
```

- Your application's `index.html` becomes `dist/index.nml`: its `<title>` becomes the window title, its scripts go in
  `<assets>`, and its stylesheets and `<body>` go in `<layout>`. It's read as XML, so close every element.
- The entry is a module script, which is deferred: it runs once the `<body>` is in the document, so it can mount the
  application right away.
- A Vite build is a production build: `process.env.NODE_ENV` is `"production"` in its output.
- `npx vite` with the `run: true` option opens the application from Vite's dev server: what you change shows without
  a restart (see [Develop with hot reload](../getting-started/vite.md#develop-with-hot-reload)).

For the options, and how the plugin works, see [Building with Vite](../getting-started/vite.md).

## React

`vite.config.ts`:

```ts
import { defineConfig } from "vite";
import nidium from "@nidium/vite-plugin";

export default defineConfig({
    plugins: [nidium({ width: 480, height: 640 })]
});
```

Vite compiles JSX and TypeScript by itself (`"jsx": "react-jsx"` in `tsconfig.json`). `@vitejs/plugin-react`, which
the `react-ts` template adds, isn't needed for a build, but keep it for the dev server: with it, a component you change
keeps its state.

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

Hooks, keys, controlled inputs (`value` + `onChange`), `style` objects, `className`, events (React listens on the root
and gets nidium's DOM events), effects and `unmount()` work. `document.title` set from an effect changes the `<title>`
element; use `window.title` for the window.

React can't be imported from `node_modules` without a build: npm publishes it as CommonJS, which nidium doesn't read.
Another bundler that writes ES modules (or a classic script) for the browser works too, but you have to write the NML
file by hand. Vite with the plugin writes it for you.

## Vue with single file components

`vite.config.ts`:

```ts
import { defineConfig } from "vite";
import vue from "@vitejs/plugin-vue";
import nidium from "@nidium/vite-plugin";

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

`<template>`, `<script setup lang="ts">` and `<style scoped>` work. Vue's compiler turns the static parts of a
template into HTML strings for `innerHTML`, which nidium reads as XML (`<br>` isn't valid XML). The plugin therefore
sets `hoistStatic: false` for `@vitejs/plugin-vue`, so every node is created one by one. Leave it that way.
`vue-tsc --noEmit` checks the types in the components (Vite only strips them).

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

The module script runs once the `<layout>` is in the document, so `#app` exists. If your templates are compiled at run
time, import the build that includes the compiler (`vue.esm-browser.prod.js` for production):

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

The compiler in the browser build never writes HTML strings for `innerHTML`, so it works as is (checked with 25 static
paragraphs with `<br>` and an `<input disabled>`).

- Packages are looked up in `node_modules` (or `modules`), in the directory of the importing file, then in its
  parents. The entry is `exports` in `package.json` (conditions `nidium`, `browser`, `import`, `module`, `default`),
  then `module`, `main`, `index.js`. See [Your first application](../getting-started/first-application.md) for modules
  in general.
- `process.env.NODE_ENV` is `"development"` unless the process environment sets it:
  `NODE_ENV=production ./bin/nidium.app/Contents/MacOS/nidium my-app/index.nml` uses Vue's production build (smaller,
  faster, no warnings).
- Templates compiled in Node without `@nidium/vite-plugin` (`@vue/compiler-sfc`, `@vitejs/plugin-vue` alone) need
  `hoistStatic: false`, which the plugin sets:

```js
// vite.config.js, without @nidium/vite-plugin
import vue from "@vitejs/plugin-vue";
export default { plugins: [vue({ template: { compilerOptions: { hoistStatic: false } } })] };
```

## Other frameworks

nidium has nothing specific to React or Vue: a framework that creates standard DOM nodes should run too. We tried a small
component (state, events, a list, a conditional block) with Preact, Solid and Svelte 5, and it works with all three. They
aren't part of the tests, so check the features you use.

Solid and Svelte put their markup in templates, written as HTML with some closing tags left out. nidium reads
markup as XML, so each needs an option.

For Solid, keep the closing tags and the quotes:

```js
import { defineConfig } from "vite";
import solid from "vite-plugin-solid";
import nidium from "@nidium/vite-plugin";

export default defineConfig({
    plugins: [
        solid({ solid: { omitNestedClosingTags: false, omitLastClosingTag: false, omitQuotes: false } }),
        nidium()
    ]
});
```

For Svelte, create the nodes one by one rather than from HTML:

```js
import { defineConfig } from "vite";
import { svelte } from "@sveltejs/vite-plugin-svelte";
import nidium from "@nidium/vite-plugin";

export default defineConfig({
    plugins: [
        svelte({ compilerOptions: { fragments: "tree" } }),
        nidium()
    ]
});
```

## What is tested

The same todo application is written three times, and driven through the DOM by `tests/dom/apps/drive.js` in 8
stages, all passing:

- `tests/dom/apps/react-todo`: React 19.3 with JSX and TypeScript, a stylesheet imported by the module, built by
  Vite.
- `tests/dom/apps/vue-sfc`: Vue 3.5 with single file components (`<script setup lang="ts">`, `<style scoped>`, a
  static part the compiler would pass to `innerHTML`), built by Vite.
- `tests/dom/apps/vue-todo`: Vue 3.5 from `node_modules`, with render functions and no build.

1. **load**: the application starts (the framework is in the build, or imported from `node_modules`).
2. **render**: it's mounted on `#app`, and the title, the items, the count and the structure are right.
3. **attributes**: `className`, `classList`, `data-*`, `style.opacity`, `tagName`, `document.title` from an effect.
4. **click**: a click toggles an item.
5. **list**: a keyed list is reversed (the same nodes move), items are removed, and an empty message replaces the
   list.
6. **input**: typing in a controlled field (the `value` setter of the prototype, then `input`), and adding an item
   clears it.
7. **keys**: keyboard input is simulated in nidium (focus, characters, an emoji, Backspace), and the caret stays where
   it was.
8. **unmount**: nothing is left in the container.

Run them with `tests/dom/run.sh targets` (`tests/dom/setup.sh` installs the packages first). It checks the types of
the two Vite applications (`tsc`, `vue-tsc`) and builds them before running them. They are the best examples of how to
drive an application from a test.

## What an application must do differently

Everything React and Vue themselves need is supported, but some features often used by applications built with them
aren't:

- **Network**: `fetch()` is supported, without streams (`response.body` is `null`), but `XMLHttpRequest` isn't. axios
  uses `XMLHttpRequest` by default, so select its `fetch` adapter (`adapter: "fetch"`)
  ([Network](../system/network.md)).
- **Storage**: `localStorage` and `sessionStorage` work, so persisted stores do too. Set the `<identifier>` of your
  application: its keys are kept under that name ([Storage](../../api/storage.md)). There is no IndexedDB.
- **Markup**: `dangerouslySetInnerHTML` and `v-html` need XML (`<br/>`).
- **Layout**: flexbox only, with no grid or `z-index`. UI kits that rely on them look wrong.
- **Animations**: CSS transitions and `@keyframes` work, and so does Vue's `<Transition>` with either.
  [`element.animate()`](../../api/dom/element.md#animate) works too, and so does the `animate()` function of
  [Motion](https://motion.dev). What animates a change of layout works as well: the `layout` prop of Motion, and the
  moves of Vue's `<TransitionGroup>`. With
  [`Animate()`](../graphics/animation.md#elements-of-the-dom), set `el.style` through a ref: React and Vue
  update the document after the function returned, so changing a state in it isn't animated.
- **Measuring**: `getBoundingClientRect()`, `offsetWidth` and `offsetParent` work, so [Floating UI](https://floating-ui.com)
  can place tooltips and menus. There is no `ResizeObserver`, `IntersectionObserver` or `MutationObserver`: a component
  that waits for one of them (Floating UI's `autoUpdate()`, most autosizing components) has to be told when to measure
  again.
- **Portals** work (they are plain DOM nodes elsewhere), but a portal on `document.body` is drawn above only if
  it comes last in the body.
- **Icons**: inline `<svg>` is drawn (icon components work as is), with `currentColor` for the color of the element.
  Classes that style the content of the `<svg>` (`.heart path { fill: red }`) do nothing. Set the colors as
  attributes, or through `currentColor`.
- **Routing**: there is one document, and `history` only keeps a state, so use your router's memory mode. Vue Router
  works with `createMemoryHistory()` (`RouterLink`, `RouterView`, `router.back()`, `<KeepAlive>`), not with
  `createWebHistory()`. Pinia works as is.
- **Lazy loading** (`import()` of a component, a router's lazy routes) works: Vite adds the stylesheet as a `<link>`
  and waits for its `load` event, which nidium fires, before importing the component.
- **Packages**: a package that only contains CommonJS files can't be imported without a build; Vite converts them to
  ES modules. Some of [Node's built-in modules](../system/modules.md) exist (`fs`, `path`, `os`, `events`,
  `stream`...), whether a package imports or requires them, but not all: a package that needs `http` or `crypto` has to be bundled for the browser.

## Pitfalls

- Mounting from a classic script (without `type="module"`): the container doesn't exist yet. Use a module script, or
  mount in a `DOMContentLoaded` listener.
- `import React from "react"` without a build fails: React is CommonJS. Build with Vite.
- Vue templates precompiled without `hoistStatic: false` throw on their static parts (the plugin sets it).
- `import { createApp } from "vue"` is the runtime build: a `template` option is ignored (with a warning). Use
  render functions, `vue/dist/vue.esm-browser.js`, or single file components built by Vite.
- Development builds are much slower than production ones: measure with `NODE_ENV=production` (or a Vite build).
