---
title: Window and input
---

# Window and input

This page covers the native objects every application gets around its canvases: the `window` object
(the global object: size, title, frames, dialogs, notifications, keyboard, text input, mouse, files
dropped on the window), the native `document` object (fonts, frame statistics, the clipboard, reading the
window back), the `Image` class, and the environment variables that change how nidium runs. It
describes the native objects, as you get them in an application with `<application dom="none">`. In a
standard application (the default), the global object becomes a DOM `Window`, `document` a DOM `Document` (the native
functions below are copied onto it), and `Image` is `HTMLImageElement`. Input arrives there as DOM events, see
[The standard DOM](../dom/overview.md).

- [The window](#the-window)
- [Frames: requestAnimationFrame](#frames-requestanimationframe)
- [Keyboard and text input](#keyboard-and-text-input)
- [Mouse, focus, closing](#mouse-focus-closing)
- [Phones and dark mode](#phones-and-dark-mode)
- [Dialogs, notifications, system](#dialogs-notifications-system)
- [Files dropped on the window](#files-dropped-on-the-window)
- [The document object](#the-document-object)
- [Image](#image)
- [Measuring frames](#measuring-frames)
- [Environment variables](#environment-variables)
- [Pitfalls](#pitfalls)

## The window

The window opens with the size set by the `<viewport>` of the NML file (`<viewport>1024x768</viewport>`) and with
its `<title>`. The user can only resize it with `<resizable>true</resizable>` (see
[Your first application](../getting-started/first-application.md)).

| Property | |
|---|---|
| `innerWidth`, `innerHeight` | Size of the window content, in points. Setting one resizes the window. `outerWidth`/`outerHeight` are the same. |
| `left`, `top` | Position of the window on the screen. Setting one moves it. |
| `title` | Title of the window. Can be read and set. |
| `devicePixelRatio` | Pixels per point of the display: 2 on a Retina display, 1 on Linux, the scale of the display on Windows (1.25, 1.5...), where it changes when the window goes to a display with another scale. With the DOM, `resize` and the `change` of `matchMedia()` tell it. |
| `cacheBudget` | The maximum size of nidium's drawing caches (textures, decoded images), in bytes: 256 MB by default, 96 MB on a phone. Over it, the least recently used entries are dropped. At least 8 MB; 0 or less throws. `cacheUsage` is the size used now. See [Performance](../concepts/performance.md#memory). |
| `__nidium__` | `{ version, build, revision }`, and `gpu` (the WebGPU object, on macOS, iOS and Windows). |

| Method | |
|---|---|
| `setSize(width, height)` | Resizes the window. |
| `setFrame(x, y, width, height)` | Moves and resizes; `x` and `y` can be `"center"`. |
| `setPosition(x, y)` | Moves; `null` or `undefined` leaves that axis. |
| `center()` | Centers the window on the screen. |
| `setFullscreen(on)` / `isFullscreen()` | Enters or leaves full screen. The window size changes a moment later, as for any resize. |
| `close()` / `open()` | Hides / shows the window. The application keeps running. |
| `quit()` | Ends the application, after the current script returns (asynchronous). |

The root canvas follows the window: when the window size changes, the layout is computed again and canvases
whose size depends on it get a `resize` event ([Canvas and 2D](canvas.md)). The native window has no
`resize` event of its own (the DOM fires one in a standard application).

Ctrl+R reloads the application; the key never reaches the scripts.

## Frames: requestAnimationFrame

`requestAnimationFrame(callback)` returns an id; `cancelAnimationFrame(id)` cancels it. The callbacks run
at the start of the next frame, in the order they were registered. They receive one argument, a time on the
same clock as `performance.now()` (on macOS and Windows, the time the frame will be displayed: the display
paces the frames). A callback registered during a frame runs at the next one.

A frame runs these steps in order: the `requestAnimationFrame()` callbacks, the layout, then for each
displayed canvas its `resize` and `paint` events, the composition of the window (skipped when nothing visible
would change, partial on macOS and Windows), then the mouse events of the canvases. See
[How nidium is designed](../concepts/architecture.md).

A frame only runs when something may have changed: some JS ran (a timer, a callback, an event), a message
arrived, the window got an event, or a `requestAnimationFrame()` callback is waiting. An application at rest
runs no frame and uses no CPU. A `requestAnimationFrame()` loop that never stops runs the layout at
every refresh even when nothing is drawn: stop it when nothing moves.

Every frame calls two hooks, for code that places canvases (the DOM uses them; don't replace them
in a standard application): `window._onbeforelayout()`, after the callbacks and before the layout, and
`window._onafterlayout()`, after the layout. Return `true` from the second one to have the layout computed again (4
times at most per frame).

## Keyboard and text input

Keys and text go to the window, not to canvases.

**Keys.** `window.addEventListener("keydown", fn)` and `"keyup"` (or `window.on(...)`). The event has these fields:

| Field | |
|---|---|
| `keyCode` | The DOM `keyCode`: `"A"`-`"Z"` 65-90, digits 48-57, Enter 13, Backspace 8, Tab 9, Escape 27, Space 32, arrows 37-40, Page Up/Down 33/34, End 35, Home 36, Insert 45, Delete 46, F1-F24 112-135, Shift 16, Ctrl 17, Alt 18, Meta (Cmd) 91, `;` 186, `=` 187, `,` 188, `-` 189, `.` 190, `/` 191, `` ` `` 192, `[` 219, `\` 220, `]` 221, `'` 222, keypad digits 96-105. It identifies the key, not the character: letters are the same on every layout. Other ASCII punctuation and unlisted keys give 0. |
| `location` | 1 left modifier, 2 right modifier, 3 numeric keypad, 0 otherwise. |
| `altKey`, `ctrlKey`, `shiftKey`, `metaKey` | Modifiers held (also true on the key event of the modifier itself). |
| `repeat` | Auto-repeat of a held key. |
| `spaceKey` | `keyCode == 32`. |

`preventDefault()` and `stopPropagation()` exist, but nothing native acts on them. The older callbacks
`window._onkeydown(e)` / `_onkeyup(e)` get the same fields.

**Typed text.** The text the user types (after the keyboard layout, dead keys and input methods)
arrives as text, not keys:

- `window.addEventListener("keypress", fn)`: `e.char`, the text typed (a character or more);
- then `window._ontextinput(e)`: `e.val`, the same text.

**Text being composed** (the accent of a dead key, an input method for Chinese or Japanese):
`window._ontextedit(e)` is called at each change with `e.val` (the text being composed), `e.start` (its caret, in
characters) and `e.length` (the length of the selection after it, -1 when unknown). An empty `e.val` ends the
composition, just before the result comes through `keypress`/`_ontextinput`. Show `e.val` at the caret,
underlined. Call `window.setTextInputArea(x, y, width, height)` with the position of the caret in the
window, so that the system shows its UI (candidates, emoji picker) next to it. The window also fires
`compositionstart`, `compositionupdate` (`e.data`) and `compositionend` events, all three at each change of
the composition: `_ontextedit` is the useful one.

```js
let text = "", composing = "";
window._ontextinput = (e) => { text += e.val; composing = ""; repaint(); };
window._ontextedit  = (e) => { composing = e.val; repaint(); };
window.addEventListener("keydown", (e) => { if (e.keyCode == 8) { text = text.slice(0, -1); repaint(); } });
```

To simulate keys in a test: `window.fireEvent("keydown", { keyCode: 65 })`,
`window.fireEvent("keypress", { char: "a" })`, `window._ontextedit({ val: "e", start: 1 })`.

## Mouse, focus, closing

Mouse events go to canvases ([Canvas and 2D](canvas.md#events)). The window also has callbacks, called at once
(not at the next frame):

| Callback | Argument |
|---|---|
| `window._onmousemove(e)` | `x`, `y`, `clientX`, `clientY` (in the window), `xrel`, `yrel`, `shiftKey`, `ctrlKey`, `altKey`, `metaKey` |
| `window._onmousedown(e)`, `_onmouseup(e)` | `x`, `y`, `clientX`, `clientY`, `which` (1 left, 2 middle, 3 right), and the same modifier keys |
| `window._onmouseleave()` | The mouse left the window: there are no mouse events until it's back. |
| `window._onfocus()`, `_onblur()` | The window became, or stopped being, the active window. |
| `window._onbeforeclose()` | The user closes the window or quits: return `false` to stay open. |

The wheel scrolls canvases with `scrollableX`/`scrollableY`, and sends a `mousewheel` event to the canvases under
the mouse ([Canvas and 2D](canvas.md#scrolling)). `window._onmousewheel(e)` is called first (`e.xrel`, `e.yrel`: points,
positive away from the user; `e.x`, `e.y`). `window.scrollWheel()` simulates a system scroll, for tests.

## Phones and dark mode

- `window.safeAreaInsets` (`{ top, right, bottom, left }`) is the area covered by the notch and the rounded corners.
  `safeareachange` is fired when it changes.
- `window.keyboardRect` is the area of the on-screen keyboard, and `keyboardchange` is fired when it moves.
  `window.keyboardResize` (`"animated"`, `"once"`, `"none"`) sets how the content makes room for it.
- `window.startTextInput()` shows the on-screen keyboard and `stopTextInput()` hides it. The DOM text fields call
  them for you; with `dom="none"`, call them yourself.
- `window.colorScheme` is `"light"` or `"dark"`, and `colorschemechange` is fired when it changes.
- For `statusBarText`, `statusBarHidden`, `homeIndicatorHidden`, `edgeGesturesDeferred`, `haptic()` and the `finger`
  event, see [`window`](../../api/window.md).

## Dialogs, notifications, system

| Method | |
|---|---|
| `openFileDialog(types, callback)` | Lets the user pick files. `types`: an array of extensions (`["png", "jpg"]`) or `null`. `callback(files)` gets an array of `File` objects ([Files and storage](../system/files.md)), empty when the user cancels. Multiple selection is allowed. |
| `saveFileDialog({ name, directory, types }, callback)` | Asks where to save a file. `callback(path)` gets an absolute path, or `null` when the user cancels. The application writes the file ([`node:fs`](../../api/node-fs.md)). |
| `openDirDialog(callback)` | Lets the user pick a directory. |
| `alert(message)` | A modal alert box: the loop is blocked until it's closed. |
| `notify(title, body, sound)` | Shows a system notification; `sound` is a boolean. Does nothing on Windows yet. |
| `openURL(url)` | Opens a URL in the system browser (only `http:`, `https:` and `mailto:` ones) |
| `exec(command)` | Runs a shell command (`/bin/sh -c`, `cmd /c` on Windows) and returns its standard output. Blocks the loop until it ends. |
| `setSystemTray({ icon, menu })` | Shows an icon in the menu bar (macOS only; does nothing on Windows and Linux): `icon` an `Image`, `menu` an array of `{ title, id }`. A click calls `window._onsystemtrayclick({ id })`. |

The three file dialogs always call their callback after they returned, at the next turn of the loop, whichever
system it is. On macOS they are sheets: the loop keeps running while one is open. On Windows and Linux (GTK) they
are modal, and the loop is blocked until one is answered. On iOS they are the document picker of the system: it
hands the application a copy of the files that were picked, and `saveFileDialog()` asks for a directory and puts
`name` in it, since iOS has no panel that asks where to save. There, `alert()` only writes to the log and
`exec()` doesn't exist.

## Documents opened with the application

On macOS, an application [built with `nidium build`](../getting-started/macos.md#its-documents) can open documents
from the Finder. Their paths come with the `openfiles` event, whether they start the application or it's already
running:

```js
window.addEventListener("openfiles", (event) => {
    for (const path of event.files) console.log(path);
});
```

## Files dropped on the window

When files are dragged from the file manager onto the window, nidium calls these functions if they exist. On iOS
nothing is dropped on a window, so none of them is called there:

| Callback | |
|---|---|
| `window._onFileDragEnter(e)` | Files enter the window. Return `true` to accept them. |
| `window._onFileDrag(e)` | The files move over the window. Return `true` to keep accepting them (if this function doesn't exist, the drop is refused). |
| `window._onFileDrop(e)` | The files are dropped. Return `true` when handled. |
| `window._onFileDragLeave(e)` | The files left the window. |

`e` contains `x`, `y` (`clientX`, `clientY`) and `files`, an array of `File` objects. Always return a boolean
from the first three.

On macOS the real drag is followed: the three first callbacks are called while the files move over the window, and
refusing shows the user that the drop isn't accepted. On Windows and Linux the system only names the files once
they are let go, so the three happen one after the other at that moment, and `_onFileDragLeave` is never called.
[`dropFiles()`](../../api/window.md#dropfiles) does the same thing from a script, for tests.

```js
window._onFileDragEnter = () => true;
window._onFileDrag = () => true;
window._onFileDrop = (e) => { for (const f of e.files) console.log(f.filename); return true; };
```

## The document object

The native `document` (class `NidiumDocument`):

| Method | |
|---|---|
| `canvas` | With `<application dom="none">` only: a canvas that fills the window and follows its size. Add your canvases to it (`document.canvas.add(c)`). |
| `addToRootCanvas(canvas)` | Adds a canvas to the root canvas of the window ([Canvas and 2D](canvas.md)). Keep a reference to it. |
| `loadFont({ file, name })` | Loads a font file under a name, for the 2D context and paragraphs. Returns `true` when loaded. See [Text](text.md#fonts). |
| `getFrameStats()` | See [Measuring frames](#measuring-frames). |
| `setPasteBuffer(text)`, `getPasteBuffer()` | Writes and reads the system clipboard (text only; `null` when it contains none). This is the user's real clipboard. |
| `getScreenData()` | Returns the pixels of the window: `{ width, height, data }`, in display pixels, RGBA. Call it once, wait a frame or two (a `setTimeout` of 100 ms), and call it again: that works with every build. It reads back the whole window from the GPU, so use it for tests, not at each frame. |
| `toDataArray()` | Returns `{ width, height, data }`, where `data` is a PNG of the window. |
| `getCanvasById(id)`, `getCanvasByIdx(idx)` | Returns the canvas with this `id` or `idx`, or `null`. |
| `showFPS(true)` | Shows a bar with the frame rate at the bottom of the window. |
| `run(path)` | Stops the application and starts the NML file at `path` (or the same one again). |
| `parseNML(string)` | Returns the layout tree of an NML string, parsed like the `<layout>` of an NML file (XML). |

## Image

`Image` loads an image for `drawImage()`, `createPattern()`, WebGL and WebGPU textures. This class isn't a
global in a standard application, where `Image` creates an `<img>` ([The standard DOM](../dom/overview.md)).

```js
const img = new Image();
img.addEventListener("load", () => ctx.drawImage(img, 0, 0, img.width, img.height));
img.addEventListener("error", (e) => console.log("can't load:", e.error));
img.src = "images/logo.png";
```

- `src` takes:
  - a string: a path relative to the application, or a URL with a scheme nidium supports (`http://`,
    `https://`, `embed://`, `user://`, `private://`: see [Files and storage](../system/files.md)). Paths can't leave the
    directory of the application: such a path throws "Invalid path". `data:` URLs aren't supported (decode the
    base64 to an `ArrayBuffer` and pass that);
  - an `ArrayBuffer` with the bytes of an image file (PNG, JPEG...);
  - a `File` object.
- Events: `load` and `error` (`e.error`: a message), always asynchronous, also as `onload`/`onerror`.
  `addEventListener()` works too.
- `width`, `height`: 0 until loaded. They are the pixels of the image: `drawImage(img, x, y)`
  draws it over `width` × `height` points.
- `src` reads `""` before loading, the full path after, and `undefined` for an image made from bytes.
- Formats: on macOS, those CoreGraphics decodes (PNG, JPEG, GIF, WebP, HEIC, TIFF, BMP...); on Windows and Linux PNG,
  JPEG and WebP (no GIF).
- Cost: an image is read and decoded in the background, before `load` is fired. The first draw sends it to the
  GPU. Two kinds are still decoded on the main thread, when they are first drawn: JPEGs on Windows and Linux, and images too
  big for the cache of decoded images (`window.cacheBudget`).

## Measuring frames

`document.getFrameStats()` returns counters that start with the application:

| Field | |
|---|---|
| `frames` | Frames run (callbacks, layout, events). |
| `drawn` | Frames that drew the window. A frame where nothing visible changed draws nothing. |
| `partial` | Frames that drew only a part of the window (macOS, Windows). |
| `pixels` | Total number of pixels drawn. |
| `backdrops` | Number of times the content under a canvas was filtered for its [background effect](canvas.md#background-effects-blur-filters-shaders). |
| `moving` | Number of times a moving element or canvas was [drawn in a texture](../concepts/performance.md#moving-a-large-panel) with everything in it. |
| `kept` | Number of textures made for the elements with [`will-change: transform`](../concepts/performance.md#a-board-that-pans-and-zooms). |
| `mismatches` | Frames whose partial redraw differed from a full one (only with `NIDIUM_VERIFY_REDRAW=1`). |

Compare two readings. A timer at 30 Hz that changes nothing visible causes about 30 frames run and 0 drawn
per second; an animation should draw one frame for each visible change.

## Environment variables

Set them when starting `nidium`. Unless noted otherwise, a variable is on as soon as it's set, whatever
its value (`NIDIUM_NO_FRAME_SKIP=0` turns it on).

| Variable | |
|---|---|
| `NIDIUM_HIDDEN_WINDOW=1` | The window is never shown; on macOS the application has no icon, doesn't come to the front, and writes the messages of dialogs (an NML that doesn't parse...) to stderr. The dialogs that ask for a file (`openFileDialog()`, `openDirDialog()`, `saveFileDialog()`) answer with nothing instead of opening, on every platform. Frames are still drawn and the window can be read back: useful for tests on a desktop somebody is using. `0` or empty: off. |
| `NIDIUM_MUTE=1` | The audio output is silent (the audio graph runs as usual). `0` or empty: off. |
| `NIDIUM_CACHE_BUDGET=<megabytes>` | Replaces the default cache budget (`window.cacheBudget`), to try an application with less. |
| `NIDIUM_TRACE_MEMORY=1` | Prints, at most once a second and only while frames run, the memory the system attributes to the process and the part of their budget the caches use (macOS and iOS). |
| `NIDIUM_VERIFY_REDRAW` | Each partially drawn frame is compared with a full redraw; a difference prints `[redraw] MISMATCH` and counts in `getFrameStats().mismatches`. Slow; for checking. |
| `NIDIUM_NO_MOVING_TEXTURE` | Draws the content of a moving panel at each frame instead of keeping it in a texture. |
| `NIDIUM_NO_FRAME_DEADLINE` | Doesn't tell macOS that a frame has a deadline while the user does something, to compare. |
| `NIDIUM_NO_SECTIONS` | Goes through every element at each frame instead of only the parts of the page where something changed, to compare. |
| `NIDIUM_NO_KEPT_TEXTURE` | Draws the elements with `will-change: transform` as the others, to compare. |
| `NIDIUM_NO_PARTIAL_REDRAW` | Draws the whole window at each frame drawn (macOS, Windows). |
| `NIDIUM_NO_FRAME_SKIP` | Draws every frame that runs, even when nothing visible changed. |
| `NIDIUM_CONTINUOUS_FRAMES` | Runs and draws a frame at every refresh of the display. |
| `NIDIUM_NO_DISPLAY_LINK` | Paces frames with a timer instead of the display (macOS). |
| `NIDIUM_NO_REST` | Keeps asking the system for events at each refresh, even when nothing is drawn. |
| `NIDIUM_NO_INCREMENTAL_GC` | Every garbage collection runs in one go. |
| `NIDIUM_NO_HW_DECODING` | Videos are decoded by the CPU instead of the hardware ([Video](../media/video.md)). |
| `NIDIUM_WEBGL_DEBUG` | Prints each WebGL error when it happens ([WebGL](webgl.md)). |
| `NIDIUM_MODULE_PATH` | Directories (separated by `:`, `;` on Windows) where `import` also looks for packages ([Globals and threads](../system/system.md#modules)). |
| `NIDIUM_VERBOSITY` | Log level of the network library (a number). |

## Pitfalls

- In a standard application the window and the document are the DOM's: listen to DOM events there
  (`keydown` on the focused element, `resize` on `window`), and don't replace the `_on...` hooks the DOM
  uses (`_ontextedit`, `_onfocus`, `_onblur`, `_onmouseleave`, `_onbeforelayout`, `_onafterlayout`).
- Typed text doesn't come with `keydown`: `keyCode` identifies the key, not the character. Use `keypress` /
  `_ontextinput` for text, and `_ontextedit` for dead keys and input methods.
- `getPasteBuffer()`/`setPasteBuffer()` use the real clipboard: replace them first in tests that copy or paste.
- `alert()`, `exec()` and (on Windows and Linux) the file dialogs block the event loop: no frame, timer or network
  callback runs meanwhile.
- `quit()` is asynchronous: code after it runs.
- The file drop callbacks must return booleans, and `_onFileDrag` must exist for a drop to be accepted.
- `getScreenData()` returns display pixels (2× on Retina): multiply point coordinates by
  `devicePixelRatio`.
- `Image` paths are relative to the application and can't leave its directory; `data:` URLs don't load.
- Environment variables other than `NIDIUM_HIDDEN_WINDOW` and `NIDIUM_MUTE` are on whatever their value.
