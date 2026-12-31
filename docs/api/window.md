---
title: window
description: "The application window, which is also the global object: window.setSize() is the same as setSize()"
group: Window
---

# window

The application window, which is also the global object: `window.setSize()` is the same as `setSize()`.

You don't create it: `window` is always there. In an application with the DOM (the default), it's also a standard [`Window`](dom/window.md): key, text and mouse input arrives there as DOM events. The DOM uses ten of the functions whose name starts with `_on` for that -- `_onready`, `_onloaded`, `_onuncaught`, `_onfocus`, `_onblur`, `_onmouseleave`, `_ontextedit`, `_ontextselect`, `_onbeforelayout` and `_onafterlayout` -- so don't replace those. The rest are free for the application.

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

The size of nidium's drawing cache, in bytes. It holds textures (images, text, cached drawings) and decoded images. When it's full, the least recently used items are dropped, and rebuilt if they're needed again. The default is 256 MB, or 96 MB on a phone, and the minimum is 8 MB. A smaller budget is applied at once.

```js
// An application that shows many images, on a phone
window.cacheBudget = 64 * 1024 * 1024;
```

### cacheUsage

```ts
readonly cacheUsage: number
```

The number of bytes currently used by the caches that `cacheBudget` limits.

### colorScheme

```ts
readonly colorScheme: "light" | "dark"
```

The appearance of the system, light or dark. `prefers-color-scheme` gives the same answer in CSS and `matchMedia()`. The `colorschemechange` event fires when it changes.

### devicePixelRatio

```ts
readonly devicePixelRatio: number
```

The number of display pixels per point: 2 on a Retina display. On Windows it's the scale of the display the window is on, which isn't always a whole number, and changes when the window goes to a display with another one.

