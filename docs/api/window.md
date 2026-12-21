---
title: window
description: "The window of the application, which is also the global object: window.setSize() is setSize()"
group: Window
---

# window

The window of the application, which is also the global object: `window.setSize()` is `setSize()`.

It is not possible to create an instance of this class, `window` is already available. In an application with the DOM (the default) it's a [`Window`](dom/window.md) of the web too: the keys, the text and the mouse arrive there as DOM events, and the functions whose name starts with `_on` belong to the DOM.

```js
window.title = "Notes";
window.setSize(900, 600);
window.center();
```

## Properties

### \_\_nidium\_\_

```ts
readonly __nidium__: {
  /** The version of nidium */
  version: string
  /** The commit it was built from */
  build: string
  /** The same */
  revision: string
  /** WebGPU, `undefined` in a build without it */
  gpu: GPU
}
```

About nidium itself.

```js
console.log(__nidium__.version);
```

See also: [`navigator`](navigator.md), [`GPU`](gpu.md)

### cacheBudget

```ts
cacheBudget: number
```

How many bytes nidium keeps to draw faster: the textures of the pictures, of the texts and of what was drawn once to be shown many times, and the pictures it decoded. When more is needed, what was used the longest ago is dropped first, and made again if it's shown again. 256 MB by default, 96 MB on a phone; never less than 8 MB. A smaller budget is applied at once.

```js
// An application that shows many pictures, on a phone
window.cacheBudget = 64 * 1024 * 1024;
```

### cacheUsage

```ts
readonly cacheUsage: number
```

How many bytes the caches `cacheBudget` limits have now.

### colorScheme

```ts
readonly colorScheme: "light" | "dark"
```

Whether the system is in its dark appearance: what `prefers-color-scheme` says in CSS and to `matchMedia()`. The `colorschemechange` event tells when it changes.

### devicePixelRatio

```ts
readonly devicePixelRatio: number
```

How many pixels of the display a point is: 2 on a Retina display.

