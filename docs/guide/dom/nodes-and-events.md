---
title: Nodes and events
---

# Nodes and events

This page shows how to find and change elements from a script, and how to react to the user. It's the DOM you know
from the web, so it focuses on the few differences. Every class and every function is in the [API
reference](../../api/dom/document.md).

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

Changes show up at the next frame: everything a script changed is drawn together.

Live lists (`children`, `childNodes`, `getElementsByClassName()`) are rebuilt when you read them after a change. In a
loop, read them once:

```js
const rows = list.children;                  // not list.children[i] at each turn
for (const row of [...rows]) update(row);
```

See [`Document`](../../api/dom/document.md), [`Element`](../../api/dom/element.md),
[`HTMLElement`](../../api/dom/htmlelement.md), and the supported [selectors](../../api/dom/selectors.md).

## Markup is XML

nidium has no HTML parser. It reads the `<layout>` of an application and `innerHTML` as XML, which is stricter:

| Write | Not |
|---|---|
| `<br/>`, `<img src="a.png"/>` | `<br>`, `<img src="a.png">` |
| `<input disabled="disabled"/>` | `<input disabled>` |
| `class="done"` | `class=done` |
| `&amp;`, `&lt;`, `&#160;` | `&nbsp;`, `&eacute;` |

```js
list.innerHTML = '<li class="done">milk</li><li>bread &amp; butter</li>';
```

Markup that isn't well formed throws a `SyntaxError`. Whitespace alone between two tags is dropped. An HTML entity
such as `&nbsp;` doesn't throw: it's displayed as written.

React and Vue make their nodes one by one, so this only matters for `dangerouslySetInnerHTML`, `v-html`, and
[Vue templates](react-and-vue.md#vue-without-a-build) compiled elsewhere.

## Listening to events

```js
list.addEventListener("click", (event) => {
    const row = event.target.closest("li");
    if (row) row.classList.toggle("done");
});
```

Events go down to their target and back up, as on the web, with the same options (`once`, `capture`, `signal`).
Setting `element.onclick = fn` works too. An `onclick="…"` attribute does nothing, because it isn't compiled.

An element's default action runs after the listeners, unless one of them calls `preventDefault()`: a box is checked, a
form is submitted, a label clicks its control. A link does nothing, as there are no pages to go to.

See [`EventTarget`](../../api/dom/eventtarget.md) and [`Event`](../../api/dom/event.md), which lists the event
classes.

## The mouse

Each mouse event comes twice, as on the web: `pointerdown` then `mousedown`, `pointermove` then `mousemove`. Use
either.

To drag something, follow the mouse on the document once the button is down, so that the drag continues outside the
element:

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

While a button is held, you keep getting the mouse's moves and its release even outside the window, with their real
position (`clientX` is then negative, or larger than the window). Dragging a scroll bar works the same way.

Two things differ from a browser:

- **Canceling `wheel` doesn't stop the scrolling**: nidium scrolls the boxes itself.
- There is no drag and drop.

`element.setPointerCapture(event.pointerId)` (in a `pointerdown`) sends that pointer's events to the element wherever
the pointer goes, until it's lifted or you call `releasePointerCapture()`. The mouse events, the hover and the `click`
follow it: a button that is dragged by its parent isn't clicked. Use it for a slider, a knob, or anything
that is dragged. `gotpointercapture` and `lostpointercapture` fire when the capture starts and ends.

See [`MouseEvent`](../../api/dom/mouseevent.md).

## Fingers

On a touch screen (a phone, a touch display on Windows or Linux) each finger is a separate pointer. It fires `pointerdown`,
`pointermove` and `pointerup` with `pointerType: "touch"`, its own `pointerId`, and `isPrimary` set for the first
finger. A finger's pointer events go to the element it came down on, wherever it moves. The web's touch events fire
too (`touchstart`, `touchmove`, `touchend`, `touchcancel`, with `touches` and `changedTouches`), and the first finger
is also the mouse, so a page made for the mouse works: `mousedown`, `mouseup` and `click` come after the touches of a
tap, as in a browser.

- Dragging a finger on a scrolling box scrolls it: the pointer gets `pointercancel` (nothing is clicked), and the
  touch events continue.
- `preventDefault()` on `touchstart` reserves the finger for you: it scrolls nothing, and fires no mouse events. On
  `touchmove`, it only prevents scrolling. `touch-action: none` does the same for an element (a canvas that is drawn
  on, a slider), and `pan-x` or `pan-y` allows scrolling along that axis only. A finger that moves along the other
  axis drags, and its pointer events continue (a carousel that swipes sideways in a list that scrolls up and down).
  The element's value is combined with its parents' values, as in browsers.
- A finger that stays down half a second without moving fires `contextmenu`, and its release clicks nothing. This
  doesn't apply to text fields, where the system shows its magnifier.
- A finger that comes down on a box that is still scrolling stops it, and presses nothing.
- A tap sets the focus when the finger is lifted, as phones do, not when it comes down. A finger that scrolls doesn't
  focus the field it started on, or take the focus (and the keyboard) away from the field being typed in.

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

`keydown` tells you which key was pressed, as named on a US keyboard, whatever layout the user has. The typed text
comes in `keypress`, and in the `input` event of a field.

A test can simulate the user by firing events on the native window:

```js
window.fireEvent("keydown", { keyCode: 13 });
window.fireEvent("keyup", { keyCode: 13 });
window.fireEvent("keypress", { char: "a" });
```

See [`KeyboardEvent`](../../api/dom/keyboardevent.md), and [Forms and focus](forms-and-focus.md) for typing in a
field.

## The window

`window` has the web's members (`matchMedia()`, `getComputedStyle()`, `location`...) and nidium's own (its size, its
title, its dialogs):

```js
window.title = "Notes";
window.setSize(900, 600);
window.addEventListener("resize", () => console.log(innerWidth, innerHeight));
```

Two web constructors take the name of a nidium class: `new Image()` creates an `<img>`, and `new Audio()` an
`<audio>`. The audio graph is still available through `Audio.getContext()`.

See the members that come from [the DOM](../../api/dom/window.md) and from [nidium](../../api/window.md).

## Errors

An uncaught exception, or an unhandled promise rejection, fires an event on the window, then is written to the
console:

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

| Not supported | Use instead |
|---|---|
| `XMLHttpRequest` | [`fetch()`](../../api/globals.md#fetch), [`HTTP`](../../api/http.md) |
| `indexedDB` | [`DB`](../../api/db.md), [`File`](../../api/file.md) |
| `Worker` | [`Thread`](../../api/thread.md) |
| `getClientRects()` | [`getBoundingClientRect()`](../../api/dom/element.md#getboundingclientrect) |
| `ResizeObserver` | the window's `resize` event |
| `MutationObserver`, `IntersectionObserver` | |
| `document.elementFromPoint()`, `Range`, `getSelection()` | |
| `confirm()`, `prompt()`, `dialog.showModal()` | your own element |
| `FormData`, `Blob`, `EventSource`, `BroadcastChannel` | |
| `OffscreenCanvas`, `createImageBitmap()` | a `<canvas>` that isn't in the document |
| `DOMParser`, `XMLSerializer` | `innerHTML` |
| custom elements, shadow DOM | the components of your framework |
