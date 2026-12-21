---
title: Window and input
---

# Window and input

This page covers what nidium gives every application around its canvases: the `window` object
(the global object: size, title, frames, dialogs, notifications, keyboard, text input, mouse, files
dropped on the window), the native `document` object (fonts, frame statistics, the clipboard, reading the
window back), the `Image` class, and the environment variables that change how nidium runs. It
describes the native objects, which an application with `<application dom="none">` has as they are. In a
standard application (the default) the global object becomes a DOM `Window`, `document` a DOM `Document` (the native functions below are copied onto it), and
`Image` is `HTMLImageElement`: input arrives there as DOM events, see [The standard DOM](../dom/overview.md).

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

The window opens with the size of the `<viewport>` of the NML file (`<viewport>1024x768</viewport>`),
its `<title>`, and is resizable by the user only with `<resizable>true</resizable>` (see
[Your first application](../getting-started/first-application.md)).

| Property | |
|---|---|
| `innerWidth`, `innerHeight` | Size of the content of the window, in points. Setting one resizes the window. `outerWidth`/`outerHeight` are the same. |
| `left`, `top` | Position of the window on the screen. Setting one moves it. |
| `title` | Title of the window, read and set. |
| `devicePixelRatio` | Pixels per point of the display (2 on a Retina display, 1 on Linux). |
| `cacheBudget` | How many bytes nidium keeps to draw faster (textures, decoded pictures): 256 MB by default, 96 MB on a phone. Over it, what was used the longest ago is dropped. At least 8 MB; 0 or less throws. `cacheUsage` is what is kept now. See [Performance](../concepts/performance.md#memory). |
| `__nidium__` | `{ version, build, revision }`, and `gpu` (the WebGPU object, on macOS and iOS). |

| Method | |
|---|---|
| `setSize(width, height)` | Resizes the window. |
| `setFrame(x, y, width, height)` | Moves and resizes; `x` and `y` can be `"center"`. |
| `setPosition(x, y)` | Moves; `null` or `undefined` leaves that axis. |
| `center()` | Centers the window on the screen. |
| `setFullscreen(on)` / `isFullscreen()` | The window alone on its display, without title bar nor what the desktop has around it; or back to what it was. Its size changes a moment later, as for any resize. |
| `close()` / `open()` | Hides / shows the window. The application keeps running. |
| `quit()` | Ends the application, after the current script returns (asynchronous). |

The root canvas follows the window: when its size changes, the layout is computed again and canvases
whose size depends on it get a `resize` event ([Canvas and 2D](canvas.md)). The native window has no
`resize` event of its own (the DOM fires one in a standard application).

Ctrl+R reloads the application; the key never reaches the scripts.

## Frames: requestAnimationFrame

`requestAnimationFrame(callback)` returns an id; `cancelAnimationFrame(id)` cancels it. The callbacks run
at the start of the next frame, in the order they were registered, with one argument: the time on the
clock of `performance.now()` (on macOS, the time the frame will be displayed: frames are paced by the
display). A callback registered during a frame runs at the next one.

What happens in a frame, in order: the `requestAnimationFrame()` callbacks, the layout, then for each
canvas that is displayed its `resize` and `paint` events, the composition of the window (skipped when it
would show the same picture, partial on macOS), then the mouse events of the canvases. See
[How nidium is designed](../concepts/architecture.md).

A frame only runs when something may have changed: some JS ran (a timer, a callback, an event), a message
arrived, the window got an event, or a `requestAnimationFrame()` callback waits. An application at rest
runs no frame and uses no CPU. A loop of `requestAnimationFrame()` that never stops runs the layout at
every refresh even when nothing is drawn: stop it when nothing moves.

Two hooks are called by every frame, for code that places canvases (the DOM uses them; don't replace them
in a standard application): `window._onbeforelayout()`, after the callbacks and before the layout, and
`window._onafterlayout()`, after it: return `true` to have the layout computed again (4 times at most per
frame).

## Keyboard and text input

Keys and text come to the window, not to canvases.

**Keys.** `window.addEventListener("keydown", fn)` and `"keyup"` (or `window.on(...)`). The event has:

| Field | |
|---|---|
| `keyCode` | The `keyCode` of the DOM: `"A"`-`"Z"` 65-90, digits 48-57, Enter 13, Backspace 8, Tab 9, Escape 27, Space 32, arrows 37-40, Page Up/Down 33/34, End 35, Home 36, Insert 45, Delete 46, F1-F24 112-135, Shift 16, Ctrl 17, Alt 18, Meta (Cmd) 91, `;` 186, `=` 187, `,` 188, `-` 189, `.` 190, `/` 191, `` ` `` 192, `[` 219, `\` 220, `]` 221, `'` 222, keypad digits 96-105. The key, not the character: the same on every layout for letters. Other ASCII punctuation and unlisted keys give 0. |
| `location` | 1 left modifier, 2 right modifier, 3 numeric keypad, 0 otherwise. |
| `altKey`, `ctrlKey`, `shiftKey`, `metaKey` | Modifiers held (also true on the key event of the modifier itself). |
| `repeat` | Auto-repeat of a held key. |
| `spaceKey` | `keyCode == 32`. |

`preventDefault()` and `stopPropagation()` exist; nothing native acts on them. The older callbacks
`window._onkeydown(e)` / `_onkeyup(e)` get the same fields.

**Typed text.** What the keyboard types (after the layout of the keyboard, dead keys and input methods)
comes as text, not keys:

- `window.addEventListener("keypress", fn)`: `e.char`, the text typed (a character or more);
- then `window._ontextinput(e)`: `e.val`, the same text.

**Text being composed** (the accent of a dead key, an input method for Chinese or Japanese):
`window._ontextedit(e)` with `e.val` (the text being composed), `e.start` (its caret, in characters) and
`e.length` (what is selected after it, -1 when unknown), at each change; an empty `e.val` ends the
composition, just before the result comes through `keypress`/`_ontextinput`. Show `e.val` at the caret,
underlined. `window.setTextInputArea(x, y, width, height)` tells the system where the caret is in the
window, so it puts what it shows (candidates, emoji picker) next to it. The window also fires
`compositionstart`, `compositionupdate` (`e.data`) and `compositionend` events, all three at each change of
the composition: `_ontextedit` is the useful one.

```js
let text = "", composing = "";
window._ontextinput = (e) => { text += e.val; composing = ""; repaint(); };
window._ontextedit  = (e) => { composing = e.val; repaint(); };
window.on("keydown", (e) => { if (e.keyCode == 8) { text = text.slice(0, -1); repaint(); } });
```

Tests give keys as nidium does: `window.fireEvent("keydown", { keyCode: 65 })`,
`window.fireEvent("keypress", { char: "a" })`, `window._ontextedit({ val: "e", start: 1 })`.

## Mouse, focus, closing

Mouse events go to canvases ([Canvas and 2D](canvas.md#events)). The window also has callbacks, called at once
(not at the next frame):

| Callback | Argument |
|---|---|
| `window._onmousemove(e)` | `x`, `y`, `clientX`, `clientY` (in the window), `xrel`, `yrel`, `shiftKey`, `ctrlKey`, `altKey`, `metaKey` |
| `window._onmousedown(e)`, `_onmouseup(e)` | `x`, `y`, `clientX`, `clientY`, `which` (1 left, 2 middle, 3 right), and the same modifier keys |
| `window._onmouseleave()` | The mouse left the window: no mouse event comes until it's back. |
| `window._onfocus()`, `_onblur()` | The window became, or stopped being, the active window. |
| `window._onbeforeclose()` | The user closes the window or quits: return `false` to stay open. |

The wheel scrolls canvases with `scrollableX`/`scrollableY`, and is a `mousewheel` event of the canvases under
the mouse ([Canvas and 2D](canvas.md#scrolling)). `window._onmousewheel(e)` is called first (`e.xrel`, `e.yrel`: points,
positive away from the user; `e.x`, `e.y`). `window.scrollWheel()` scrolls as the system does, for tests.

## Phones and dark mode

- `window.safeAreaInsets` (`{ top, right, bottom, left }`) is what the notch and the rounded corners cover.
  `safeareachange` is fired when it changes.
- `window.keyboardRect` is where the on-screen keyboard is, and `keyboardchange` is fired when it moves.
  `window.keyboardResize` (`"animated"`, `"once"`, `"none"`) says how the content makes room for it.
- `window.startTextInput()` shows the on-screen keyboard and `stopTextInput()` hides it. The text fields of the DOM call
  them; with `dom="none"` you do.
- `window.colorScheme` is `"light"` or `"dark"`, and `colorschemechange` is fired when it changes.
- For `statusBarText`, `statusBarHidden`, `homeIndicatorHidden`, `edgeGesturesDeferred`, `haptic()` and the `finger`
  event, see [`window`](../../api/window.md).

## Dialogs, notifications, system

| Method | |
|---|---|
| `openFileDialog(types, callback)` | Lets the user pick files. `types`: an array of extensions (`["png", "jpg"]`) or `null`. `callback(files)` gets an array of `File` objects ([Files and storage](../system/files.md)), empty when the user cancels (macOS). Multiple selection is allowed. |
| `openDirDialog(callback)` | Lets the user pick a directory (macOS; on Linux it's the file dialog). |
| `alert(message)` | A modal alert box: the loop is blocked until it's closed. |
| `notify(title, body, sound)` | A notification of the system; `sound` is a boolean. |
| `openURL(url)` | Opens a URL in the browser of the system. Does nothing on Linux. |
| `exec(command)` | Runs a shell command (`/bin/sh -c`) and returns what it wrote on its standard output. Blocks the loop until it ends. |
| `setSystemTray({ icon, menu })` | An icon in the menu bar (macOS only; does nothing on Linux): `icon` an `Image`, `menu` an array of `{ title, id }`. A click calls `window._onsystemtrayclick({ id })`. |

On macOS the file dialogs are sheets: the loop keeps running and the callback comes later. On Linux they
are GTK dialogs, modal: the loop waits. On iOS there is no file dialog yet (the callback gets an empty array at
once), `alert()` only writes to the log, and `exec()` doesn't exist.

## Files dropped on the window

Files dragged from the Finder onto the window (macOS) call, if they exist:

| Callback | |
|---|---|
| `window._onFileDragEnter(e)` | Files enter the window. Return `true` to accept them. |
| `window._onFileDrag(e)` | They move over the window. Return `true` to keep accepting them (if this function doesn't exist, the drop is refused). |
| `window._onFileDrop(e)` | They are dropped. Return `true` when handled. |
| `window._onFileDragLeave(e)` | They left the window. |

`e` has `x`, `y` (`clientX`, `clientY`) and `files`, an array of `File` objects. Always return a boolean
from the first three.

```js
window._onFileDragEnter = () => true;
window._onFileDrag = () => true;
window._onFileDrop = (e) => { for (const f of e.files) console.log(f.filename); return true; };
```

## The document object

The native `document` (class `NidiumDocument`):

| Method | |
|---|---|
| `canvas` | With `<application dom="none">` only: a canvas that fills the window and follows its size, to add canvases to (`document.canvas.add(c)`). |
| `addToRootCanvas(canvas)` | Adds a canvas to the root canvas of the window ([Canvas and 2D](canvas.md)). Keep a reference to it. |
| `loadFont({ file, name })` | Loads a font file under a name, for the 2D context and paragraphs. Returns `true` when loaded. See [Text](text.md#fonts). |
| `getFrameStats()` | See [Measuring frames](#measuring-frames). |
| `setPasteBuffer(text)`, `getPasteBuffer()` | Writes and reads the clipboard of the system (text only; `null` when it has none). This is the real clipboard of the user. |
| `getScreenData()` | The pixels of the window: `{ width, height, data }`, in pixels of the display, RGBA. Call it once, wait a frame or two (a `setTimeout` of 100 ms), and call it again: that works with every build. Reads back the whole window from the GPU: for tests, not for each frame. |
| `toDataArray()` | `{ width, height, data }` where `data` holds a PNG of the window. |
| `getCanvasById(id)`, `getCanvasByIdx(idx)` | A canvas by its `id` or `idx`, or `null`. |
| `showFPS(true)` | Shows a bar with the frame rate at the bottom of the window. |
| `run(path)` | Stops the application and starts the NML file at `path` (or the same one again). |
| `parseNML(string)` | The layout tree of an NML string, as nidium reads the `<layout>` of an NML file (XML). |

## Image

`Image` loads a picture for `drawImage()`, `createPattern()`, WebGL and WebGPU textures. It isn't a
global in a standard application, where `Image` makes an `<img>` ([The standard DOM](../dom/overview.md)).

```js
const img = new Image();
img.onload = () => ctx.drawImage(img, 0, 0, img.width, img.height);
img.onerror = (e) => console.log("can't load:", e.error);
img.src = "images/logo.png";
```

- `src` takes:
  - a string: a path relative to the application, or a URL of a scheme nidium reads (`http://`,
    `https://`, `embed://`, `user://`, `private://`: see [Files and storage](../system/files.md)). Paths can't leave the
    directory of the application: such a path throws "Invalid path". `data:` URLs aren't read (decode the
    base64 to an `ArrayBuffer` and give that);
  - an `ArrayBuffer` with the bytes of an image file (PNG, JPEG...);
  - a `File` object.
- Events `load` and `error` (`e.error`: a message), always asynchronous, also as `onload`/`onerror`.
  `addEventListener()` works too.
- `width`, `height`: 0 until loaded. They are pixels of the picture: drawn with `drawImage(img, x, y)`
  an image takes `width` × `height` points.
- `src` reads `""` before loading, the full path after, and `undefined` for an image made from bytes.
- Formats: on macOS, what CoreGraphics decodes (PNG, JPEG, GIF, WebP, HEIC, TIFF, BMP...); on Linux PNG,
  JPEG and WebP (no GIF).
- Cost: an image is read and decoded in the background, before `load` is fired. The first draw sends it to the
  GPU. Two kinds are still decoded on the main thread, when they are first drawn: JPEGs on Linux, and pictures too
  big for the cache of decoded pictures (`window.cacheBudget`).

## Measuring frames

`document.getFrameStats()` returns counters since the start:

| Field | |
|---|---|
| `frames` | Frames run (callbacks, layout, events). |
| `drawn` | Frames that drew the window. A frame that would show the same picture draws nothing. |
| `partial` | Frames that drew only a part of the window (macOS). |
| `pixels` | Pixels drawn in all. |
| `backdrops` | Times what is under a canvas was filtered for its [background effect](canvas.md#background-effects-blur-filters-shaders). |
| `mismatches` | Frames whose partial redraw differed from a full one (only with `NIDIUM_VERIFY_REDRAW=1`). |

Compare two readings: a timer at 30 Hz that changes nothing visible gives about 30 frames run and 0 drawn
per second; an animation should give as many drawn frames as it changes the picture.

## Environment variables

Set them when starting `nidium`. Unless said otherwise, a variable is on as soon as it's set, whatever
its value (`NIDIUM_NO_FRAME_SKIP=0` turns it on).

| Variable | |
|---|---|
| `NIDIUM_HIDDEN_WINDOW=1` | The window is never shown; on macOS the application has no icon, doesn't come to the front, and writes what a dialog would say (an NML that doesn't parse...) to stderr. Frames are still drawn and the window can be read back: for tests on a desktop somebody uses. `0` or empty: off. |
| `NIDIUM_MUTE=1` | The audio output is silent (the audio graph runs as usual). `0` or empty: off. |
| `NIDIUM_CACHE_BUDGET=<megabytes>` | Another budget for the caches than the default one (`window.cacheBudget`), to try an application with less. |
| `NIDIUM_TRACE_MEMORY=1` | Prints, at most once a second and only while frames run, the memory the system counts to the process and what the caches have of their budget (macOS and iOS). |
| `NIDIUM_VERIFY_REDRAW` | Each partially drawn frame is compared with a full redraw; a difference prints `[redraw] MISMATCH` and counts in `getFrameStats().mismatches`. Slow; for checking. |
| `NIDIUM_NO_PARTIAL_REDRAW` | Draws the whole window at each frame drawn (macOS). |
| `NIDIUM_NO_FRAME_SKIP` | Draws every frame that runs, even when the picture is the same. |
| `NIDIUM_CONTINUOUS_FRAMES` | Runs and draws a frame at every refresh of the display. |
| `NIDIUM_NO_DISPLAY_LINK` | Paces frames with a timer instead of the display (macOS). |
| `NIDIUM_NO_INCREMENTAL_GC` | Every garbage collection runs in one go. |
| `NIDIUM_NO_HW_DECODING` | Videos are decoded by the CPU, not by VideoToolbox ([Video](../media/video.md)). |
| `NIDIUM_WEBGL_DEBUG` | Prints each WebGL error when it happens ([WebGL](webgl.md)). |
| `NIDIUM_MODULE_PATH` | Directories (separated by `:`) where `import` also looks for packages ([Globals and threads](../system/system.md#modules)). |
| `NIDIUM_VERBOSITY` | Log level of the network library (a number). |

## Pitfalls

- In a standard application the window and the document are the DOM's: listen to DOM events there
  (`keydown` on the focused element, `resize` on `window`), and don't replace the `_on...` hooks the DOM
  uses (`_ontextedit`, `_onfocus`, `_onblur`, `_onmouseleave`, `_onbeforelayout`, `_onafterlayout`).
- Typed text doesn't come with `keydown`: `keyCode` is the key, not the character. Use `keypress` /
  `_ontextinput` for text, and `_ontextedit` for dead keys and input methods.
- `getPasteBuffer()`/`setPasteBuffer()` are the real clipboard: tests that copy or paste replace them first.
- `alert()`, `exec()` and (on Linux) the file dialogs block the event loop: no frame, timer or network
  callback runs meanwhile.
- `quit()` is asynchronous: code after it runs.
- The file drop callbacks must return booleans, and `_onFileDrag` must exist for a drop to be accepted.
- `getScreenData()` returns pixels of the display (2× on Retina): multiply point coordinates by
  `devicePixelRatio`.
- `Image` paths are relative to the application and can't leave its directory; `data:` URLs don't load.
- Environment variables other than `NIDIUM_HIDDEN_WINDOW` and `NIDIUM_MUTE` are on whatever their value.