See also: [`Canvas.getContext()`](canvas.md#getcontext)

### innerHeight

```ts
innerHeight: number
```

The height of the window content, in points. Setting it resizes the window.

### innerWidth

```ts
innerWidth: number
```

The width of the window content, in points. Setting it resizes the window.

### keyboardRect

```ts
readonly keyboardRect: { x: number, y: number, width: number, height: number }
```

The area covered by a phone's keyboard, or the area it's moving to, in window points. All zeros when the keyboard is closed, when it floats (on an iPad), and on a desktop. With `keyboardResize` other than `"none"`, the window is above the keyboard, so `y` is the height of the window. The `keyboardchange` event fires when the keyboard starts to move.

### keyboardResize

```ts
keyboardResize: "animated" | "once" | "none"
```

How the window resizes when a phone's keyboard opens or closes. With `"animated"` and `"once"`, the window is the part of the screen above the keyboard. Has no effect on a desktop.

- `"animated"` (the default): the height of the window follows the keyboard at each frame, so content at the bottom (the text field of a chat) moves with it. The layout is computed again at each frame
- `"once"`: the height changes once, when the keyboard starts to move. Content at the bottom jumps to its place, and the layout is computed once
- `"none"`: the window keeps its size and the keyboard covers it. Use `keyboardRect` to move what has to stay visible: the field that has the focus isn't scrolled into view

```js
window.keyboardResize = "once";
```

### left

```ts
left: number
```

The horizontal position of the window on the screen. Setting it moves the window.

### navigator

```ts
readonly navigator: Navigator
```

Describes the runtime, as in a browser. The values are chosen so that npm libraries recognize it.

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

The areas the system covers at the edges of the window, in points. On a phone, that's the status bar and the camera at the top, the home indicator at the bottom, and the sides when the phone is turned. All zeros on a desktop.

The values are the same as `env(safe-area-inset-*)` in CSS. If your application draws with canvases, keep important content inside these insets. The `safeareachange` event fires when they change.

```js
const { top, bottom } = window.safeAreaInsets;
```

### statusBarText

```ts
statusBarText: "auto" | "dark" | "light"
```

The color of the status bar text on a phone: `"dark"` for a light application, `"light"` for a dark one. With `"auto"` (the default), it follows the system appearance. Use `<statusbar>` in the NML to set it from the start. Has no effect on a desktop.

```js
window.statusBarText = "light";
```

### statusBarHidden

```ts
statusBarHidden: boolean
```

Hides the status bar of a phone. Use `<statusbar>hidden</statusbar>` in the NML to hide it from the start. The camera still covers the top of the screen: read `safeAreaInsets`. Has no effect on a desktop.

### homeIndicatorHidden

```ts
homeIndicatorHidden: boolean
```

Hides the home indicator of a phone shortly after the last touch, until the next one. Useful for a video or a game. Has no effect on a desktop.

### edgeGesturesDeferred

```ts
edgeGesturesDeferred: boolean
```

Sends swipes from the edges of a phone's screen to the application first. The system (going home, notifications, control center) only reacts to a second swipe. Useful for a game with controls near the edges. Has no effect on a desktop.

### title

```ts
title: string
```

The window title.

### titleBarButtons

```ts
titleBarButtons: "auto" | "dark" | "light" | "none"
```

The buttons of a window [without title bar](../guide/getting-started/first-application.md#a-window-without-title-bar) (`<titlebar>hidden</titlebar>`). `"none"` removes them, for an application that draws its own. On Windows, `"dark"` and `"light"` set the color of their icons, and `"auto"` (default) follows the background that is under them. On macOS, the system chooses their colors: these three values do the same.

```js
window.titleBarButtons = "light"; // over a dark picture
```

### top

```ts
top: number
```

The vertical position of the window on the screen. Setting it moves the window.

## Methods

### alert()

```ts
alert(message: string): void
```

Shows a message in a system dialog. The application waits until it's closed.

### cancelAnimationFrame()

```ts
cancelAnimationFrame(id: number): void
```

Cancels a callback registered with `requestAnimationFrame()` that hasn't been called yet.

- `id`: The identifier returned by `requestAnimationFrame()`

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

Checks if pressing the mouse at a point would move the window. A window without a title bar can be moved from the canvases that have `windowDrag`.

- `x`: Horizontal position in the window
- `y`: Vertical position in the window
- Returns: true if it would

See also: [`Canvas.windowDrag`](canvas.md#windowdrag)

### exec()

```ts
exec(command: string): string
```

Runs a command in a shell. The application waits until it ends.

- `command`: The command with its arguments
- Returns: the standard output of the command

```js
console.log(window.exec("uname -a"));
```

### haptic()

```ts
haptic(kind: "light" | "medium" | "heavy" | "soft" | "rigid" | "success" | "warning" | "error" | "selection", intensity?: number): boolean
haptic(pattern: { time?: number, duration?: number, intensity?: number, sharpness?: number }[]): boolean
```

Plays haptic feedback on a phone, the same kind the system uses for its own controls.

- `"light"`, `"medium"`, `"heavy"`, `"soft"`, `"rigid"`: an impact (something lands, snaps or collides). Its `intensity` goes from 0 to 1 (1 by default)
- `"success"`, `"warning"`, `"error"`: the end of an action
- `"selection"`: a value that changes (a picker, a slider that steps)
- `pattern`: A list of taps (`duration` 0) and continuous buzzes. Each one has its `time` from the start, in seconds, its `intensity` and its `sharpness` (0 to 1, from soft to crisp)
- Returns: `true` if it's played, `false` where there are no haptics (a desktop). A pattern also needs hardware that supports it, which the iOS simulator doesn't have

Throws for any other kind.

```js
haptic("selection");                      // a picker moved to the next value
haptic([{ time: 0, intensity: 0.8 }, { time: 0.1, duration: 0.3, intensity: 0.4, sharpness: 0.2 }]);
```

### isFullscreen()

```ts
isFullscreen(): boolean
```

Checks if the window fills the display.

- Returns: true if it does

### isMaximized()

```ts
isMaximized(): boolean
```

Checks if the window is maximized.

- Returns: true if it is

See also: [`maximize()`](#maximize)

### maximize()

```ts
maximize(): void
```

Makes the window as large as its display allows, as its button does. A window that can't be resized doesn't change. The `resize` event fires when the size changes.

See also: [`restore()`](#restore), [`isMaximized()`](#ismaximized)

### minimize()

```ts
minimize(): void
```

Hides the window in the Dock or the taskbar, as its button does. The application keeps running.

See also: [`restore()`](#restore)

### mouse()

```ts
mouse(phase: string, x: number, y: number, button?: number): void
```

Simulates the mouse of the system, for tests. The element under the mouse gets the events at the start of the next frame.

- `phase`: `"move"`, `"down"` or `"up"`
- `x`: Horizontal position in the window
- `y`: Vertical position in the window
- `button`: 1 for the left button, 2 for the middle one, 3 for the right one. Default: `1`

```js
window.mouse("move", 100, 40);
window.mouse("down", 100, 40);
window.mouse("up", 100, 40);
```

See also: [`scrollWheel()`](#scrollwheel)

### nativeModule()

```ts
nativeModule(name: string): object
```

Returns the exports of a [native module](../guide/native/native-modules.md) linked into the application. Use it where nothing can be imported: in the code of a `Thread`, and in the JavaScript of an audio node that runs on the audio thread. In the main context, `import x from "name"` returns the same object. Throws when no module with that name is linked.

```js
const decoder = nativeModule("decoder");
```

### notify()

```ts
notify(title: string, body: string, sound?: boolean): void
```

Shows a system notification.

- `sound`: Plays a sound. Default: `false`. Ignored on Linux

Does nothing on Windows yet.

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

Lets the user pick a directory on macOS and Windows. On Linux, it opens the file dialog.

- `fn`: Called with the choice
  - `files`: The directory, in an array

### openFileDialog()

```ts
openFileDialog(types: string[] | null, fn: (files: File[]) => void): void
```

Lets the user pick files.

- `types`: The extensions the user can pick, or null for all
- `fn`: Called with the choice
  - `files`: The files. Empty when the user cancels, and always empty on iOS, which has no file dialog yet

```js
window.openFileDialog(["png", "jpg"], (files) => {
    for (const file of files) console.log(file.filename);
});
```

### saveFileDialog()

```ts
saveFileDialog(options: {
    name?: string;
    directory?: string;
    types?: string[];
} | null, fn: (path: string | null) => void): void
```

Asks the user where to save a file. The file isn't created nor written: do it with [`node:fs`](node-fs.md).

- `options`: What the dialog shows, or null
  - `name`: The suggested name
  - `directory`: The path of the directory it opens in. By default, the system chooses
  - `types`: The extensions the file can have. The first one is added to a name that has none of them
- `fn`: Called with the choice, after `saveFileDialog()` returned
  - `path`: The absolute path of the file, or null when the user cancels. Always null on iOS, which has no file dialog yet

The system asks before it gives the path of a file that exists: writing to it replaces it.

```js
import { writeFile } from "node:fs/promises";

window.saveFileDialog({ name: "Drawing.json", types: ["json"] }, async (path) => {
    if (path) await writeFile(path, JSON.stringify(drawing));
});
```

### openURL()

```ts
openURL(url: string): void
```

Opens a URL in the user's browser. On Windows, only `http:`, `https:` and `mailto:` URLs are opened. Does nothing on Linux.

### quit()

```ts
quit(): void
```

Ends the application, once the current script returns.

See also: [`process.exit()`](process.md#exit)

### pinch()

```ts
pinch(x: number, y: number, scale: number): void
```

Simulates a pinch on the trackpad, for tests. It sends a [`wheel`](dom/mouseevent.md#wheel) event with `ctrlKey` set.

- `x`: Horizontal position of the mouse
- `y`: Vertical position of the mouse
- `scale`: How much the fingers opened: 1.1 zooms in, 0.9 zooms out

See also: [`scrollWheel()`](#scrollwheel)

### requestAnimationFrame()

```ts
requestAnimationFrame(fn: (timestamp: number) => void): number
```

Calls a function at the start of the next frame.

Frames follow the refresh rate of the display. An application with nothing to draw doesn't get any. A callback that always requests the next frame keeps the application drawing. The callbacks of a frame are called in the order they were registered.

- `fn`: The function
  - `timestamp`: The time of the frame in milliseconds (with decimals), on the same clock as `performance.now()`. On macOS and Windows, it's the time at which the frame will be displayed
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

Resizes the window several times in a row, as when the user drags its edge. Meant for tests.

- `sizes`: Width and height of each step, one after the other

```js
window.resizeByUser([800, 600, 820, 610, 840, 620]);
```

### restore()

```ts
restore(): void
```

Gives a maximized or minimized window the size and the place it had before.

See also: [`maximize()`](#maximize), [`minimize()`](#minimize)

### scrollWheel()

```ts
scrollWheel(x: number, y: number, dx: number, dy: number, state?: number, flags?: number): void
```

Simulates a scroll from the system, for tests. For a pinch, see [`pinch()`](#pinch).

- `x`: Horizontal position of the mouse
- `y`: Vertical position of the mouse
- `dx`: Horizontal distance in points
- `dy`: Vertical distance in points
- `state`: 0 starts a gesture, 1 moves, 2 ends it. Default: `1`
- `flags`: 1 for a gesture, 3 for its momentum, 0 for a notch of a mouse wheel. Default: `0`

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

Makes the window fill the display, or restores it. The size changes a moment later, as for any resize.

- `fullscreen`: True to fill the display

### setPosition()

```ts
setPosition(x: number | null, y: number | null): void
```

Moves the window. Pass `null` to leave an axis as it is.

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
  /** The icon */
  icon: Image
  /** The items of the menu */
  menu: {
    /** The id passed to `_onsystemtrayclick()` */
    id: string
    /** The text */
    title: string
  }[]
}): void
```

Puts an icon with a menu in the system menu bar (macOS only).

- `config`: The icon and its menu

```js
const icon = new Image();
icon.addEventListener("load", () => window.setSystemTray({ icon, menu: [{ id: "open", title: "Open" }] }));
icon.src = "icon.png";

window._onsystemtrayclick = (e) => console.log(e.id);
```

### setTextInputArea()

```ts
setTextInputArea(x: number, y: number, width: number, height: number): void
```

Tells the system where the caret is while the user types. Input methods open next to it (composition candidates, emojis).

- `x`: Left of the caret in the window
- `y`: Top of the caret in the window
- `width`: Width of the caret
- `height`: Height of the caret

### setTextInputLayout()

```ts
setTextInputLayout(canvas: Canvas | null, paragraph: Paragraph | null, x: number, y: number, caretColor?: number): boolean
```

Tells the system where the text of the focused field is drawn: `paragraph`, at `x`, `y` in `canvas`. A DOM text field does it for you.

Call it after `startTextInput()`, and again when the text is drawn elsewhere (when it scrolls in the field). Pass `null` when the text isn't known.

On a phone, the system then draws the caret, the selection and its handles, the magnifier and the menu (cut, copy, paste). It asks the paragraph for the position of each character, and of the lines above and below (for the arrow keys of a keyboard).

- `canvas`: The canvas of the field
- `paragraph`: The text of the field, with the same offsets: a password draws a dot for each UTF-16 code unit
- `x`, `y`: Position of the paragraph in the canvas
- `caretColor`: Color of the caret and the selection (`0xRRGGBBAA`). Default: the system color (`caret-color: auto`)
- Returns: `true` if the system draws the caret and the selection. The field shouldn't draw them then

### setTextInputState()

```ts
setTextInputState(text: string, selectionStart: number, selectionEnd: number): void
```

Tells the system the content of the focused field: its text and its selection (offsets in UTF-16 code units, like `selectionStart` in the DOM). On a phone, the on-screen keyboard uses it to correct and predict words, and to capitalize the start of sentences. A DOM text field does it for you.

Call it after `startTextInput()` and whenever the field changes. Call it again after each `_ontextinput`, `_ontextedit` or `_ontextselect`, even if the field refused the change.

### touch()

```ts
touch(phase: string, id: number, x: number, y: number): void
```

Simulates a finger on a touch screen, for tests. The application gets a `finger` event, the first finger also acts as the mouse, and a finger scrolls what it drags.

- `phase`: `"start"`, `"move"`, `"end"` or `"cancel"`
- `id`: Identifier of the finger, the same from its start to its end
- `x`, `y`: Position in the window, in points

### startTextInput()

```ts
startTextInput(options?: {
    type?: string, enterKey?: string, autocapitalize?: string,
    autocorrect?: boolean, multiline?: boolean
}): void
```

Tells the system that the user is about to type. On a touch screen, the on-screen keyboard opens, set up as `options` says. With a physical keyboard, the on-screen one doesn't open, and the user can type even if you don't call this function.

A DOM text field does it for you when it gets the focus, from its attributes (`type`, `inputmode`, `enterkeyhint`, `autocapitalize`, `autocorrect`).

- `type`: The kind of text: `"text"` (the default), `"email"`, `"url"`, `"tel"`, `"number"`, `"decimal"`, `"search"` or `"password"`
- `enterKey`: The label of the return key: `"enter"` (the default), `"done"`, `"go"`, `"next"`, `"previous"`, `"search"` or `"send"`
- `autocapitalize`: `"none"`, `"sentences"` (the default), `"words"` or `"characters"`
- `autocorrect`: True to correct the words the user types (`true` by default)
- `multiline`: True if the return key inserts a new line (`false` by default)

### stopTextInput()

```ts
stopTextInput(): void
```

Tells the system that the user is done typing: the on-screen keyboard closes. A DOM text field does it for you when it loses the focus.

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

Fired when a key is pressed. `window._onkeydown` is also called, with the same fields, but with a plain object: `preventDefault()` is only on the event here.

This event is for the key itself. For the text, see `Window.keypress` and `Window._ontextinput`.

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

Fired when the areas the system covers at the edges of the window change (when the phone is turned). The event contains the new `safeAreaInsets`. In a document, it's a plain `Event` on `window`: read `window.safeAreaInsets`.

### openfiles

```ts
addEventListener("openfiles", (event: { files: string[] }) => void)
```

Fired when the user opens documents with your application, on macOS: a double click in the Finder, "Open With", or files dropped on its icon in the Dock. `files` contains their absolute paths.

The files that start the application, and the ones that come before you listen, are kept: you get them once you add the listener. Only a listener does this, not an `onopenfiles` property.

```js
import { readFile } from "node:fs/promises";

window.addEventListener("openfiles", async (event) => {
    for (const path of event.files) open(path, await readFile(path));
});
```

To declare the documents your application opens, see [An application for macOS](../guide/getting-started/macos.md#its-documents).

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

Fired when the keyboard of a phone starts to move. The event contains the area it moves to (the new `keyboardRect`) and the duration of the movement, in seconds. In a document, it's an `Event` on `window` with a `duration`: read `window.keyboardRect`.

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

Fired while an input method composes text (Japanese, Chinese...). In `compositionupdate`, `data` is the text so far. It's empty in the two others. In a document, listen to the [composition events](dom/inputevent.md) of the field instead.

### colorschemechange

```ts
addEventListener("colorschemechange", (event: { scheme: "light" | "dark" }) => void)
```

Fired when the system switches between its light and dark appearance. The event contains the new `colorScheme`. In a document, it's a plain `Event` on `window`: read `window.colorScheme`. There, styles that depend on `prefers-color-scheme` update at the next frame, and `matchMedia()` lists fire their `change` event.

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

Fired for each finger on a touch screen. The first finger down also acts as the mouse (`mousedown`, `mouseup`...), as in a browser, and a moving finger scrolls what it drags. Call `preventDefault()` to handle the finger yourself: it doesn't scroll anything, and if you prevent `start`, it produces no mouse events. A document gets its own pointer and touch events from it (`pointerType: "touch"`, `TouchEvent`).

### keypress

```ts
addEventListener("keypress", (event: {
  /** The text: a character or more */
  char: string
}) => void)
```

Fired when the keyboard types text, once the keyboard layout, dead keys and input methods have been applied.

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

Fired when a key is released. `window._onkeyup` is also called, with the same fields, but with a plain object: `preventDefault()` is only on the event here.

This event is for the key itself. For the text, see `Window.keypress` and `Window._ontextinput`.

```js
window.addEventListener("keyup", (e) => {
    if (e.keyCode == 13) console.log("Enter");
});
```

### ready

```ts
addEventListener("ready", () => void)
```

Fired when the layout of the application is ready. Scripts can add their content to the window from there.

```js
window.addEventListener("ready", () => console.log("ready"));
```

> The callbacks below are not events, and what they receive is not an [`Event`](events.md): the
> engine calls the property itself, with a **plain object**. It has the fields listed and nothing
> else -- no `preventDefault()`, no `stopPropagation()`, no `target`, and no prototype of its own.
> Its fields are read-only, except on `_onkeydown`, `_onkeyup` and `_onassetready`, where they can be
> written. `JSON.stringify()` gives you all of them either way.
>
> To cancel something, or to stop it going further, listen for an event instead of using a
> callback. In an application with the DOM, `addEventListener()` on a node or on `document` gives
> the event of the web, with its methods. On `window` itself, the events the engine fires -- the
> key, composition and `finger` ones, `openfiles`, and those whose name ends in `change` -- are an
> [`Event`](events.md), which has `preventDefault()` and `stopPropagation()`. `ready` is the one
> exception: in an application without the DOM it carries a plain object too.
>
> One press of a mouse button calls `window._onmousedown` with a plain object **and** fires
> `mousedown` on the document with a `MouseEvent`: use whichever suits, but only the second can be
> cancelled.

### \_onafterlayout

```ts
_onafterlayout = () => boolean | void
```

Called at each frame, after the layout. Return `true` to compute the layout again (at most 4 times per frame).

Return `null` to say the call had nothing to do, which is what `true` says in `_onbeforelayout`: here `true` already means "lay it out again", so it can't mean both.

The DOM uses this function: don't replace it in an application that has the DOM.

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

Called when an asset of the application is loaded.

### \_onbeforeclose

```ts
_onbeforeclose = () => boolean | void
```

Called when the user closes the window or quits. Return `false` to stay open.

```js
window._onbeforeclose = () => {
    return saved;     // false: the window stays open
};
```

### \_onbeforelayout

```ts
_onbeforelayout = () => boolean | void
```

Called at each frame, after the `requestAnimationFrame()` callbacks and before the layout. Use it for code that places canvases.

Return `true` when the call had nothing to do. A frame runs whenever JS was entered since the last one, and this hook and `_onafterlayout` are entered at every frame, so an application that never says they were idle keeps the engine drawing for nothing.

The DOM uses this function: don't replace it in an application that has the DOM.

### \_onblur

```ts
_onblur = () => void
```

Called when the window is no longer the active one.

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

Called while files are dragged over the window (macOS). Return `true` to keep accepting them. Without this function, the drop is refused.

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

Called when files are dragged into the window (macOS). Return `true` to accept them.

### \_onFileDragLeave

```ts
_onFileDragLeave = (event: {
  /** Always 0: the system doesn't say where the files left */
  x: number
  /** Always 0 */
  y: number
  /** Always 0 */
  clientX: number
  /** Always 0 */
  clientY: number
  /** The files */
  files: File[]
}) => void
```

Called when the dragged files leave the window (macOS).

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

Called when files are dropped on the window (macOS). Return `true` if you handled them.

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

Called when the window becomes the active one.

### \_onkeydown

```ts
_onkeydown = (event: {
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
}) => void
```

Called when a key is pressed, with the fields of the [`keydown`](#keydown) event but in a plain
object. Prefer the event: this is the older of the two.

### \_onkeyup

```ts
_onkeyup = (event: {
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
}) => void
```

Called when a key is released, with the fields of the [`keyup`](#keyup) event but in a plain object.

### \_onloaded

```ts
_onloaded = () => void
```

Called once the module scripts of `<assets>` have run, after `_onready()`. The window shows the application from then on. In an application with the DOM this is what fires `DOMContentLoaded` and `ready`.

The DOM uses this function: don't replace it in an application that has the DOM.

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
  /** Only there, and true, when a finger made it */
  touch?: boolean
  /** Only there, and true, when the system took the press back */
  cancelled?: boolean
}) => void
```

Called when a mouse button is pressed.

See also: [`Canvas.mousedown`](canvas.md#mousedown)

### \_onmouseleave

```ts
_onmouseleave = () => void
```

Called when the mouse leaves the window. There are no more mouse events until it comes back.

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

Called when the mouse moves over the window.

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
  /** Only there, and true, when a finger made it */
  touch?: boolean
  /** Only there, and true, when the system took the press back */
  cancelled?: boolean
}) => void
```

Called when a mouse button is released.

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

Called when the wheel or the trackpad scrolls, and for a pinch on a trackpad, with `ctrlKey` set.

See also: [`Canvas.mousedown`](canvas.md#mousedown)

### \_onready

```ts
_onready = (layout: object[]) => void
```

Called once the layout of the NML is ready and before the module scripts run, as a deferred script of HTML would be. `layout` is the tree the markup describes, which the DOM turns into the document; it's an empty array when the NML places nothing.

The DOM uses this function: don't replace it in an application that has the DOM.

### \_onsystemtrayclick

```ts
_onsystemtrayclick = (event: {
  /** The id of the item */
  id: string
}) => void
```

Called when the user chooses an item in the menu set with `setSystemTray()`.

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

Called while text is being composed: after a dead key (an accent waiting for its letter), or with an input method (Japanese, Chinese...).

The text isn't typed yet: it replaces the text of the previous call, and an empty text ends the composition. The final text arrives in `_ontextinput`.

### \_ontextinput

```ts
_ontextinput = (event: {
  /** The text */
  val: string
}) => void
```

Called when the keyboard types text.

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

Called when the system moves the caret or changes the selection in the field. This happens when a finger moves the caret on the keyboard of a phone, and before a word is replaced (a correction, a prediction): the word is selected, then the new text arrives in `_ontextinput`.

### \_onuncaught

```ts
_onuncaught = (
  exception: any,
  promise: Promise<any> | null,
  script: string,
  line: number,
  column: number
) => boolean | void
```

Called for an error nothing caught, and for a promise whose rejection nothing handled -- `promise` is that promise, and null for an error. Return `true` to say it was dealt with: the engine then says nothing about it.

This one is a property of the global object rather than of a window, and `window` is the global object.

The DOM uses this function: don't replace it in an application that has the DOM.
