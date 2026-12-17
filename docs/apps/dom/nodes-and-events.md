# Nodes, markup, selectors and events

What a script of a standard application finds in `document` and `window`: the node classes, attributes, markup
(`innerHTML` is read as XML), selectors, events and how the mouse and the keyboard of nidium become DOM events, the
globals of the window, and how uncaught errors are reported. CSS is in [css.md](css.md), forms in
[forms-and-focus.md](forms-and-focus.md).

- [Nodes](#nodes)
- [Elements and attributes](#elements-and-attributes)
- [Markup: innerHTML is XML](#markup-innerhtml-is-xml)
- [Selectors](#selectors)
- [Events](#events)
- [The mouse](#the-mouse)
- [The keyboard](#the-keyboard)
- [The window and its globals](#the-window-and-its-globals)
- [Errors](#errors)
- [Pitfalls](#pitfalls)

## Nodes

The classes of the DOM standard, with their usual methods:

- `Node`: `nodeType`, `nodeName`, `parentNode`, `parentElement`, `childNodes` (live), `firstChild`, `lastChild`,
  `previousSibling`, `nextSibling`, `textContent`, `nodeValue`, `isConnected`, `ownerDocument`, `getRootNode()`,
  `appendChild()`, `insertBefore()`, `replaceChild()`, `removeChild()`, `cloneNode(deep)`, `contains()`,
  `compareDocumentPosition()`, `isEqualNode()`, `normalize()`, `hasChildNodes()`, `lookupNamespaceURI()`...
- `Element` and `Document`/`DocumentFragment` (the `ParentNode` and `ChildNode` mixins): `children` (live),
  `firstElementChild`, `lastElementChild`, `childElementCount`, `append()`, `prepend()`, `replaceChildren()`,
  `before()`, `after()`, `replaceWith()`, `remove()`, `previousElementSibling`, `nextElementSibling`.
- `CharacterData`, `Text` (`splitText()`, `wholeText`), `Comment`, `CDATASection`, `ProcessingInstruction`,
  `DocumentType`, `Attr`, `NamedNodeMap`, `NodeList`, `HTMLCollection`, `DOMTokenList`, `DOMImplementation`.
- `Document`: `createElement()`, `createElementNS()`, `createTextNode()`, `createComment()`,
  `createDocumentFragment()`, `createAttribute()`, `createEvent()`, `importNode()`, `adoptNode()`,
  `getElementById()`, `getElementsByTagName()`, `getElementsByClassName()`, `querySelector()`,
  `querySelectorAll()`, `documentElement`, `head`, `body`, `title`, `readyState`, `URL`, `baseURI`,
  `activeElement`, `hasFocus()`, `visibilityState`, `styleSheets`, `adoptedStyleSheets`. `cookie` is always empty.

The functions of the native document of nidium are copied on it: `document.loadFont()`,
`document.getFrameStats()`, `document.getScreenData()`, `document.setPasteBuffer()`, `document.getPasteBuffer()`...
(see [native/window.md](../native/window.md)).

Nodes are only made by the document: `new Text("x")` and `new Comment()` work, but `new HTMLDivElement()`
throws, as in a browser. Children are a linked list: inserting and removing don't depend on how many children a
node has. `childNodes`, `children` and the `getElementsBy...()` lists are filled when they are read, again after
the tree changed: read them once into a variable in a loop that doesn't change the tree.

## Elements and attributes

- `Element`: `id`, `className`, `classList`, `tagName`, `localName`, `namespaceURI`, `attributes`,
  `getAttribute()`, `setAttribute()`, `removeAttribute()`, `toggleAttribute()`, `hasAttribute()`,
  `getAttributeNames()`, the `NS` variants, `getAttributeNode()`, `matches()`, `closest()`,
  `insertAdjacentElement()`, `insertAdjacentText()`, `insertAdjacentHTML()`, `innerHTML`, `outerHTML`.
- Scrolling: `scrollTop`, `scrollLeft`, `scrollWidth`, `scrollHeight`, `clientWidth`, `clientHeight`,
  `scrollTo()`, `scroll()`, `scrollBy()` (see [layout-and-text.md](layout-and-text.md#scrolling)).
- `HTMLElement`: `style` (a `CSSStyleDeclaration` kept in the `style` attribute), `dataset`, `hidden`, `title`,
  `lang`, `dir`, `tabIndex`, `autofocus`, `inert`, `innerText` (the same as `textContent` here), `focus()`,
  `blur()`, `click()`, and an `on<event>` property for every event (`onclick = fn`).
- A class per HTML element (`HTMLInputElement`, `HTMLButtonElement`, `HTMLAnchorElement`, `HTMLTemplateElement`,
  `HTMLCanvasElement`, `HTMLMediaElement`...), with their reflected attributes (`input.disabled`, `a.href`,
  `img.src`...). `<template>` has its `content` fragment.
- Elements of other namespaces (`createElementNS()`, `<svg>` in markup) are in the tree as elements of their
  namespace (`SVGElement`), but nothing of SVG is drawn.

`isContentEditable` is always false: `contenteditable` isn't supported.

## Markup: innerHTML is XML

There is no HTML parser, on purpose. `innerHTML`, `outerHTML` and `insertAdjacentHTML()` read their markup with
the XML parser of nidium, the one that reads the `<layout>` of an NML file:

- every element is closed: `<br/>`, `<img src="a.png"/>`, `<input value="x"/>`;
- attribute values are quoted, and an attribute has a value: `disabled="disabled"`, not `disabled`;
- the entities are `&amp;`, `&lt;`, `&gt;`, `&quot;`, `&apos;` and `&#...;`;
- text made only of spaces between two tags is dropped.

Markup that isn't well formed throws a `DOMException` named `SyntaxError` (and the parser writes
`NML parse error at line ...` on the console). Reading `innerHTML` writes XML too (`<br/>`).

```js
list.innerHTML = '<li class="done">milk</li><li>bread &amp; butter<br/>(fresh)</li>';   // fine
list.innerHTML = "<li>a<br></li>";                                                      // SyntaxError
```

React and Vue create their nodes one by one, so this only concerns `dangerouslySetInnerHTML`, `v-html`, and the
static parts of precompiled Vue templates (see [react-and-vue.md](react-and-vue.md#vue-without-a-build)). `DOMParser`,
`XMLSerializer` and `document.write()` don't exist.

## Selectors

`querySelector()`, `querySelectorAll()` (a static `NodeList`), `matches()` and `closest()` take the selectors of
CSS level 4, parsed once and cached by their text, matched from right to left. The stylesheets use the same code.

- Simple selectors: type, `*`, `#id`, `.class`, attributes (`[a]`, `[a=v]`, `~=`, `|=`, `^=`, `$=`, `*=`, with
  `i` and `s`), namespaces (`svg|rect`).
- Combinators: descendant, `>`, `+`, `~`. Lists with `,`, and `&` in nested CSS.
- Logical: `:is()`, `:where()`, `:not()`, `:has()`, `:matches()`.
- Tree: `:root`, `:empty`, `:first-child`, `:last-child`, `:only-child`, `:first-of-type`, `:last-of-type`,
  `:only-of-type`, `:nth-child(An+B of S)`, `:nth-last-child()`, `:nth-of-type()`, `:nth-last-of-type()`,
  `:scope`.
- User states: `:hover`, `:active`, `:focus`, `:focus-visible`, `:focus-within`.
- Forms: `:checked`, `:indeterminate`, `:default`, `:disabled`, `:enabled`, `:required`, `:optional`,
  `:read-only`, `:read-write`, `:placeholder-shown`. `:valid` is true for every form control (there is no
  validation), `:invalid` never.
- Others: `:link`, `:any-link` (an `<a>` with `href`), `:lang()`, `:dir()`, `:defined`.
- Known and never true: `:visited`, `:target`, `:fullscreen`, `:popover-open`... Pseudo-elements (`::before`,
  `::placeholder`, `::selection`...) parse, but a rule with one only applies to `getComputedStyle(el, "::before")`.

An invalid selector throws a `SyntaxError` `DOMException`.

## Events

`EventTarget`, `Event`, `CustomEvent`, `AbortController` and `AbortSignal` (with `AbortSignal.abort()`,
`timeout()`, `any()`) follow the DOM standard:

- `addEventListener(type, listener, options)`: `capture`, `once`, `passive`, `signal`; a listener is a function
  or an object with `handleEvent()`. `removeEventListener()`, `dispatchEvent()`.
- The path of an event goes from the window down to the target and back (capture, target, bubble); the window
  is the last target of what bubbles from the document. `stopPropagation()`, `stopImmediatePropagation()`,
  `preventDefault()`, `composedPath()`, `defaultPrevented`, `isTrusted` (true for what nidium fires),
  `timeStamp`, and `window.event` while listeners run.
- `on<event>` properties take functions only. **Event handler attributes in markup aren't compiled**:
  `<button onclick="go()">` does nothing.
- An exception in a listener is reported (see [Errors](#errors)) and the other listeners still run.

The event classes: `Event`, `CustomEvent`, `UIEvent`, `MouseEvent`, `PointerEvent`, `WheelEvent`,
`KeyboardEvent`, `InputEvent`, `CompositionEvent`, `FocusEvent`, `ClipboardEvent` (with a `DataTransfer` that
holds text), `SubmitEvent`, `ErrorEvent`, `PromiseRejectionEvent`, `MessageEvent`, `ProgressEvent`,
`AnimationEvent`, `TransitionEvent`, `TouchEvent`, `WebGLContextEvent`. They hold what their constructor is given;
some are never fired by nidium (touch, animation, transition, progress) and only exist for the libraries that
make them.

What a click does is done by the element, after the listeners, unless one called `preventDefault()`: a checkbox
is toggled (and `input`, `change` fire), a radio button is checked, a submit button submits its form (a `submit`
event, see [forms-and-focus.md](forms-and-focus.md#forms)), a reset button resets it, a `<label>` clicks its
control. A link does nothing: there are no pages to go to. Only a `MouseEvent` named `click` does it, whether the
user or `element.click()` or `dispatchEvent(new MouseEvent("click", ...))` made it.

## The mouse

The canvases of the boxes get the mouse from nidium; the DOM turns it into its events on the element under the
mouse (a span of text is found from the place of its characters):

| nidium | DOM events, in order |
|---|---|
| move | `pointermove`, `mousemove`; when the element under the mouse changes: `pointerout`, `mouseout`, `pointerleave`, `mouseleave` (each element left), `pointerover`, `mouseover`, `pointerenter`, `mouseenter` (each element entered) |
| press | `pointerdown`, `mousedown` (then the focus moves and a text field puts its caret, unless `mousedown` was canceled) |
| release | `pointerup`, `mouseup`, then `click` (left button), `auxclick` (middle) or `contextmenu` (right) on the element both were on |
| double click | `dblclick` |
| wheel | `wheel` |

- Coordinates: `clientX`/`clientY` (and `screenX`/`screenY`, `pageX`/`pageY`, `x`/`y`, all the same) are in
  points from the top left corner of the window; `offsetX`/`offsetY` are from the inside of the borders of the
  target.
- `button` (0 left, 1 middle, 2 right), `buttons`, `detail`: the number of presses in a row at the same place
  (within 4 points and 500 ms), so `detail == 2` on the second `click`, 3 on the third.
- Pointer events have `pointerId` 1, `pointerType` `"mouse"`, `isPrimary` true.
- `wheel`: `deltaX`/`deltaY` in points (`deltaMode` 0), as the system says them: not whole numbers, with its
  acceleration, and one event for each step of the momentum of a trackpad. It fires on the element under the
  mouse whether something scrolls or not. Boxes that scroll are scrolled by nidium itself; canceling `wheel`
  doesn't stop it. Tests scroll with `window.scrollWheel(x, y, dx, dy)`
  ([native/canvas.md](../native/canvas.md#scrolling)).
- `:hover` and `:active` follow the element under the mouse and its parents. When the mouse leaves the window,
  nothing is hovered.
- The cursor is the `cursor` of the element under the mouse (see [css.md](css.md#properties)).
- **No modifier keys**: `shiftKey`, `ctrlKey`, `altKey` and `metaKey` are false on mouse events.
- No touch events, no drag and drop, no `setPointerCapture()`. To drag, listen to `pointermove`/`pointerup` on
  `document` once the press started.

## The keyboard

nidium tells its window about keys and typed text; the DOM fires them on `document.activeElement` (the body
when nothing has the focus), and they bubble to `window`:

- `keydown` and `keyup`: `KeyboardEvent` with `keyCode` (the code of the DOM, see below), `key`, `code`,
  `location` (1 left, 2 right modifier, 3 keypad), `repeat`, `shiftKey`, `ctrlKey`, `altKey`, `metaKey`.
- `keypress`: the text that was typed, `key` is the character (an emoji is one event), `charCode`.
- Then what a key does when no listener canceled it: editing in a text field, Tab moves the focus, Enter clicks
  a focused button or link, the space bar (on release) a focused button, checkbox or radio button.

`key` and `code` are made from the key code: letters (`key` is the letter, upper case with Shift; `code`
`"KeyA"`), digits (`"Digit1"`), F1 to F24, the keypad (`"Numpad5"`, `"NumpadEnter"`), `Backspace`, `Tab`, `Enter`,
`Shift`, `Control`, `Alt`, `Meta` (with `Left`/`Right` codes), `Escape`, the space (`" "`, `"Space"`), `PageUp`,
`PageDown`, `End`, `Home`, the arrows, `Insert`, `Delete`, `CapsLock`, and the punctuation keys of a US keyboard.
Anything else is `"Unidentified"`. On a keyboard that isn't US, `key` of `keydown` is the US one: the character
really typed comes with `keypress` (or the `input` event of a field).

Text being composed (a dead key, an input method) goes to the focused text field as `compositionstart`,
`compositionupdate` and `compositionend` (see [forms-and-focus.md](forms-and-focus.md)).

Tests can be the user: `window.fireEvent("keydown", { keyCode: 13, shiftKey: false })`,
`window.fireEvent("keyup", { keyCode: 13 })`, `window.fireEvent("keypress", { char: "a" })`.

## The window and its globals

The global object is a `Window` (`window`, `self`, `frames`, `parent` are all it). Besides the classes of the DOM
and the event classes, a standard application has:

- `document`, `location` (`href`, `origin`, `protocol`, `host`, `pathname`... of the directory of the
  application; `assign()`, `replace()` and `reload()` do nothing), `navigator` (`userAgent`, `language`,
  `languages`, `platform`, `onLine`, and `gpu` when nidium has WebGPU).
- `getComputedStyle()`, `matchMedia()`, `CSS` (`supports()`, `escape()`), `CSSStyleSheet` and the CSSOM classes.
- `requestAnimationFrame()`/`cancelAnimationFrame()` (callbacks in the order they were registered, given a time
  on the clock of `performance.now()`), `requestIdleCallback()` (a timer of 1 ms: nidium has no better idea of
  idle), `setTimeout`, `setInterval`, `setImmediate`, `queueMicrotask`.
- `structuredClone`, `atob`, `btoa`, `performance`, `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder`
  (UTF-8 only), `DOMException`, `MessageChannel`/`MessagePort`, `reportError()`.
- `new Image(width, height)`: an `<img>` element (`HTMLImageElement`), as in HTML.
- `new Audio(url)`: an `<audio>` element; `Audio.getContext()` and the rest of the audio API of nidium are still
  on `Audio` (see [native/audio.md](../native/audio.md)).
- `innerWidth`, `innerHeight` (points), `devicePixelRatio` (2 on a Retina display), `window.title`,
  `window.quit()`, and the other members of the native window of nidium
  ([native/window.md](../native/window.md)).
- Events of the window: `ready` and `load` (once the layout is there), `resize` (the size of the window changed,
  fired before the layout of the frame), `focus` and `blur` (the window got or lost the focus of the system),
  `error`, `unhandledrejection`.

`history` only keeps the state it's given (`state`, `pushState()`, `replaceState()`; `length` is 1, `back()`,
`forward()` and `go()` do nothing, no `popstate`): there are no pages to go back to. It's what a router that keeps
its own entries reads (`createMemoryHistory()` of Vue Router).

Not there: `fetch`, `XMLHttpRequest`, `localStorage`, `sessionStorage`, `indexedDB`, `crypto`, `Blob`,
`FormData`, `Worker`, `MutationObserver`, `ResizeObserver`, `IntersectionObserver`, `customElements`. `File` is
the file class of nidium, not the one of the web. Use `HTTP` for requests, `File`/`fs` or the `DB` class to keep
data (see [native/network.md](../native/network.md), [native/files.md](../native/files.md)).

## Errors

An exception that nobody caught (in a script, a listener, a timer) is first given to the window as an `error`
event (`ErrorEvent`: `message`, `filename`, `lineno`, `colno`, `error`); a promise rejected without a handler
gives an `unhandledrejection` event (`PromiseRejectionEvent`: `promise`, `reason`). The error is written on the
console unless a listener canceled the event:

```js
window.addEventListener("error", (e) => {
    showErrorBanner(e.message);
    e.preventDefault();          // not written on the console
});
window.addEventListener("unhandledrejection", (e) => {
    console.log("rejected:", e.reason);
    e.preventDefault();
});
```

`reportError(error)` does the same with an error the application caught.

## Pitfalls

- `innerHTML = "<br>"` throws: markup is XML. Close every tag and quote every attribute.
- `onclick="..."` in markup does nothing. Set `element.onclick = fn` or use `addEventListener()`.
- Mouse events have no modifier keys.
- `click()` on a disabled element does nothing; `dispatchEvent(new MouseEvent("click"))` still runs the
  listeners.
- `key` of `keydown` comes from the key code, as on a US keyboard. Read typed text from `keypress` or from the
  `input` event of a field, not from `keydown`.
- No `MutationObserver`: a library that waits for nodes with one (some UI kits, autofocus helpers) doesn't work.
- `requestIdleCallback()` is a timer of 1 ms, not idle time.
