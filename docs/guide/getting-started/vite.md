---
title: Building with Vite
---

# Building with Vite

`tools/vite-plugin-nidium` makes `vite build` write a nidium application: an NML file for each HTML page
(`dist/index.nml`), next to the ES modules, the stylesheets and the other files Vite makes. Everything Vite
compiles for a browser works: TypeScript, Vue single file components (`<script setup lang="ts">`,
`<style scoped>`), JSX, CSS imported by a module, images, and npm packages, including CommonJS packages (Vite turns
them into ES modules, since nidium has no `require()`). Use it for a React application, or for anything that needs
a compiler. Its [README](../../../tools/vite-plugin-nidium/README.md) has the details: installation, options,
output.

- [Setup](#setup)
- [Options](#options)
- [What the build is](#what-the-build-is)
- [Pitfalls](#pitfalls)

## Setup

The plugin isn't on npm: install it from your nidium checkout.

```sh
npm create vite@latest my-app -- --template vue-ts     # or react-ts, vanilla-ts...
cd my-app
npm install
npm install --save-dev /path/to/nidium/tools/vite-plugin-nidium
```

`vite.config.ts`:

```ts
import { defineConfig } from "vite";
import vue from "@vitejs/plugin-vue";
import nidium from "vite-plugin-nidium";

export default defineConfig({
    plugins: [vue(), nidium({ width: 1024, height: 768 })]
});
```

```sh
npx vite build
/path/to/nidium/bin/nidium.app/Contents/MacOS/nidium dist/index.nml     # macOS
/path/to/nidium/bin/nidium dist/index.nml                                # Linux
```

While developing, `vite build --watch` with the `run: true` option starts nidium after each build (the executable
is the `nidium` option, `$NIDIUM`, or `nidium` in the `PATH`):

```sh
NIDIUM=/path/to/nidium/bin/nidium.app npx vite build --watch
```

Vite's dev server (hot module replacement) doesn't work yet.

## Options

| Option | Default | |
|---|---|---|
| `width`, `height` | 1024, 768 | size of the window, in points (`<viewport>`) |
| `resizable` | `true` | the user can resize the window |
| `minWidth`, `minHeight` | 320, 240 | the smallest size the user can give the window, in points (`<minsize>`): set it to what the layout needs. On a smaller screen (a phone) the window is scaled down to fit |
| `nativeModules` | `[]` | the names of the [native modules](../native/native-modules.md) linked into the application, which stay as imports for nidium |
| `orientation` | | `"landscape"` or `"portrait"` (`<orientation>`): on a screen that turns (a phone), the only orientation the window takes |
| `statusBar` | | `"dark"`, `"light"` (the color of its text) or `"hidden"`: the status bar of a phone (`<statusbar>`) |
| `titleBar` | | `"hidden"`: no title bar (`<titlebar>`), see [Getting started](first-application.md) |
| `windowButtons` | | with `titleBar`, the position of the window's buttons, `[x, y]` (`<windowbuttons>`) |
| `title` | the `<title>` of the page | window title |
| `identifier` | | `<identifier>` of the NML file: set it if the application uses `private://` |
| `keepHtml` | `false` | keep `index.html` next to `index.nml` |
| `run` | `false` | start nidium after each build |
| `nidium` | `$NIDIUM`, then `nidium` | the executable for `run` |
| `args` | `[]` | more arguments for nidium |

## What the build is

- `index.html` becomes `dist/index.nml`: the `<title>` is the window title, the scripts are the `<assets>`, the
  stylesheets and the content of `<body>` are the `<layout>`, written as XML (elements closed, attributes quoted,
  `&nbsp;` as `&#160;`). The page is read as application markup, without all the corrections a browser makes: a
  `<p>` isn't closed by the next one.
- The entry is a module script, deferred as in a browser: it runs once the `<body>` is in the document, so it
  mounts the application at once.
- `base` is `"./"` (the files are found next to the NML file), `build.target` is `"esnext"` and
  `build.modulePreload` is off. If your configuration sets them, your values are kept.
- For `@vitejs/plugin-vue`, the plugin sets `hoistStatic: false`: otherwise Vue's compiler would write the static
  parts of templates as HTML strings for `innerHTML`, which nidium reads as XML. Don't set it back.
- A Vite build is a production build, with `process.env.NODE_ENV` set to `"production"`.
- nidium's own modules (`import OS from "OS"`, `"DB"`, `"VM"`) stay as imports in the build: nidium provides them
  when the application runs. Their types are in `vite-plugin-nidium/client`: add it to `compilerOptions.types` in
  `tsconfig.json` (`["vite/client", "vite-plugin-nidium/client"]`).

## Pitfalls

- nidium's DOM covers the needs of frameworks like React and Vue, not everything a browser does ([The standard
  DOM](../dom/overview.md)). There is no grid, no floats and no `z-index`. A
  UI kit that relies on them looks wrong.
- `localStorage` and the other APIs listed in [Coming from the browser](from-the-browser.md) don't exist:
  bundling doesn't add them.
- Vite removes types without checking them: run `tsc --noEmit` (or `vue-tsc --noEmit`) yourself, as
  `tests/dom/run.sh targets` does.

Examples: `tests/dom/apps/react-todo` (React, JSX and TypeScript) and `tests/dom/apps/vue-sfc` (Vue single file
components in TypeScript), built and driven by `tests/dom/run.sh targets`. See also [React and
Vue](../dom/react-and-vue.md), which has the options that [Solid and Svelte](../dom/react-and-vue.md#other-frameworks) need.
