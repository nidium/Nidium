---
title: Introduction to nidium
description: "JavaScript applications without a browser: a GPU rendering engine, a DOM, CSS, layout, audio, video and network."
---

# Introduction

nidium started in 2012 with a simple goal: run UI applications written in JavaScript, without a browser. It
draws them with **its own GPU rendering engine**, and has its own DOM and its own network library. There is no webview,
and there are no system widgets.

That engine was **built from scratch**, not cut out of a browser. Nidium didn't start from an existing browser engine.

To put it simply, nidium aims to expose something close to web technology, but in an easily hackable environment.

We're not trying to copy the web. Think of it as a sandbox where you can quickly prototype new things, without
depending on Blink or WebKit (as Electron does, for example). This lets us add all sorts of optimizations and
non-standard features. And nidium is a single executable, with its dependencies built in: about 72 MB on macOS (26 MB
compressed).

nidium also aims to run on a wide range of devices, and our short-term goal is low-power ones: phones, the Raspberry
Pi...

You write applications as you would for the web: HTML, CSS and modern JavaScript, with React, Vue, Solid, Svelte or
the framework of your choice. Libraries such as [three.js](../graphics/webgpu.md#threejs) run unmodified too. You also
get what a browser doesn't offer: the layers the DOM itself is built on, files, sockets, threads,
[native libraries](../native/write-native-code.md) and much more.

An application is a directory with an `.nml` file, which describes its window, scripts and layout. nidium is the
program that runs it. You can then export your application as a desktop or a [mobile](ios.md) application.

## Below the DOM

In a browser, an interface is made of elements, and the machinery that displays them is out of reach: the layout,
the text, the composition of the window. When CSS can't do something, you are left with a `<canvas>`, where you
start again from pixels.

In nidium the DOM is a library, written in JavaScript on top of native parts. Your application can use the same
parts:

| | What you get |
|---|---|
| [Canvases](../graphics/canvas.md) | The window is a tree of canvases, composed on the GPU. Each has its place in a flexbox layout, its scrolling, its opacity and its mouse events. It shows your drawing (2D, WebGL or WebGPU), or a box that nidium paints: a background, borders, shadows. The content behind it can be blurred, or go through your shader |
| [The display tree](../graphics/display.md) | Styled elements and texts, without a document. nidium lays them out, paints them, and follows your changes, with no JavaScript to run at each frame |
| [Paragraphs](../graphics/text.md) | A rich text is an object. Ask it for its lines, the position of a character, the caret, or the letter under the mouse: everything an editor needs |

So you choose the level for each part of an application, and they share the same window. Use React for the
settings, canvases for a timeline where you decide what is drawn and when, a WebGPU scene in a `<canvas>` between
the two. Or write your own framework: your framework can do everything the DOM does.

## In control of the performance

There is no browser under your application: no page, no tabs, nothing that runs because the web needs it. One
process starts, and shows your window. It matters most on a phone or a small board, where resources are limited:
memory, a processor that heats, a battery.

But the biggest difference is how much you can decide. A browser chooses for you what becomes a layer, what stays
in memory and what is drawn again. Here you choose what is recorded and what is a texture, what is drawn at each
frame, and what goes to another thread or to [native code](../native/write-native-code.md). The window is only
drawn when something changed, and on macOS and Windows only the parts that did.

The amount of work depends on what changes. In a page of a thousand elements where one moves at each frame, at 120
frames a second, nidium uses about 14% of a core and Chrome about 38%: it styles that element, and draws that part
of the window. The styles are computed by Stylo, Firefox's engine. The layout, the text and the painting are native
too, and none of it needs compiled JavaScript, which a phone doesn't always allow.
[Performance](../concepts/performance.md) has the numbers.

## What it's made of

Browsers use some of these libraries too. nidium takes them on their own, with no browser code between them.

| | |
|---|---|
| JavaScript | V8, Chrome's engine: ES modules, `import()`, top-level `await`, WebAssembly (not on iOS) |
| 2D | Skia, on Metal (macOS), Direct3D 11 (Windows) or OpenGL (Linux) |
| 3D | WebGL 1 and 2 through ANGLE, WebGPU through Dawn: Chrome's implementations. three.js runs unmodified, with its WebGPU renderer |
| Interfaces | nidium's own DOM, which runs React, Vue and similar frameworks unmodified |
| CSS | Stylo, Firefox's style engine |
| Layout and composition | nidium's own, with Yoga (the flexbox engine of React Native) to compute flexboxes |
| Text | paragraphs shaped by HarfBuzz: any script, any direction, emojis |
| Audio and video | FFmpeg to decode, Cubeb (Firefox's audio library) for the sound output, and an audio graph whose nodes can be written in JavaScript |
| Network and event loop | [libapenetwork](https://github.com/nidium/libapenetwork), our own library: HTTP, WebSocket and raw sockets, clients and servers, with TLS |
| Cryptography | the Web Crypto API of browsers ([`crypto.subtle`](../../api/crypto.md)): AES, RSA, ECDSA and ECDH, Ed25519, X25519, HMAC, SHA, PBKDF2, HKDF, on OpenSSL |

## What it isn't

nidium isn't a browser: it doesn't aim to display web pages. Its DOM and its CSS cover the needs of applications
made with frameworks such as React and Vue. There is no grid, and the markup is XML.
[Coming from the browser](from-the-browser.md) lists the differences, and what to use instead.

It's also a work in progress. macOS on Apple Silicon is the main platform. Windows 11 has the same graphics, audio and video, but no notifications, tray icon or file drops yet. Linux supports less (no WebGPU, WebGL 1
only). Phones are the goal: [iPhones and iPads](ios.md) work today, Android doesn't yet.

## With an agent

These guides are written for people and for agents: each page explains what exists, what it costs, and what doesn't
exist. Give your agent [llms.txt](https://www.nidium.org/llms.txt), the list of the pages, or
[llms-full.txt](https://www.nidium.org/llms-full.txt), all of them in one file. Each page is also a markdown file:
see its "Copy page" button.

You can run and check an application without showing anything: `NIDIUM_HIDDEN_WINDOW=1` hides its window, which is
still drawn and can be read back.

## Where to go next

1. [Install nidium](installing.md).
2. [Your first application](first-application.md): write an application in an NML file, and learn what runs when.
3. [Three ways to build an interface](../tutorial/three-ways.md): a card, a layout and a list, with canvases, the
   display tree and the DOM.
4. [React, Vue and other frameworks](../dom/react-and-vue.md), or [Canvas](../graphics/canvas.md).
5. [How nidium is designed](../concepts/architecture.md), to learn what is cheap and what isn't.
