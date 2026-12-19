---
title: Introduction
description: "JavaScript applications with their own window and their own GPU rendering engine."
---

# Introduction

nidium runs applications written in JavaScript, without a browser. It opens its own window and draws it with **its own
rendering engine**, on the GPU. There is no webview, and no widget of the system.

That engine was **built from scratch**, not cut out of a browser. nidium didn't start from Chrome or Firefox and remove
what applications don't need: it started from nothing, and each part was written for applications. First a window, an
event loop and a JavaScript engine, then canvases composed on the GPU, and the DOM came last, as a library on top of
them. Where a piece existed on its own, as a library, nidium uses it (V8 runs the JavaScript, Skia draws); what joins
them, and decides what runs and when, is nidium's own.

You write applications as you would for the web: HTML, CSS and modern JavaScript, with React or Vue if you like. You
also have what a browser doesn't give: the layers the DOM itself is made with, files, sockets, threads, [native
libraries](../native/write-native-code.md).

An application is a directory with an `.nml` file, which says what its window, its scripts and its layout are, and
nidium is the program that runs it.

## Below the DOM

In a browser, an interface is made of elements, and what makes them appear is out of reach: the layout, the text, the
composition of the window. When CSS can't do something, what is left is a `<canvas>`, where you start again from pixels.

In nidium the DOM is a library, written in JavaScript on top of native parts. Your application can use the same ones:

| | What it gives you |
|---|---|
| [Canvases](../graphics/canvas.md) | The window is a tree of canvases, composed on the GPU. Each has its place in a flexbox layout, its scrolling, its opacity and its mouse events. It shows what you draw in 2D, with WebGL or with WebGPU, or a box that nidium paints: a background, borders, shadows. What is behind it can be blurred, or go through your shader |
| [The display tree](../graphics/display.md) | Elements and texts with a style, without a document. nidium lays them out, paints them, and follows your changes, with no JavaScript to run at each frame |
| [Paragraphs](../graphics/text.md) | A rich text is an object. Ask it for its lines, the place of a character, the caret, or which letter is under the mouse: what an editor needs |

So you choose the level for each part of an application, and they share the same window. Take React for the settings,
canvases for a timeline where you decide what is drawn and when, a WebGPU scene in a `<canvas>` between the two. Or
write your own framework: nothing the DOM does is reserved to it.

## In control of the performance

There is no browser under your application: no page, no tabs, nothing that runs because the web needs it. One process
starts, and shows your window. It matters most where there is the least to spend, on a phone or on a small board:
memory, a processor that heats, a battery. The same small application, in nidium and in Electron, on the same Mac:

| | nidium | Electron 45 |
|---|---|---|
| From the launch to the first frame | 0.21 s | 0.26 s |
| Memory | 45 MB | 80 MB |
| Processes | 1 | 4 |
| Size, without the application | 100 MB | 250 MB |

But what counts most is what you can decide. A browser chooses for you what becomes a layer, what is kept in memory and
what is drawn again. Here it's yours: what is recorded and what is a texture, what is drawn at each frame, what goes to
another thread or to [native code](../native/write-native-code.md). The window is only drawn when something changed, and
on macOS only the parts that did.

The work follows what changes. In a page of a thousand elements where one moves at each frame, nidium uses 8.5% of a
core and Chrome 22%: it styles that element, and draws that part of the window. The styles are computed by Stylo,
the engine of Firefox, the layout, the text and the painting are native too, and none of it needs JavaScript to be
compiled, which a phone doesn't always allow.

That's why an application that uses these layers can go further than in a browser, or in what embeds one. It isn't
automatic: the DOM itself is JavaScript, and a thousand elements that all change at each frame cost a third more
than in Chrome. That's when you go below it. [Performance](../concepts/performance.md) has the numbers, and what to
do with them.

## What it's made of

Some of these libraries are the ones browsers use, taken on their own: nidium has no browser code between them.

| | |
|---|---|
| JavaScript | V8 15.9, the engine of Chrome: ES modules, `import()`, top-level `await`, WebAssembly (not on iOS) |
| 2D | Skia, on Metal (macOS) or OpenGL (Linux) |
| 3D | WebGL 1 and 2 through ANGLE, WebGPU through Dawn: the implementations of Chrome |
| Interfaces | a DOM with CSS, laid out with flexbox (Yoga), which runs React 19 and Vue 3 as npm has them |
| Text | paragraphs shaped by HarfBuzz: any script, any direction, emojis |
| Audio and video | FFmpeg, and an audio graph whose nodes can be written in JavaScript |
| Network | HTTP, WebSocket and raw sockets, clients and servers, with TLS |
| Cryptography | the Web Crypto API of browsers ([`crypto.subtle`](../../api/crypto.md)): AES, RSA, ECDSA and ECDH, Ed25519, X25519, HMAC, SHA, PBKDF2, HKDF, on OpenSSL |

## What it isn't

nidium isn't a browser: it doesn't aim to display the pages of the web. Its DOM and its CSS have what applications made
with React and Vue need. There is no grid, no `fetch()`, and the markup is XML.
[Coming from the browser](from-the-browser.md) lists what differs, and what to use instead.

It's also a work in progress. Phones are the goal; today nidium runs on macOS and Linux. macOS on Apple Silicon is
the main platform, Linux has less (no WebGPU, WebGL 1 only).

## With an agent

These guides are written for people and for agents: each page says what exists, what it costs, and what doesn't exist.
Give your agent [llms.txt](https://www.nidium.org/llms.txt), the list of the pages, or
[llms-full.txt](https://www.nidium.org/llms-full.txt), all of them in one file. Each page is also a markdown file: see
its "Copy page" button.

An application can be run and checked without showing anything: `NIDIUM_HIDDEN_WINDOW=1` hides its window, which is
still drawn and can be read back.

## Where to go next

1. [Build nidium](../misc/building.md).
2. [Your first application](first-application.md): an application in an NML file, and what runs when.
3. [React and Vue](../dom/react-and-vue.md), or [Canvas](../graphics/canvas.md).
4. [How nidium is designed](../concepts/architecture.md), to know what is cheap and what isn't.