See also: [`Canvas.getContext()`](canvas.md#getcontext)

### innerHeight

```ts
innerHeight: number
```

Height of the content of the window, in points. Setting it resizes the window.

### innerWidth

```ts
innerWidth: number
```

Width of the content of the window, in points. Setting it resizes the window.

### keyboardRect

```ts
readonly keyboardRect: { x: number, y: number, width: number, height: number }
```

Where the keyboard of a phone is, or goes while it moves, in points of the window: zeros when it isn't there, or when it floats (an iPad). With `keyboardResize` other than `"none"` the window is above the keyboard, so `y` is its height. The `keyboardchange` event tells when it starts to move. Zeros on a desktop.

### keyboardResize

```ts
keyboardResize: "animated" | "once" | "none"
```

What the window does while the keyboard of a phone comes or goes: the window is the part of the screen above the keyboard. With `"animated"` (the default) its height follows the keyboard at each frame, so what is at the bottom of the window (the field of a chat) moves with it; each frame is laid out again. With `"once"` it changes once, when the keyboard starts to move: what is laid out at the bottom jumps to its place, and the layout is done once. With `"none"` the window keeps its size and the keyboard covers it: the application moves what it needs from `keyboardRect` (the field that has the focus isn't scrolled into view). Has no effect on a desktop.

```js
window.keyboardResize = "once";
```

### left

```ts
left: number
```

Horizontal position of the window on the screen. Setting it moves the window.

### navigator

```ts
readonly navigator: Navigator
```

What the web has to describe a browser.

See also: [`navigator`](navigator.md)

### outerHeight

```ts
outerHeight: number
```

The same as `innerHeight`.

### outerWidth

```ts
outerWidth: number
```

The same as `innerWidth`.

### safeAreaInsets

```ts
readonly safeAreaInsets: { top: number, right: number, bottom: number, left: number }
```

What the system covers at the edges of the window, in points: on a phone, the status bar and the camera at
the top, the bar to go home at the bottom, the sides when it's turned. Zeros on a desktop. The same values as
`env(safe-area-inset-*)` in CSS: an application drawn with canvases keeps what matters inside them. The
`safeareachange` event tells when they change.

```js
const { top, bottom } = window.safeAreaInsets;
```

### statusBarText

```ts
statusBarText: "auto" | "dark" | "light"
```

The color of the text of the status bar of a phone: `"dark"` for a light application, `"light"` for a dark one, `"auto"` (the default) the one of the appearance of the system. `<statusbar>` in the NML sets it from the start. Has no effect on a desktop.

```js
window.statusBarText = "light";
```

### statusBarHidden

```ts
statusBarHidden: boolean
```

Hides the status bar of a phone (`<statusbar>hidden</statusbar>` from the start). The camera of the screen still covers the top: read `safeAreaInsets`. Has no effect on a desktop.

### homeIndicatorHidden

```ts
homeIndicatorHidden: boolean
```

The bar to go home of a phone hides itself a moment after the screen was last touched, and comes back at the next touch: for a video or a game. Has no effect on a desktop.

### edgeGesturesDeferred

```ts
edgeGesturesDeferred: boolean
```

A swipe from an edge of the screen of a phone goes to the application first: the system (going home, the notifications, the control center) only acts on a second swipe. For a game whose controls are near the edges. Has no effect on a desktop.

### title

```ts
title: string
```

Title of the window.

### top

```ts
top: number
```

Vertical position of the window on the screen. Setting it moves the window.

## Methods

### alert()

```ts
alert(message: string): void
```

Shows a message in a box of the system. The application waits until it's closed.

### cancelAnimationFrame()

```ts
cancelAnimationFrame(id: number): void
```

Cancels a callback registered with `requestAnimationFrame()` that wasn't called yet.

- `id`: What `requestAnimationFrame()` returned

### center()

```ts
center(): void
```

Puts the window in the center of the screen.

### close()

```ts
close(): void
```

Hides the window. The application keeps running: `quit()` ends it.

### dragsWindowAt()

```ts
dragsWindowAt(x: number, y: number): boolean
```

Whether a press of the mouse at a point would move the window (a window without title bar is moved from the canvases that have `windowDrag`).

- `x`: Horizontal position in the window
- `y`: Vertical position in the window
- Returns: true when it would

See also: [`Canvas.windowDrag`](canvas.md#windowdrag)

### exec()

```ts
exec(command: string): string
```

Runs a command in a shell. The application waits until it ends.

- `command`: The command with its arguments
- Returns: what it wrote on its standard output

```js
console.log(window.exec("uname -a"));
```

### haptic()

```ts
haptic(kind: "light" | "medium" | "heavy" | "soft" | "rigid" | "success" | "warning" | "error" | "selection", intensity?: number): boolean
haptic(pattern: { time?: number, duration?: number, intensity?: number, sharpness?: number }[]): boolean
```

Haptic feedback, on a phone: what the system plays for its own controls, which says what happened. `"light"`, `"medium"`, `"heavy"`, `"soft"` and `"rigid"` are impacts (something that lands, snaps, collides), with an `intensity` from 0 to 1 (1 by default); `"success"`, `"warning"` and `"error"` end an action; `"selection"` is a value that changes (a picker, a slider that steps). A pattern is a list of taps (`duration` 0) and continuous buzzes, each at its `time` from the start, in seconds, with its `intensity` and `sharpness` (0 to 1: soft to crisp). Returns `true` when it's played, `false` where there are no haptics (a desktop; a pattern also needs the hardware for it, which the simulator of iOS doesn't have). Throws for another kind.

```js
haptic("selection");                      // a picker moved to the next value
haptic([{ time: 0, intensity: 0.8 }, { time: 0.1, duration: 0.3, intensity: 0.4, sharpness: 0.2 }]);
```

### isFullscreen()

```ts
isFullscreen(): boolean
```

Whether the window has the whole display.

- Returns: true when it does

### nativeModule()

```ts
nativeModule(name: string): object
```

What a [native module](../guide/native/native-modules.md) linked into the application exports, where nothing can be imported: the code of a `Thread`, and the JavaScript of an audio node that runs on the thread of the audio. In the main context, `import x from "name"` gives the same. Throws when no module of that name is linked.

```js
const decoder = nativeModule("decoder");
```

### notify()

```ts
notify(title: string, body: string, sound?: boolean): void
```

Shows a notification of the system.

- `sound`: Plays a sound. Default: `false`. Ignored on Linux

Does nothing on iOS.

### open()

```ts
open(): void
```

Shows the window again after `close()`.

### openDirDialog()

```ts
openDirDialog(fn: (files: File[]) => void): void
```

Lets the user pick a directory (macOS: on Linux it's the dialog for files).

- `fn`: Called with the choice
  - `files`: The directory, in an array

### openFileDialog()

```ts
openFileDialog(types: string[] | null, fn: (files: File[]) => void): void
```

Lets the user pick files.

- `types`: The extensions that can be picked, or null for all
- `fn`: Called with the choice
  - `files`: The files. Empty when the user cancels, and always on iOS, which has no file dialog yet

```js
window.openFileDialog(["png", "jpg"], (files) => {
    for (const file of files) console.log(file.filename);
});
```

### openURL()

```ts
openURL(url: string): void
```

Opens a URL in the user's browser. Does nothing on Linux.

### quit()

```ts
quit(): void
```

Ends the application, once the current script returns.

See also: [`process.exit()`](process.md#exit)

### requestAnimationFrame()

```ts
requestAnimationFrame(fn: (timestamp: number) => void): number
```

Calls a function at the start of the next frame.

Frames follow the refresh rate of the display. An application that has nothing to draw doesn't get any: a callback that always asks for the next frame keeps the application drawing. The callbacks of a frame are called in the order they were registered.

- `fn`: The function
  - `timestamp`: Time of the frame in milliseconds (with decimals), on the clock of `performance.now()`. On macOS it is the time the frame will be displayed at
- Returns: an identifier for `cancelAnimationFrame()`

```js
let start;
requestAnimationFrame(function step(time) {
    start ??= time;
    canvas.left = Math.min((time - start) / 5, 200);
    if (canvas.left < 200) requestAnimationFrame(step);     // stops when it has nothing left to move
});
```

See also: [`Globals.performance`](globals.md#performance)

### resizeByUser()

```ts
resizeByUser(sizes: number[]): void
```

Gives the window several sizes one after the other, as a drag of its edge does, for tests.

- `sizes`: Width and height of each step

```js
window.resizeByUser([800, 600, 820, 610, 840, 620]);
```

### scrollWheel()

```ts
scrollWheel(x: number, y: number, dx: number, dy: number, state?: number, flags?: number): void
```

Scrolls as the system does, for tests.

- `x`: Horizontal position of the mouse
- `y`: Vertical position of the mouse
- `dx`: Horizontal distance in points
- `dy`: Vertical distance in points
- `state`: 0 starts a gesture, 1 moves, 2 ends it. Default: `1`
- `flags`: 1 for a gesture, 3 for its momentum, 0 for a notch of a wheel. Default: `0`

See also: [`Canvas.scrollable`](canvas.md#scrollable)

### setFrame()

```ts
setFrame(x: number | "center", y: number | "center", width: number, height: number): void
```

Moves and resizes the window.

- `x`: Left of the window on the screen, or `"center"`
- `y`: Top of the window on the screen, or `"center"`

```js
window.setFrame("center", "center", 900, 600);
```

### setFullscreen()

```ts
setFullscreen(fullscreen: boolean): void
```

Gives the window the whole display, or brings it back to what it was. Its size changes a moment later, as for any resize.

- `fullscreen`: True for the whole display

### setPosition()

```ts
setPosition(x: number | null, y: number | null): void
```

Moves the window. `null` leaves an axis as it is.

- `x`: Left of the window on the screen
- `y`: Top of the window on the screen

### setSize()

```ts
setSize(width: number, height: number): void
```

Resizes the window.

### setSystemTray()

```ts
setSystemTray(config: {
  /** The picture */
  icon: Image
  /** The items of the menu */
  menu: {
    /** What `_onsystemtrayclick()` is given */
    id: string
    /** The text */
    title: string
  }[]
}): void
```

Puts an icon with a menu in the menu bar of the system (macOS only).

- `config`: The icon and its menu

```js
const icon = new Image();
icon.onload = () => window.setSystemTray({ icon, menu: [{ id: "open", title: "Open" }] });
icon.src = "icon.png";

window._onsystemtrayclick = (e) => console.log(e.id);
```

### setTextInputArea()

```ts
setTextInputArea(x: number, y: number, width: number, height: number): void
```

Tells the system where the caret of the text being typed is: what an input method shows (the candidates of a composition, the emojis) is put next to it.

- `x`: Left of the caret in the window
- `y`: Top of the caret in the window
- `width`: Width of the caret
- `height`: Height of the caret

### setTextInputLayout()

```ts
setTextInputLayout(canvas: Canvas | null, paragraph: Paragraph | null, x: number, y: number, caretColor?: number): boolean
```

Tells the system where the text of the field that is typed in is drawn: `paragraph` at `x`, `y` in `canvas`, the field. On a phone the system then shows the caret, the selection and its handles itself, the magnifier and the menu (cut, copy, paste), asking the paragraph where each character is, and where the lines above and below are (the arrows of a keyboard). Returns `true` when it does: the field doesn't draw its caret and its selection then. Call it after `startTextInput()`, and again when the text is drawn elsewhere (it scrolled in the field); `null` when the text isn't known. The offsets of the paragraph are the ones of the text: a password draws a dot for each UTF-16 code unit. `caretColor` (`0xRRGGBBAA`) is the color of the caret and of the selection, the one of the system without it (`caret-color: auto`). A text field of the DOM does it.

### setTextInputState()

```ts
setTextInputState(text: string, selectionStart: number, selectionEnd: number): void
```

Tells the system what the field that is typed in has now: its text, and its selection (offsets in UTF-16 code units, as `selectionStart` in the DOM). On a phone the keyboard of the screen reads it to correct and predict words, and to capitalize where a sentence starts. Call it after `startTextInput()` and whenever the field changes, and again after each `_ontextinput`, `_ontextedit` or `_ontextselect`, even when the field refused what came. A text field of the DOM does it.

### touch()

```ts
touch(phase: string, id: number, x: number, y: number): void
```

A finger of a touch screen, as the system gives one, for tests: the application gets it (`finger`), the first finger is also its mouse, and it scrolls what it drags.

- `phase`: `"start"`, `"move"`, `"end"` or `"cancel"`
- `id`: Which finger: the same one from its start to its end
- `x`, `y`: Where it is in the window, in points

### startTextInput()

```ts
startTextInput(options?: {
    type?: string, enterKey?: string, autocapitalize?: string,
    autocorrect?: boolean, multiline?: boolean
}): void
```

Tells the system that text is going to be typed in a field: where the keyboard is on the screen (a touch screen without a keyboard), it comes, made for what `options` says. A text field of the DOM does it when it gets the focus, from its attributes (`type`, `inputmode`, `enterkeyhint`, `autocapitalize`, `autocorrect`). Where there is a keyboard, text is typed whether this was called or not.

- `type`: What is typed: `"text"` (the default), `"email"`, `"url"`, `"tel"`, `"number"`, `"decimal"`, `"search"` or `"password"`
- `enterKey`: What the return key says: `"enter"` (the default), `"done"`, `"go"`, `"next"`, `"previous"`, `"search"` or `"send"`
- `autocapitalize`: `"none"`, `"sentences"` (the default), `"words"` or `"characters"`
- `autocorrect`: Whether the words typed are corrected (`true` by default)
- `multiline`: Whether return makes a new line (`false` by default)

### stopTextInput()

```ts
stopTextInput(): void
```

No field takes text anymore: the keyboard of the screen goes away. A text field of the DOM does it when it loses the focus.

## Events

### keydown

```ts
addEventListener("keydown", (event: {
  /** The `keyCode` of the DOM: 65 to 90 for the letters, 13 for Enter, 37 to 40 for the arrows */
  keyCode: number
  /** 1 for the left modifiers, 2 for the right ones, 3 for the numeric keypad, 0 otherwise */
  location: number
  /** Alt is held */
  altKey: boolean
  /** Ctrl is held */
  ctrlKey: boolean
  /** Shift is held */
  shiftKey: boolean
  /** Meta (Cmd) is held */
  metaKey: boolean
  /** It's the space bar */
  spaceKey: boolean
  /** The key is held and repeats */
  repeat: boolean
}) => void)
```

Event fired when a key is pressed. `window._onkeydown` is called too, with the same fields.

It's about the key, not what it types: see `Window.keypress` and `Window._ontextinput` for the text.

```js
window.addEventListener("keydown", (e) => {
    if (e.keyCode == 13) console.log("Enter");
});
```

### safeareachange

```ts
addEventListener("safeareachange", (event: {
  top: number
  right: number
  bottom: number
  left: number
}) => void)
```

Event fired when what the system covers at the edges of the window changes (the phone is turned): the new
`safeAreaInsets`. In a document it's a plain `Event` on `window`: read `window.safeAreaInsets`.

### keyboardchange

```ts
addEventListener("keyboardchange", (event: {
  x: number
  y: number
  width: number
  height: number
  duration: number
}) => void)
```

Event fired when the keyboard of a phone starts to move: where it goes (the new `keyboardRect`), and how long it takes to get there, in seconds. In a document it's an `Event` on `window` with `duration`: read `window.keyboardRect`.

```js
window.keyboardResize = "none";
window.addEventListener("keyboardchange", () => {
    toolbar.style.bottom = `${innerHeight - window.keyboardRect.y}px`;
});
```

### compositionstart

```ts
addEventListener("compositionstart" | "compositionupdate" | "compositionend", (event: { data: string }) => void)
```

An input method is composing text (Japanese, Chinese...). In `compositionupdate`, `data` is the text so far; it's empty in the two others. In a document, listen to the [composition events](dom/inputevent.md) of the field instead.

### colorschemechange

```ts
addEventListener("colorschemechange", (event: { scheme: "light" | "dark" }) => void)
```

Event fired when the system goes to its dark appearance, or back: the new `colorScheme`. In a document it's a plain `Event` on `window`: read `window.colorScheme`. There, the styles that depend on `prefers-color-scheme` follow at the next frame, and the lists of `matchMedia()` fire their `change`.

### finger

```ts
addEventListener("finger", (event: {
  /** "start", "move", "end", or "cancel" (the system took it: a gesture of its own, a call) */
  phase: string
  /** Which finger, from 1: the same one from its start to its end */
  id: number
  /** Where it is in the window, in points */
  x: number
  y: number
}) => void)
```

Event fired for each finger of a touch screen. The first finger down is also the mouse (`mousedown`, `mouseup`...), as a browser makes one of a touch, and a finger that moves scrolls what it drags. `preventDefault()` keeps the finger: it scrolls nothing, and a `start` that is prevented makes no mouse. A document gets pointer and touch events of its own from it (`pointerType: "touch"`, `TouchEvent`).

### keypress

```ts
addEventListener("keypress", (event: {
  /** The text: a character or more */
  char: string
}) => void)
```

Event fired when the keyboard types some text, after its layout, the dead keys and the input methods.

### keyup

```ts
addEventListener("keyup", (event: {
  /** The `keyCode` of the DOM: 65 to 90 for the letters, 13 for Enter, 37 to 40 for the arrows */
  keyCode: number
  /** 1 for the left modifiers, 2 for the right ones, 3 for the numeric keypad, 0 otherwise */
  location: number
  /** Alt is held */
  altKey: boolean
  /** Ctrl is held */
  ctrlKey: boolean
  /** Shift is held */
  shiftKey: boolean
  /** Meta (Cmd) is held */
  metaKey: boolean
  /** It's the space bar */
  spaceKey: boolean
  /** The key is held and repeats */
  repeat: boolean
}) => void)
```

Event fired when a key is released. `window._onkeyup` is called too, with the same fields.

It's about the key, not what it types: see `Window.keypress` and `Window._ontextinput` for the text.

```js
window.addEventListener("keyup", (e) => {
    if (e.keyCode == 13) console.log("Enter");
});
```

### ready

```ts
addEventListener("ready", () => void)
```

Event fired when the layout of the application is ready: what scripts add to the window can be added from there.

```js
window.addEventListener("ready", () => console.log("ready"));
```

### \_onafterlayout

```ts
_onafterlayout = () => boolean | void
```

Function that is called by each frame, after the layout. Return `true` to have the layout computed again (4 times at most per frame).

The DOM has its own there: don't replace it in an application that has the DOM.

### \_onassetready

```ts
_onassetready = (event: {
  /** What was loaded */
  data: string
  /** Name of its tag in `<assets>` */
  tag: string
  /** Its id */
  id: string
}) => void
```

Function that is called when an asset of the application is loaded.

### \_onbeforeclose

```ts
_onbeforeclose = () => boolean | void
```

Function that is called when the user closes the window or quits. Return `false` to stay open.

```js
window._onbeforeclose = () => {
    return saved;     // false: the window stays open
};
```

### \_onbeforelayout

```ts
_onbeforelayout = () => void
```

Function that is called by each frame, after the `requestAnimationFrame()` callbacks and before the layout, for code that places canvases.

The DOM has its own there: don't replace it in an application that has the DOM.

### \_onblur

```ts
_onblur = () => void
```

Function that is called when the window stops being the active one.

### \_onFileDrag

```ts
_onFileDrag = (event: {
  /** Horizontal position in the window */
  x: number
  /** Vertical position in the window */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** The files */
  files: File[]
}) => void
```

Function that is called while files are dragged over the window (macOS). Return `true` to keep accepting them: without this function the drop is refused.

### \_onFileDragEnter

```ts
_onFileDragEnter = (event: {
  /** Horizontal position in the window */
  x: number
  /** Vertical position in the window */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** The files */
  files: File[]
}) => void
```

Function that is called when files are dragged into the window (macOS). Return `true` to accept them.

### \_onFileDragLeave

```ts
_onFileDragLeave = (event: {
  /** Horizontal position in the window */
  x: number
  /** Vertical position in the window */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** The files */
  files: File[]
}) => void
```

Function that is called when the files that were dragged leave the window (macOS).

### \_onFileDrop

```ts
_onFileDrop = (event: {
  /** Horizontal position in the window */
  x: number
  /** Vertical position in the window */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** The files */
  files: File[]
}) => void
```

Function that is called when files are dropped on the window (macOS). Return `true` when it's handled.

```js
window._onFileDragEnter = () => true;
window._onFileDrag = () => true;
window._onFileDrop = (e) => {
    for (const file of e.files) console.log(file.filename);
    return true;
};
```

### \_onfocus

```ts
_onfocus = () => void
```

Function that is called when the window becomes the active one.

### \_onmousedown

```ts
_onmousedown = (event: {
  /** Horizontal position in the window */
  x: number
  /** Vertical position in the window */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** The button: 1 left, 2 middle, 3 right */
  which: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
}) => void
```

Function that is called when a button of the mouse is pressed.

See also: [`Canvas.mousedown`](canvas.md#mousedown)

### \_onmouseleave

```ts
_onmouseleave = () => void
```

Function that is called when the mouse leaves the window: no mouse event comes until it's back.

See also: [`Canvas.mousedown`](canvas.md#mousedown)

### \_onmousemove

```ts
_onmousemove = (event: {
  /** Horizontal position in the window */
  x: number
  /** Vertical position in the window */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** Horizontal distance from the previous position */
  xrel: number
  /** Vertical distance from the previous position */
  yrel: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
}) => void
```

Function that is called when the mouse moves over the window.

See also: [`Canvas.mousedown`](canvas.md#mousedown)

### \_onmouseup

```ts
_onmouseup = (event: {
  /** Horizontal position in the window */
  x: number
  /** Vertical position in the window */
  y: number
  /** The same as `x` */
  clientX: number
  /** The same as `y` */
  clientY: number
  /** The button: 1 left, 2 middle, 3 right */
  which: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
}) => void
```

Function that is called when a button of the mouse is released.

See also: [`Canvas.mousedown`](canvas.md#mousedown)

### \_onmousewheel

```ts
_onmousewheel = (event: {
  /** Horizontal distance in points, positive to the left */
  xrel: number
  /** Vertical distance in points, positive away from the user */
  yrel: number
  /** Horizontal position of the mouse */
  x: number
  /** Vertical position of the mouse */
  y: number
  /** Shift is held */
  shiftKey: boolean
  /** Control is held */
  ctrlKey: boolean
  /** Alt (Option) is held */
  altKey: boolean
  /** Meta (Command, Windows) is held */
  metaKey: boolean
}) => void
```

Function that is called when the wheel or the trackpad scrolls.

See also: [`Canvas.mousedown`](canvas.md#mousedown)

### \_onsystemtrayclick

```ts
_onsystemtrayclick = (event: {
  /** The id of the item */
  id: string
}) => void
```

Function that is called when an item of the menu given to `setSystemTray()` is chosen.

### \_ontextedit

```ts
_ontextedit = (event: {
  /** The text being composed, empty when the composition ends */
  val: string
  /** Where the caret is in this text, in characters */
  start: number
  /** How many characters are selected after it, -1 when it isn't known */
  length: number
}) => void
```

Function that is called while a text is composed: after a dead key (the accent that waits for its letter), or with an input method (Japanese, Chinese...).

The text isn't typed yet: it replaces the one of the previous call, and an empty text ends the composition. What is typed in the end comes in `_ontextinput`.

### \_ontextinput

```ts
_ontextinput = (event: {
  /** The text */
  val: string
}) => void
```

Function that is called when the keyboard types some text.

```js
let text = "";
window._ontextinput = (e) => { text += e.val; };
```

### \_ontextselect

```ts
_ontextselect = (event: {
  /** Where the selection starts, in UTF-16 code units of the text given to setTextInputState() */
  start: number
  /** Where it ends */
  end: number
}) => void
```

Function that is called when the system moves the caret or selects in the field: a finger that moves the caret on the keyboard of a phone, or before what replaces a word (a correction, a prediction: it's selected, then comes in `_ontextinput`).
