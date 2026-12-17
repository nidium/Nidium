---
title: Introduction
description: "JavaScript applications with their own window and their own GPU rendering engine."
---

# Introduction

nidium runs applications written in JavaScript, without a browser. It opens its own window and draws it with **its own
rendering engine**, on the GPU. There is no webview, and no widget of the system.

You write applications as you would for the web: HTML, CSS and modern JavaScript, with React or Vue if you like. Or you
draw everything yourself, on canvases with 2D, WebGL or WebGPU contexts. Either way you also have what a browser
doesn't give: files, sockets, servers, threads, native libraries.

There are two executables:

- **nidium** runs `.nml` files: an application with a window;
- **nidium-server** runs `.js` files, without a window: servers, tools, network services.

## What it's made of

| | |
|---|---|
| JavaScript | SpiderMonkey 153, the engine of Firefox: ES modules, `import()`, top-level `await`, WebAssembly |
| 2D | Skia, on Metal (macOS) or OpenGL (Linux) |
| 3D | WebGL 1 and 2 through ANGLE, WebGPU through Dawn: the implementations of Chrome |
| Interfaces | a DOM with CSS, laid out with flexbox (Yoga), which runs React 19 and Vue 3 as npm has them |
| Text | paragraphs shaped by HarfBuzz: any script, any direction, emojis |
| Audio and video | FFmpeg, and an audio graph whose nodes can be written in JavaScript |
| Network | HTTP, WebSocket and raw sockets, clients and servers, with TLS |

## What it isn't

nidium isn't a browser: it doesn't aim to display the pages of the web. Its DOM and its CSS have what applications made
with React and Vue need. There is no grid, no `fetch()`, and the markup is XML.
[Coming from the browser](from-the-browser.md) lists what differs, and what to use instead.

It's also a work in progress. macOS on Apple Silicon is the main platform. Linux builds and runs, with less (no
WebGPU, WebGL 1 only). There is no version for Windows nor for phones.

## With an agent

These guides are written for people and for agents: each page says what exists, what it costs, and what doesn't exist.
Give your agent [llms.txt](https://www.nidium.org/llms.txt), the list of the pages, or
[llms-full.txt](https://www.nidium.org/llms-full.txt), all of them in one file. Each page is also a markdown file: see its
"Copy page" button.

An application can be run and checked without showing anything: `NIDIUM_HIDDEN_WINDOW=1` hides its window, which is
still drawn and can be read back.

## Where to go next

1. [Build nidium](../misc/building.md).
2. [Your first application](first-application.md): an application in an NML file, and what runs when.
3. [React and Vue](../dom/react-and-vue.md), or [Canvas](../graphics/canvas.md).
4. [How nidium is designed](../concepts/architecture.md), to know what is cheap and what isn't.
