---
title: Building with Vite
---

# Building with Vite

`tools/vite-plugin-nidium` makes `vite build` write an application of nidium: an NML file for each HTML page
(`dist/index.nml`), next to the ES modules, the stylesheets and the files Vite made. Everything Vite compiles for a
browser works: TypeScript, the single file components of Vue (`<script setup lang="ts">`, `<style scoped>`), JSX,
CSS imported by a module, pictures, and npm packages, CommonJS ones included (Vite makes ES modules of them: nidium
has no `require()`). It's how a React application runs on nidium, and the way to build anything that needs a
compiler. Its [README](../../../tools/vite-plugin-nidium/README.md) has the details: installation, options, what it
writes.

- [Setup](#setup)
- [Options](#options)
- [What the build is](#what-the-build-is)
- [Pitfalls](#pitfalls)

## Setup

The plugin isn't on npm: install it from the checkout of nidium.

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
/path/to/nidium/bin-linux/nidium dist/index.nml                          # Linux
```

While developing, `vite build --watch` with the `run: true` option starts nidium after each build (the executable
is the `nidium` option, `$NIDIUM`, or `nidium` in the `PATH`):

```sh
NIDIUM=/path/to/nidium/bin/nidium.app npx vite build --watch
```

The dev server of Vite (hot module replacement) doesn't work yet.

## Options

| Option | Default | |
|---|---|---|
| `width`, `height` | 1024, 768 | size of the window, in points (`<viewport>`) |
| `resizable` | `true` | the user can resize the window |
| `minWidth`, `minHeight` | 320, 240 | the smallest size the user can give it, in points (`<minsize>`): what the layout needs. On a smaller screen (a phone) the window is scaled down to fit |
| `nativeModules` | `[]` | the names of the [native modules](../native/native-modules.md) linked into the application: they stay imports for nidium |
| `orientation` | | `"landscape"` or `"portrait"` (`<orientation>`): where the screen turns (a phone), the only way the window does |
| `statusBar` | | `"dark"`, `"light"` (the color of its text) or `"hidden"`: the status bar of a phone (`<statusbar>`) |
| `titleBar` | | `"hidden"`: no title bar (`<titlebar>`), see [Getting started](first-application.md) |
| `windowButtons` | | with it, `[x, y]`: where the buttons of the window are (`<windowbuttons>`) |
| `title` | the `<title>` of the page | title of the window |
| `identifier` | | `<identifier>` of the NML file: set it if the application uses `private://` |
| `keepHtml` | `false` | keep `index.html` next to `index.nml` |
| `run` | `false` | start nidium after each build |
| `nidium` | `$NIDIUM`, then `nidium` | the executable for `run` |
| `args` | `[]` | more arguments for nidium |

## What the build is

- `index.html` becomes `dist/index.nml`: the `<title>` is the title of the window, the scripts are the
  `<assets>`, the stylesheets and the content of `<body>` are the `<layout>`, written as XML (elements closed,
  attributes quoted, `&nbsp;` as `&#160;`). The page is read as an application writes it, not as any page of the
  web: a `<p>` isn't closed by the next one.
- The entry is a module script, deferred as in a browser: it runs once the `<body>` is in the document, so it
  mounts the application at once.
- `base` is `"./"` (the files are found next to the NML file), `build.target` is `"esnext"` and
  `build.modulePreload` is off. What the configuration sets is kept.
- For `@vitejs/plugin-vue`, the plugin sets `hoistStatic: false`: the compiler of Vue would otherwise write the
  static parts of templates as HTML strings for `innerHTML`, which nidium reads as XML. Don't set it back.
- A Vite build is a production build: `process.env.NODE_ENV` is `"production"` in it.
- The modules of nidium (`import OS from "OS"`, `"DB"`, `"VM"`) stay imports in the build: nidium gives them when
  the application runs. Their types are in `vite-plugin-nidium/client`: add it to `compilerOptions.types` of
  `tsconfig.json` (`["vite/client", "vite-plugin-nidium/client"]`).

## Pitfalls

- The DOM of nidium is what React and Vue need, not a browser ([The standard DOM](../dom/overview.md)): no SVG, grid,
  floats, `z-index`, transforms, CSS animations nor transitions. A UI kit that relies on them looks wrong.
- `fetch`, `localStorage` and the other APIs listed in [Coming from the browser](from-the-browser.md) don't exist:
  bundling doesn't add them.
- Types are only removed by Vite, not checked: run `tsc --noEmit` (or `vue-tsc --noEmit`) yourself, as
  `tests/dom/run.sh targets` does.

Examples: `tests/dom/apps/react-todo` (React, JSX and TypeScript) and `tests/dom/apps/vue-sfc` (Vue single file
components in TypeScript), built and driven by `tests/dom/run.sh targets`. React and Vue on nidium:
[React and Vue](../dom/react-and-vue.md).
