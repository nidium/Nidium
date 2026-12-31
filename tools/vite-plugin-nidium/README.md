# @nidium/vite-plugin

Builds a [Vite](https://vite.dev) application into an application of nidium: `vite build` writes an NML file
(`dist/index.nml`) next to the ES modules, the stylesheets and the files Vite made. Everything Vite compiles works
as it does for a browser: TypeScript, the single file components of Vue (`<template>`, `<script setup lang="ts">`,
`<style scoped>`), JSX, CSS imported by a module, pictures imported or referenced by the CSS, npm packages
(CommonJS ones included: Vite makes ES modules of them, nidium has no `require()`).

## Use

[nidium](https://www.nidium.org) has to be installed too. With a checkout of nidium, the plugin can come from it: `npm install --save-dev /path/to/nidium/tools/vite-plugin-nidium`.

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
/path/to/nidium/bin-linux/nidium dist/index.nml                          # Linux
nidium dist\index.nml                                                    # Windows, once installed
```

With `run: true` nidium is started with the dev server, and what changes is replaced while it runs (hot module
replacement). The executable is the `nidium` option, or `$NIDIUM`, or `nidium` in the `PATH` (`nidium.app` is accepted
on macOS).

```sh
NIDIUM=/path/to/nidium/bin/nidium.app npx vite
```

`vite build` starts it too with `run: true`, and `vite build --watch` starts it again after each build.

## Options

| Option | Default | |
|---|---|---|
| `width`, `height` | 1024, 768 | size of the window, in points |
| `resizable` | `true` | the user can resize the window |
| `minWidth`, `minHeight` | 320, 240 | the smallest size the user can give it, in points: what the layout needs. On a smaller screen (a phone) the window is scaled down to fit |
| `nativeModules` | `[]` | the names of the native modules linked into the application: they stay imports for nidium (see the guide of native modules) |
| `orientation` | | `"landscape"` or `"portrait"`: where the screen turns (a phone), the only way the window does |
| `statusBar` | | `"dark"` or `"light"` (the color of its text) or `"hidden"`: the status bar of a phone from the start (`window.statusBarText` changes it) |
| `titleBar` | | `"hidden"`: no title bar, the page fills the window and the buttons of the system stay over it (macOS, Windows). The window is moved from what has `app-region: drag` in CSS |
| `windowButtons` | | with `titleBar: "hidden"`, `[x, y]`: the left of the first button and their top, in points (macOS) |
| `corners` | | `"square"`: the corners of the window aren't rounded (macOS) |
| `title` | the `<title>` of the page | title of the window |
| `identifier` | | `<identifier>` of the NML file |
| `icon` | `icon.png`, if it's there | `<icon>` of the NML file: the icon of the application, a file of `public/` |
| `documents` | | the files the application opens, `[{ extension, name, icon, type }]` (`<document>`), for `nidium build` on macOS |
| `keepHtml` | `false` | keep `index.html` next to `index.nml` |
| `run` | `false` | start nidium with the dev server, or after each build |
| `nidium` | `$NIDIUM`, then `nidium` | the executable for `run` |
| `args` | `[]` | more arguments for nidium |

## What it does

- Each HTML page that is built becomes an NML file of the same name (`html.js`): `<title>` is the title of the
  window, the scripts are the `<assets>` (a module script there waits until the layout is made, as in a
  browser), and the stylesheets and the content of `<body>` are the `<layout>`, written as XML: nidium reads
  its applications with an XML parser, and has no parser of HTML. Elements without end tag are closed
  (`<br/>`), every attribute has a quoted value, the references XML doesn't know are numbers (`&nbsp;` is
  `&#160;`). An `index.html` is read as an application writes it, not as any page of the web: a `<p>` isn't
  closed by the next one.
- `base` is `"./"`: the files are found next to the NML file. `build.target` is `"esnext"` (V8 has
  everything), and `build.modulePreload` is off (the modules are files of the disk). The ones the
  configuration sets are kept.
- The modules of nidium itself (`import DB from "DB"`, `"VM"`) aren't packages of npm: they stay
  imports in the build, nidium gives them when the application runs. `@nidium/vite-plugin/client` has their
  types: `"types": ["vite/client", "@nidium/vite-plugin/client"]` in the `compilerOptions` of `tsconfig.json`.
- The compiler of Vue writes the parts of a template that never change as HTML strings given to `innerHTML`,
  which nidium reads as XML (`<br>` isn't): the plugin sets `hoistStatic: false` for `@vitejs/plugin-vue`, so that
  every node is created one by one, unless the configuration says otherwise.

## The dev server

- `/index.nml` is made from `index.html` each time it's asked, with what the plugins add to the page (the client of
  Vite). nidium runs it from there: `nidium http://127.0.0.1:5173/index.nml`. A browser can still open the page.
- `dev.js` displays the errors: the overlay of Vite is a custom element, which nidium doesn't have.
- An import of a module of nidium (`DB`, `VM`, `nativeModules`) is given by the server as a module that imports it.
- `server.host` is `127.0.0.1` unless the configuration says otherwise: `localhost` can be `::1` alone, and nidium only
  has IPv4.
- When the configuration changes, Vite starts its server again: nidium stays, and loads the page again once the server
  is there.

## What nidium doesn't have

What the DOM of nidium is ([its guide](https://github.com/nidium/Nidium/blob/master/docs/guide/dom/overview.md)): the DOM and the CSS that React and Vue need, not a browser. No grid,
no floats, no `z-index`.

## Tests

`node --test tools/vite-plugin-nidium/test` checks the NML that is written. `tests/dom/run.sh targets` builds
`tests/dom/apps/react-todo` (React with JSX and TypeScript) and `tests/dom/apps/vue-sfc` (Vue, single file
components in TypeScript) with it, and drives them in nidium. `tests/dom/run.sh dev` changes an application while the dev
server gives it.
