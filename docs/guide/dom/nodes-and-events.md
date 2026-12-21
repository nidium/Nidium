---
title: Nodes and events
---

# Nodes and events

How a script finds and changes what is displayed, and how it knows what the user does. It's the DOM of the web: what
you know works, and this page is about the few things that differ. Every class and every function is in the
[API reference](../../api/dom/document.md).

- [Finding and changing elements](#finding-and-changing-elements)
- [Markup is XML](#markup-is-xml)
- [Listening to events](#listening-to-events)
- [The mouse](#the-mouse)
- [Fingers](#fingers)
- [The keyboard](#the-keyboard)
- [The window](#the-window)
- [Errors](#errors)
- [What isn't there](#what-isnt-there)

## Finding and changing elements

```js
const list = document.querySelector("#list");

const item = document.createElement("li");
item.textContent = "Milk";
item.classList.add("new");
item.dataset.id = 12;
list.append(item);

list.querySelector(".done")?.remove();
```

A change is displayed at the next frame: all the ones a script makes are drawn at once.

The lists that follow the document (`children`, `childNodes`, `getElementsByClassName()`) are made again when they are
read after a change. In a loop, read them once:

```js
const rows = list.children;                  // not list.children[i] at each turn
for (const row of [...rows]) update(row);
```

See [`Document`](../../api/dom/document.md), [`Element`](../../api/dom/element.md),
[`HTMLElement`](../../api/dom/htmlelement.md), and the [selectors](../../api/dom/selectors.md) that are understood.

## Markup is XML

nidium has no HTML parser. The `<layout>` of an application and `innerHTML` are read as XML, which is stricter:

| Write | Not |
|---|---|
| `<br/>`, `<img src="a.png"/>` | `<br>`, `<img src="a.png">` |
| `<input disabled="disabled"/>` | `<input disabled>` |
| `class="done"` | `class=done` |
| `&amp;`, `&lt;`, `&#160;` | `&nbsp;`, `&eacute;` |

```js
list.innerHTML = '<li class="done">milk</li><li>bread &amp; butter</li>';
```

Markup that isn't well formed throws a `SyntaxError`. Spaces alone between two tags are dropped. An HTML entity
such as `&nbsp;` doesn't throw: it's displayed as it is written.

React and Vue make their nodes one by one, so this only matters for `dangerouslySetInnerHTML`, `v-html`, and
[Vue templates](react-and-vue.md#vue-without-a-build) compiled elsewhere.

## Listening to events

```js
list.addEventListener("click", (event) => {
    const row = event.target.closest("li");
    if (row) row.classList.toggle("done");
});
```

Events go down to their target and back up, as on the web, with the same options (`once`, `capture`, `signal`). Setting
`element.onclick = fn` works too. An `onclick="…"` attribute does nothing: it isn't compiled.

What an element does by itself comes after the listeners, unless one of them calls `preventDefault()`: a box is
checked, a form is submitted, a label clicks its control. A link does nothing, as there are no pages to go to.

See [`EventTarget`](../../api/dom/eventtarget.md) and [`Event`](../../api/dom/event.md), which lists the classes of
events.

## The mouse

Each event of the mouse comes twice, as on the web: `pointerdown` then `mousedown`, `pointermove` then `mousemove`. Use
either.

To drag something, follow the mouse on the document once the button is down, so that it goes on outside of the element:

```js
handle.addEventListener("pointerdown", (down) => {
    const start = parseFloat(handle.style.left) || 0;
    const controller = new AbortController();
    const { signal } = controller;

    document.addEventListener("pointermove", (move) => {
        handle.style.left = `${start + move.clientX - down.clientX}px`;
    }, { signal });
    document.addEventListener("pointerup", () => controller.abort(), { signal });
});
```

While the button is held the mouse is the window's: its moves and its release still come when it is out of the
window, with the place they have (`clientX` is then negative, or larger than the window). A scroll bar that is
dragged goes on the same way.

Two things differ from a browser:

- **Canceling `wheel` doesn't stop the scrolling**: nidium scrolls the boxes itself.
- There is no drag and drop.

`element.setPointerCapture(event.pointerId)` (in a `pointerdown`) sends the pointer events of that pointer to the
element wherever the pointer goes, until it's lifted or `releasePointerCapture()`: a slider, a knob, what is dragged.
`gotpointercapture` and `lostpointercapture` tell it.

See [`MouseEvent`](../../api/dom/mouseevent.md).

## Fingers

On a touch screen (a phone, a touch display on Linux) each finger is a pointer of its own: `pointerdown`,
`pointermove`, `pointerup` with `pointerType: "touch"`, a `pointerId` for each finger, and `isPrimary` for the first
one. A finger's pointer events go to what it came down on, wherever it moves. The touch events of the web come too
(`touchstart`, `touchmove`, `touchend`, `touchcancel`, with `touches` and `changedTouches`), and the first finger is
also the mouse, so a page made for the mouse works: `mousedown`, `mouseup` and `click` come after the touches of a
tap, as in a browser.

- A finger that drags what scrolls scrolls it: its pointer gets `pointercancel` (nothing is clicked), its touch
  events go on.
- `preventDefault()` on `touchstart` keeps the finger: it scrolls nothing, and makes no mouse. On `touchmove`, it
  keeps it from scrolling. `touch-action: none` does the same for an element (a canvas that is drawn on, a slider),
  and `pan-x` or `pan-y` lets it scroll along that axis only: a finger that goes along the other one drags, and
  its pointer events go on (a carousel that swipes sideways in a list that scrolls up and down). The element's
  value and the ones of its parents count together, as in browsers.
- A finger that stays down half a second without moving fires `contextmenu`, and its release clicks nothing (not in
  a text field, where the system shows its magnifier).
- A finger that comes down on what still scrolls stops it, and presses nothing.
- A finger gives the focus when it's lifted from a tap, as on the phones, not when it comes down: one that scrolls
  doesn't focus the field it started on, nor takes the focus (and the keyboard) from the field typed in.

```js
const fingers = new Map();

pad.style.touchAction = "none";
pad.addEventListener("pointerdown", (event) => fingers.set(event.pointerId, [event.clientX, event.clientY]));
pad.addEventListener("pointermove", (event) => fingers.has(event.pointerId) && fingers.set(event.pointerId, [event.clientX, event.clientY]));
pad.addEventListener("pointerup", (event) => fingers.delete(event.pointerId));
```

## The keyboard

Keys go to the element that has [the focus](forms-and-focus.md#the-focus), or to the body, then up to the window:

```js
window.addEventListener("keydown", (event) => {
    if (event.key == "Escape") closePanel();
});
```

`keydown` is about the key, not about the text: its `key` is the one of a US keyboard, whatever the user has. The text
that is typed comes in `keypress`, and in the `input` event of a field.

A test can be the user, with the events of the native window:

```js
window.fireEvent("keydown", { keyCode: 13 });
window.fireEvent("keyup", { keyCode: 13 });
window.fireEvent("keypress", { char: "a" });
```

See [`KeyboardEvent`](../../api/dom/keyboardevent.md), and [Forms and focus](forms-and-focus.md) for what is typed in a
field.

## The window

`window` is the one of the web (`matchMedia()`, `getComputedStyle()`, `location`...) and the one of nidium (its size,
its title, its dialogs) at once:

```js
window.title = "Notes";
window.setSize(900, 600);
window.addEventListener("resize", () => console.log(innerWidth, innerHeight));
```

Two constructors of the web take the name of a class of nidium: `new Image()` makes an `<img>`, and `new Audio()` an
`<audio>`. The audio graph is still there, as `Audio.getContext()`.

See what [the DOM](../../api/dom/window.md) and [nidium](../../api/window.md) give it.

## Errors

An exception nobody caught, or a promise nobody handles, is an event of the window, then a line on the console:

```js
window.addEventListener("error", (event) => {
    showBanner(event.message);
    event.preventDefault();          // not on the console
});
window.addEventListener("unhandledrejection", (event) => {
    showBanner(String(event.reason));
});
```

## What isn't there

| Not there | Use |
|---|---|
| `XMLHttpRequest` | [`fetch()`](../../api/globals.md#fetch), [`HTTP`](../../api/http.md) |
| `localStorage`, `indexedDB` | [`DB`](../../api/db.md), [`File`](../../api/file.md) |
| `Worker` | [`Thread`](../../api/thread.md) |
| `getBoundingClientRect()`, `offsetWidth`... | [`clientWidth`](../../api/dom/element.md#clientwidth) and the like, from the last layout |
| `ResizeObserver` | the `resize` event of the window |
| `MutationObserver`, `IntersectionObserver` | |
| `document.elementFromPoint()`, `Range`, `getSelection()` | |
| `confirm()`, `prompt()`, `dialog.showModal()` | an element of yours |
| `FormData`, `Blob`, `EventSource`, `BroadcastChannel` | |
| `OffscreenCanvas`, `createImageBitmap()` | a `<canvas>` that isn't in the document |
| `DOMParser`, `XMLSerializer` | `innerHTML` |
| custom elements, shadow DOM | the components of React or Vue |
