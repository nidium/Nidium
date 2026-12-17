---
title: window
description: "The window of the application, which is also the global object: window.setSize() is setSize()"
group: Window
products: [frontend]
---

# window

The window of the application, which is also the global object: `window.setSize()` is `setSize()`.

It is not possible to create an instance of this class, `window` is already available. In an application with the DOM (the default) it's a `Window` of the web too: the keys, the text and the mouse arrive there as DOM events, and the functions whose name starts with `_on` belong to the DOM.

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

What is about nidium itself.

```js
console.log(__nidium__.version);
```

See also: [`navigator`](navigator.md), [`navigator`](#navigator), [`GPU`](gpu.md)

### devicePixelRatio

```ts
readonly devicePixelRatio: number
```

How many pixels of the display a point is: 2 on a Retina display.

See also: [`Canvas.setSurfaceSize()`](canvas.md#setsurfacesize)

### innerHeight

```ts
innerHeight: number
```

Height of the content of the window, in points. Setting it resizes the window.

See also: [`setSize()`](#setsize), [`setFrame()`](#setframe), [`setPosition()`](#setposition), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

### innerWidth

```ts
innerWidth: number
```

Width of the content of the window, in points. Setting it resizes the window.

See also: [`setSize()`](#setsize), [`setFrame()`](#setframe), [`setPosition()`](#setposition), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

### left

```ts
left: number
```

Horizontal position of the window on the screen. Setting it moves the window.

See also: [`setSize()`](#setsize), [`setFrame()`](#setframe), [`setPosition()`](#setposition), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

### navigator

```ts
readonly navigator: Navigator
```

What the web has to describe a browser.

See also: [`navigator`](navigator.md), [`__nidium__`](#__nidium__)

### outerHeight

```ts
outerHeight: number
```

The same as `innerHeight`.

See also: [`setSize()`](#setsize), [`setFrame()`](#setframe), [`setPosition()`](#setposition), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

### outerWidth

```ts
outerWidth: number
```

The same as `innerWidth`.

See also: [`setSize()`](#setsize), [`setFrame()`](#setframe), [`setPosition()`](#setposition), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

### title

```ts
title: string
```

Title of the window.

See also: [`setSize()`](#setsize), [`setFrame()`](#setframe), [`setPosition()`](#setposition), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

### top

```ts
top: number
```

Vertical position of the window on the screen. Setting it moves the window.

See also: [`setSize()`](#setsize), [`setFrame()`](#setframe), [`setPosition()`](#setposition), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

## Methods

### alert()

```ts
alert(message: string): void
```

Shows a message in a box of the system. The application waits until it's closed.

See also: [`openFileDialog()`](#openfiledialog), [`openDirDialog()`](#opendirdialog), [`notify()`](#notify), [`openURL()`](#openurl), [`exec()`](#exec)

### cancelAnimationFrame()

```ts
cancelAnimationFrame(id: number): void
```

Cancels a callback registered with `requestAnimationFrame()` that wasn't called yet.

- `id`: What `requestAnimationFrame()` returned

See also: [`requestAnimationFrame()`](#requestanimationframe)

### center()

```ts
center(): void
```

Puts the window in the center of the screen.

See also: [`setSize()`](#setsize), [`setFrame()`](#setframe), [`setPosition()`](#setposition), [`setFullscreen()`](#setfullscreen)

### close()

```ts
close(): void
```

Hides the window. The application keeps running: `quit()` ends it.

See also: [`open()`](#open), [`quit()`](#quit)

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

See also: [`openFileDialog()`](#openfiledialog), [`openDirDialog()`](#opendirdialog), [`alert()`](#alert), [`notify()`](#notify), [`openURL()`](#openurl)

### isFullscreen()

```ts
isFullscreen(): boolean
```

Whether the window has the whole display.

- Returns: true when it does

See also: [`setFullscreen()`](#setfullscreen)

### notify()

```ts
notify(title: string, body: string, sound?: boolean): void
```

Shows a notification of the system.

- `sound`: Plays a sound. Default: `false`

See also: [`openFileDialog()`](#openfiledialog), [`openDirDialog()`](#opendirdialog), [`alert()`](#alert), [`openURL()`](#openurl), [`exec()`](#exec)

### open()

```ts
open(): void
```

Shows the window again after `close()`.

See also: [`close()`](#close), [`quit()`](#quit)

### openDirDialog()

```ts
openDirDialog(fn: (files: File[]) => void): void
```

Lets the user pick a directory (macOS: on Linux it's the dialog for files).

- `fn`: Called with the choice
  - `files`: The directory, in an array

See also: [`openFileDialog()`](#openfiledialog), [`alert()`](#alert), [`notify()`](#notify), [`openURL()`](#openurl), [`exec()`](#exec)

### openFileDialog()

```ts
openFileDialog(types: string[] | null, fn: (files: File[]) => void): void
```

Lets the user pick files.

- `types`: The extensions that can be picked, or null for all
- `fn`: Called with the choice
  - `files`: The files. Empty when the user cancels (macOS)

```js
window.openFileDialog(["png", "jpg"], (files) => {
    for (const file of files) console.log(file.filename);
});
```

See also: [`openDirDialog()`](#opendirdialog), [`alert()`](#alert), [`notify()`](#notify), [`openURL()`](#openurl), [`exec()`](#exec)

### openURL()

```ts
openURL(url: string): void
```

Opens a URL in the browser of the system.

See also: [`openFileDialog()`](#openfiledialog), [`openDirDialog()`](#opendirdialog), [`alert()`](#alert), [`notify()`](#notify), [`exec()`](#exec)

### quit()

```ts
quit(): void
```

Ends the application, once the current script returns.

See also: [`close()`](#close), [`process.exit()`](process.md#exit), [`_onbeforeclose`](#_onbeforeclose)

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

See also: [`cancelAnimationFrame()`](#cancelanimationframe), [`Globals.performance`](globals.md#performance)

### resizeByUser()

```ts
resizeByUser(sizes: number[]): void
```

Gives the window several sizes one after the other, as a drag of its edge does, for tests.

- `sizes`: Width and height of each step

```js
window.resizeByUser([800, 600, 820, 610, 840, 620]);
```

See also: [`setSize()`](#setsize)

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

See also: [`_onmousewheel`](#_onmousewheel), [`Canvas.scrollable`](canvas.md#scrollable)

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

See also: [`setSize()`](#setsize), [`setPosition()`](#setposition), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

### setFullscreen()

```ts
setFullscreen(fullscreen: boolean): void
```

Gives the window the whole display, or brings it back to what it was. Its size changes a moment later, as for any resize.

- `fullscreen`: True for the whole display

See also: [`isFullscreen()`](#isfullscreen), [`setSize()`](#setsize)

### setPosition()

```ts
setPosition(x: number | null, y: number | null): void
```

Moves the window. `null` leaves an axis as it is.

- `x`: Left of the window on the screen
- `y`: Top of the window on the screen

See also: [`setSize()`](#setsize), [`setFrame()`](#setframe), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

### setSize()

```ts
setSize(width: number, height: number): void
```

Resizes the window.

See also: [`setFrame()`](#setframe), [`setPosition()`](#setposition), [`center()`](#center), [`setFullscreen()`](#setfullscreen)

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

See also: [`openFileDialog()`](#openfiledialog), [`openDirDialog()`](#opendirdialog), [`alert()`](#alert), [`notify()`](#notify), [`openURL()`](#openurl)

### setTextInputArea()

```ts
setTextInputArea(x: number, y: number, width: number, height: number): void
```

Tells the system where the caret of the text being typed is: what an input method shows (the candidates of a composition, the emojis) is put next to it.

- `x`: Left of the caret in the window
- `y`: Top of the caret in the window
- `width`: Width of the caret
- `height`: Height of the caret

See also: [`_ontextinput`](#_ontextinput), [`_ontextedit`](#_ontextedit)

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

See also: [`keyup`](#keyup), [`keypress`](#keypress), [`_ontextinput`](#_ontextinput), [`_ontextedit`](#_ontextedit)

### keypress

```ts
addEventListener("keypress", (event: {
  /** The text: a character or more */
  char: string
}) => void)
```

Event fired when the keyboard types some text, after its layout, the dead keys and the input methods.

See also: [`keydown`](#keydown), [`keyup`](#keyup), [`_ontextinput`](#_ontextinput), [`_ontextedit`](#_ontextedit)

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

See also: [`keydown`](#keydown), [`keypress`](#keypress), [`_ontextinput`](#_ontextinput), [`_ontextedit`](#_ontextedit)

### ready

```ts
addEventListener("ready", () => void)
```

Event fired when the layout of the application is ready: what scripts add to the window can be added from there.

```js
window.addEventListener("ready", () => console.log("ready"));
```

See also: [`_onbeforeclose`](#_onbeforeclose)

### \_onafterlayout

```ts
_onafterlayout = () => boolean | void
```

Function that is called by each frame, after the layout. Return `true` to have the layout computed again (4 times at most per frame).

The DOM has its own there: don't replace it in an application that has the DOM.

See also: [`_onbeforelayout`](#_onbeforelayout), [`requestAnimationFrame()`](#requestanimationframe)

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

See also: [`ready`](#ready)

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

See also: [`quit()`](#quit), [`close()`](#close)

### \_onbeforelayout

```ts
_onbeforelayout = () => void
```

Function that is called by each frame, after the `requestAnimationFrame()` callbacks and before the layout, for code that places canvases.

The DOM has its own there: don't replace it in an application that has the DOM.

See also: [`_onafterlayout`](#_onafterlayout), [`requestAnimationFrame()`](#requestanimationframe)

### \_onblur

```ts
_onblur = () => void
```

Function that is called when the window stops being the active one.

See also: [`_onfocus`](#_onfocus)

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

See also: [`_onFileDragEnter`](#_onfiledragenter), [`_onFileDrop`](#_onfiledrop), [`_onFileDragLeave`](#_onfiledragleave)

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

See also: [`_onFileDrag`](#_onfiledrag), [`_onFileDrop`](#_onfiledrop), [`_onFileDragLeave`](#_onfiledragleave)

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

See also: [`_onFileDragEnter`](#_onfiledragenter), [`_onFileDrag`](#_onfiledrag), [`_onFileDrop`](#_onfiledrop)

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

See also: [`_onFileDragEnter`](#_onfiledragenter), [`_onFileDrag`](#_onfiledrag), [`_onFileDragLeave`](#_onfiledragleave)

### \_onfocus

```ts
_onfocus = () => void
```

Function that is called when the window becomes the active one.

See also: [`_onblur`](#_onblur)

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
}) => void
```

Function that is called when a button of the mouse is pressed.

See also: [`_onmousemove`](#_onmousemove), [`_onmouseup`](#_onmouseup), [`_onmousewheel`](#_onmousewheel), [`_onmouseleave`](#_onmouseleave), [`Canvas.mousedown`](canvas.md#mousedown)

### \_onmouseleave

```ts
_onmouseleave = () => void
```

Function that is called when the mouse leaves the window: no mouse event comes until it's back.

See also: [`_onmousemove`](#_onmousemove), [`_onmousedown`](#_onmousedown), [`_onmouseup`](#_onmouseup), [`_onmousewheel`](#_onmousewheel), [`Canvas.mousedown`](canvas.md#mousedown)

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
}) => void
```

Function that is called when the mouse moves over the window.

See also: [`_onmousedown`](#_onmousedown), [`_onmouseup`](#_onmouseup), [`_onmousewheel`](#_onmousewheel), [`_onmouseleave`](#_onmouseleave), [`Canvas.mousedown`](canvas.md#mousedown)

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
}) => void
```

Function that is called when a button of the mouse is released.

See also: [`_onmousemove`](#_onmousemove), [`_onmousedown`](#_onmousedown), [`_onmousewheel`](#_onmousewheel), [`_onmouseleave`](#_onmouseleave), [`Canvas.mousedown`](canvas.md#mousedown)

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
}) => void
```

Function that is called when the wheel or the trackpad scrolls.

See also: [`_onmousemove`](#_onmousemove), [`_onmousedown`](#_onmousedown), [`_onmouseup`](#_onmouseup), [`_onmouseleave`](#_onmouseleave), [`Canvas.mousedown`](canvas.md#mousedown)

### \_onsystemtrayclick

```ts
_onsystemtrayclick = (event: {
  /** The id of the item */
  id: string
}) => void
```

Function that is called when an item of the menu given to `setSystemTray()` is chosen.

See also: [`setSystemTray()`](#setsystemtray)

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

See also: [`_ontextinput`](#_ontextinput), [`setTextInputArea()`](#settextinputarea)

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

See also: [`keydown`](#keydown), [`keyup`](#keyup), [`keypress`](#keypress), [`_ontextedit`](#_ontextedit)
