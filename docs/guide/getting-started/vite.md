---
title: Building with Vite
---

# Building with Vite

The Vite plugin of nidium, `@nidium/vite-plugin`, makes `vite build` write a nidium application: an NML file for each HTML page
(`dist/index.nml`), next to the ES modules, the stylesheets and the other files Vite makes. Everything Vite
compiles for a browser works: TypeScript, Vue single file components (`<script setup lang="ts">`,
`<style scoped>`), JSX, CSS imported by a module, images, and npm packages, including CommonJS packages (Vite turns
them into ES modules, since nidium has no `require()`). Use it for a React application, or for anything that needs
a compiler. Its [README](../../../tools/vite-plugin-nidium/README.md) has the details: installation, options,
output.

- [Setup](#setup)
- [Develop with hot reload](#develop-with-hot-reload)
- [Options](#options)
- [What the build is](#what-the-build-is)
- [Pitfalls](#pitfalls)

## Setup

```sh
npm create vite@latest my-app -- --template vue-ts     # or react-ts, vanilla-ts...
cd my-app
npm install
npm install --save-dev @nidium/vite-plugin
```

`vite.config.ts`:

```ts
import { defineConfig } from "vite";
import vue from "@vitejs/plugin-vue";
import nidium from "@nidium/vite-plugin";

export default defineConfig({
    plugins: [vue(), nidium({ width: 1024, height: 768 })]
});
```

```sh
npx vite build
/path/to/nidium/bin/nidium.app/Contents/MacOS/nidium dist/index.nml     # macOS
/path/to/nidium/bin/nidium dist/index.nml                                # Linux
nidium dist\index.nml                                                    # Windows, once installed
```

## Develop with hot reload

With the `run: true` option, Vite's dev server opens your application in nidium. When you save a file, the change
shows in the window without restarting the application:

```ts
plugins: [vue(), nidium({ width: 1024, height: 768, run: true })]
```

```sh
NIDIUM=/path/to/nidium/bin/nidium.app npx vite
```

The executable is the `nidium` option, `$NIDIUM`, or `nidium` in the `PATH` (where the Windows installer puts it). Without `run`, Vite prints a URL that you
can open yourself: `nidium http://127.0.0.1:5173/index.nml`.

- A change to a stylesheet or to the template of a Vue component keeps the state of the application. A change to the
  script of a Vue component restarts that component only. For React, add `@vitejs/plugin-react` to the plugins: a
  component you change keeps its state. Without it, each change loads the application again.
- When a module can't be replaced, the application is loaded again in the same window, which keeps its size.
- When a file doesn't compile, the error covers the application until you fix it.
- The application comes from a server, not from the disk: `location.href` is an `http://` URL, and so are relative
  paths.
- The dev server listens on `127.0.0.1`, because nidium only connects to IPv4 addresses. If your configuration sets
  `server.host`, that value is kept.

`vite build --watch` also works with `run: true`: it writes the files of the build and restarts nidium after each one.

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
| `windowButtons` | | with `titleBar`, the position of the window's buttons on macOS, `[x, y]` (`<windowbuttons>`) |
| `corners` | | `"square"`: the corners of the window aren't rounded, on macOS (`<corners>`) |
| `title` | the `<title>` of the page | window title |
| `identifier` | | `<identifier>` of the NML file: set it if the application uses `private://` |
| `icon` | `icon.png`, if it's there | `<icon>` of the NML file: the icon of the application, a file of `public/` |
| `documents` | | the files the application opens, `[{ extension, name, icon, type }]` (`<document>`), for `nidium build` on macOS: see [Its documents](macos.md#its-documents) |
| `keepHtml` | `false` | keep `index.html` next to `index.nml` |
| `run` | `false` | start nidium with the dev server, or after each build |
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
- nidium's own modules (`import DB from "DB"`, `"VM"`) and [the ones of Node.js it has](../system/modules.md#the-modules-of-nodejs) stay as imports in the build: nidium provides them
  when the application runs. Their types are in `@nidium/vite-plugin/client`: add it to `compilerOptions.types` in
  `tsconfig.json` (`["vite/client", "@nidium/vite-plugin/client"]`).

## Pitfalls

- nidium's DOM covers the needs of frameworks like React and Vue, not everything a browser does ([The standard
  DOM](../dom/overview.md)). There is no grid, no floats and no `z-index`. A
  UI kit that relies on them looks wrong.
- The APIs listed as missing in [Coming from the browser](from-the-browser.md) (`XMLHttpRequest`, IndexedDB...) don't exist:
  bundling doesn't add them.
- Vite removes types without checking them: run `tsc --noEmit` (or `vue-tsc --noEmit`) yourself, as
  `tests/dom/run.sh targets` does.

Examples: `tests/dom/apps/react-todo` (React, JSX and TypeScript) and `tests/dom/apps/vue-sfc` (Vue single file
components in TypeScript), built and driven by `tests/dom/run.sh targets`. See also [React and
Vue](../dom/react-and-vue.md), which has the options that [Solid and Svelte](../dom/react-and-vue.md#other-frameworks) need.
