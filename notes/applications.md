# Applications (`src/Embed`)

Read from disk at run time (`embed://` is `src/Embed/`), no rebuild needed. An NML file gets the DOM of the web
(see [dom.md](dom.md)): `<layout>` is HTML, `document` a `Document`. The framework of 2016 (elements that were
canvases, NSS, components, `Elements`, `setAnimation()`) was removed on 2026-12-11. `<application dom="none">`
gives no DOM: the document of nidium, with `document.canvas`, a native `Canvas` that fills the window, for what
draws its canvases itself (the frontend tests, `tests/bench`, `examples/contacts/canvas`). Examples:
`examples/dom-showcase` (a copy of the one of nidium-demo since 2026-12-27, with media that can be published: the film and the song there
can't), and `~/dev/nidium-demo/demos/` (`dom-form`, `onde`, `vue`, `vite-vue`: the hello world of Vite with Vue,
TypeScript and single file components, see its README; `kitchen/`, `hud/` and `showcase/` were made with the old
framework and don't run anymore).

- `preload.js` is a module (`NML::loadDefaultItems()`): it imports the DOM, then `__nidiumPreload()` (called with
  the attributes of `<application>`) installs the document. The scripts of `<assets>` run in their order:
  a classic one at once, before the layout exists; a module (`type="module"`) waits until the layout is in the
  document, as the deferred scripts of HTML (`NML::onAssetsBlockReady()`: `_onready()` makes the layout,
  `readyState` is "interactive", the modules run, then `_onloaded()` fires `DOMContentLoaded`, `ready` and
  `load`). A module that imports over HTTP or awaits at its top level ends later: nothing waits for it.
- An `Assets::Item` owns its name, its tag, its URL and its content (2026-12-29, issue #30). Two things to keep: without content `get()` gives
  null, which `NML::onAssetsItemReady()` reads to skip an item that failed; and no URL (an inline script, never downloaded) isn't an empty one
  (`src=""`, which fails to open and ends its item: the list would wait for it for ever).
- The ends of lines are the ones of XML: `"\r\n"` and a `"\r"` alone are `"\n"` (`NormalizeLineEnds()` in
  `NML.cpp`, before rapidxml, which keeps them, for the NML file and `NML.parse()`). A file written on Windows had
  `"\r\n"` in its text (the value of a `<textarea>`) until 2026-12-20.
- An inline script can be a CDATA section (`<script><![CDATA[ ... ]]></script>`, or several: a `]]>` in it is split between two): what XML refuses
  (a `<` in the code) is allowed there. Otherwise the NML file doesn't parse.
- Classic scripts share one global scope: `const` at the top level of two scripts collide.
- What an NML file names (`<script src>`, `<link href>`) is read through `Path`, which `NML.cpp` chroots to the
  directory of the file (`Path::Chroot()`): `src="../x.js"` isn't loaded, and nothing says so (found
  2026-12-20). An `import "../x.js"` of a module isn't held to it.
- `document.canvas` (`dom="none"`) has no size of its own, only its four edges at 0: given the size of the
  window (as until 2026-12-20), it kept it when the window was resized.
- **Vite** builds applications for nidium: `tools/vite-plugin-nidium` (see its README) writes `dist/index.nml`
  from the `index.html` Vite built (`html.js`: the scripts are the `<assets>`, the stylesheets and the body the
  `<layout>`, as XML), next to the modules. TypeScript, the single file components of Vue, JSX, CSS imported by a
  module and CommonJS packages work as they do for a browser. It sets `base: "./"`, `build.target: "esnext"`,
  `build.modulePreload: false`, and `hoistStatic: false` for `@vitejs/plugin-vue` (the compiler writes the static
  parts of templates as HTML for `innerHTML`, which nidium reads as XML). `DB` and `VM` stay imports
  (`resolveId`, external; the `require()` of one by a CommonJS package goes through a small module that imports it, in a
  build: Rolldown leaves it as a `require()` that throws at run time, and Vite does the same as us for its dev server), typed by `@nidium/vite-plugin/client` (`client.d.ts`). `run: true` starts nidium after each
  build, again after each one of `vite build --watch`. Its dev server: below. Tested by
  `node --test tools/vite-plugin-nidium/test` and the `react-todo` and `vue-sfc` targets of `tests/dom`.
- An application at rest draws nothing, runs no JS and isn't woken up by the display ("At rest" in
  [graphics.md](graphics.md): 0.12% of a core on macOS). A `requestAnimationFrame()` loop that never stops, or a timer, still runs
  its JS and the layout each time (the window is only drawn again if something visible changed): stop them when
  there is nothing to animate.
- The window has **two ways of telling an application what happened, and they give different objects**
  (2026-12-31, issue 88). `fireJSEvent()` goes to the listeners of `addEventListener()` with a `JSEvent`
  (`JSEvents::CreateEventObject()`), which has `preventDefault()` and `stopPropagation()`: the key, composition
  and `finger` events, `openfiles` and the `...change` ones. The `_on*` properties are called directly, with a
  plain `JSUtils::NewObject()` and a `DefineProperty` per field: no prototype and no methods. Of the eight
  `EVENT_PROP` macros two leave `JSPROP_READONLY` out, so the fields of `_onkeydown`, `_onkeyup` and
  `_onassetready` can be written while every other one's cannot. So
  `window._onmousedown` cannot be cancelled and `document`'s `mousedown` can, for one press of a button. Mouse
  events have no `addEventListener()` on the window at all (the `wheel` of `mouseWheel()` is commented out), and
  nothing native reads `defaultPrevented` for a key -- `finger` (`JSWindow::finger()`) and the canvases are what
  read it. `window.fireEvent()` hands the listeners whatever JS passed, which is why `dom/window.js` asks
  `typeof native.preventDefault == "function"` before calling it: the tests fire keys with a plain object literal.
  The five `JSClass` structs of the SpiderMonkey days that named these objects (`MouseEvent`, `DragEvent`,
  `TextInputEvent`, `KeyEvent`, `NMLEvent`) were referenced nowhere and are gone; `NMLEvent` and `NidiumEvent`,
  the names of the old documentation, exist nowhere now.

- **What the engine does with what a hook returns** (2026-12-31, issue 88). Of the twenty-four `_on*` names it
  looks up -- twenty-three in `JSWindow.cpp`, `_onuncaught` in `JSUtils.cpp` -- only six have a return value it
  reads, and two of those are about frames rather than events. `_onbeforelayout` returning `true`, and
  `_onafterlayout` returning **`null`** (`true` there already means "lay it out again"), add the hook's JS
  entries to `m_IdleEntries`, which `Context::needsFrame()` subtracts: a frame runs whenever JS was entered
  since the last one, and the two hooks are entered every frame, so without that an application with layout
  hooks never lets the engine rest. The others: `_onbeforeclose` (anything but `true` or nothing keeps the
  window open), `_onFileDragEnter`, `_onFileDrag` and `_onFileDrop` (a literal `true` accepts) and
  `_onuncaught` (`true` means handled). Everything else is asked for and thrown away, and
  `_onsystemtrayclick` doesn't even ask (`JSOBJ_CALLFUNCNAME` passes no rval). Returning `false` from a mouse
  or key hook changes nothing at all: `pushEvent()` queued the native event before the hook ran.

- Left as it is, found while reviewing the events (2026-12-31): `JSEvent::forcePropagation()` is exposed to JS
  and its body is `return true;` -- it sets nothing and nothing reads it (`tools/check_docs.py` already excludes
  it, annotated "does nothing"); and `JSWindow::onHardwareKey()`, which fires `back`, `volumeup` or `volumedown`
  and honours `preventDefault()`, has no callers on any platform, so those three events never happen. Both are
  reachable from JS, so removing them is an API change, not a cleanup.

- `InputEvent_Names` (`Frontend/InputHandler.h`) had seventeen names for nineteen types: `GetName()` indexes it
  by the type, so the two of the keys read past the end. Nothing makes an `InputEvent` of those two, which is why
  it was never seen (2026-12-31) -- `JSCanvas.cpp` and `JSWindow.cpp` both name their events with it, so whoever
  adds one would have found it. The names are there now, and a `static_assert` keeps the table as long as the
  enum.

- With native canvases (`dom="none"`): create the canvases added by scripts in the `ready` event of `window`.
  Nidium fires a `change` event on a canvas when a layout property changes: don't use this name for your own
  events. Mouse events go from the canvas under the mouse up to its parents, `e.target` is that first canvas,
  `e.layerX`/`e.layerY` are relative to it. They have `shiftKey`, `ctrlKey`, `altKey` and `metaKey`, as the mouse
  events of `window` (2026-12-20): `UIInterface::keyModifiers()`, what SDL knows (`SDL_GetModState()`, the keys
  held when the window got the focus included), elsewhere the modifiers of the last key events (iOS), carried by
  `InputEvent::m_Modifiers` to the canvases (the last `Args` of their message). The DOM copies them into its
  `MouseEvent`s (a shift-click extends a selection). `position: "relative"` takes a canvas out of the flow (placed by
  `left`/`top` in its parent), `"absolute"` is relative to the window. `getDimensions()` gives NaN after
  `bringToFront()` (or before the first layout), until the next frame. A canvas shader reads what was drawn on its
  canvas in `n_texture` and can output transparent pixels (premultiplied). Layout: the flexbox properties of Yoga,
  including `gap`/`rowGap`/`columnGap` (a number or `"10%"`), `justifyContent: "space-evenly"` and
  `alignContent` for wrapped lines.
- **When the mouse is heard** (2026-12-29). `UIInterface::tick()` reads the events of the system, then runs the frame, whose first step is
  `Context::triggerEvents()`: before the callbacks of `requestAnimationFrame()`, the layout and the drawing, so that what an
  application changes is in the picture of the same frame. Until then they were given after the drawing, from a list of the frame
  before: 2 frames late (measured: a page that paints the place of the mouse, one move at each tick, read back). The
  canvas under the mouse is found by `CanvasHandler::hit()`, from the top to the bottom, where the last layout put everything; the walk that
  draws (`layerize()`) knows nothing of the mouse. It ends at the first two canvases and doesn't go into what clips the point, what draws nothing
  that far (`m_InkKnown`) nor the rows of a list away from it: 0.12 µs in a document of 43,000 elements. Compared with what the walk found, on
  820,000 random points of the suites and of that document: the same canvases. Events are taken one by one
  (`InputHandler::Taken`): a listener can run another frame, or delete the canvas. `window.mouse()` sends one, for tests.
- **A pinch** on a trackpad (2026-12-30, `UIInterface::pinch()`) is what browsers make of it: a `wheel` with `ctrlKey`, `deltaY` = -100 ln(scale), and no scroll.
  It comes from SDL (`SDL_EVENT_PINCH_*`: macOS, Wayland, X11), which says it differently: the scale since the event before on macOS, since the start of the
  gesture on Linux (`m_PinchScale`; read in the sources of SDL and the protocols, not tried with a trackpad on Linux). `window.pinch()` for tests.
- **Scrolling** is what the system says, read as it is. On macOS `UICocoaInterface` listens to the scrolls of
  the window before SDL (a local monitor of `NSEvent`: SDL keeps a tenth of the distance and nothing of the
  gestures) and gives `UIInterface::scrollWheel()` the distance in points (`scrollingDeltaX/Y`: the
  acceleration and the momentum of the system are these numbers; for a wheel, the point delta of the
  `CGEvent`), the phase of the gesture and whether it's its momentum. That makes two events: `kScroll_type`
  (what scrolls; a pinch makes none) and `kMouseWheel_Type` (the `mousewheel` of the canvases, the `wheel` of the DOM;
  `JSWindow::mouseWheel()`, which nothing called from 2017 to December 2026). `CanvasHandler::handleScroll()`
  scrolls the closest canvas, from the one under the mouse up, that can move that way
  (`canScrollBy()`: one at its end lets the one around it scroll), along the axis that moves the most. A
  gesture keeps the canvas it started on (`InputHandler::m_CurrentScrollHandler`) until its momentum ends:
  `Context::triggerEvents()` gives it its events whatever is under the mouse, so they also go on with the
  mouse out of the window. Distances and positions are doubles: `scrollTop` is kept on a pixel of the
  display, what is left is added to the next scroll (`m_ScrollRestX/Y`). The bounce at the
  ends is in `notes/graphics.md` ("Past the end of what scrolls"). On Linux the distance is the notches of SDL (`getScrollWheelStep()`), without gestures.
  A finger on a touch screen scrolls too (`Interface/TouchScroll`, where the system only says where the fingers are:
  Linux): SDL makes mouse events of the first finger, which is what an application sees of a touch (a press, a drag);
  once the finger moved 10 points the gesture is started to ask the frame whether something scrolls that way under
  it (`InputHandler::getScrollGestures()` tells when it answered, an event being given to the canvases by the frame
  that follows). If nothing does it stays a drag. If something does, the press is let go without a click
  (`JSWindow::mouseClick(..., kMouse_Cancelled)`: a `mouseup` whose `cancelled` is set, `pointercancel` instead of
  `pointerup` and no `click` in the DOM), the mouse events of that finger stop, and the finger scrolls with the events
  of a gesture, then of its momentum (the speed of its last 100 ms, which fades by 0.998 a millisecond, until the
  end of what it scrolls). A finger that comes down on what still moves stops it and presses nothing.
  A finger isn't a pointer that stays where it was: its scrolls have no wheel event (`kMouseWheel_Type`, the
  `wheel` of the DOM: the web has none for a finger either, and each one hovers what is under it), and the
  presses and releases made of it say so (`kMouse_Touch`, `touch` on the event): after the release the DOM
  hovers nothing (`Display.leave()`, what the mouse leaving the window does). Only the first
  finger is the mouse: `UIInterface::finger()` makes it for every platform (SDL makes none: `SDL_HINT_TOUCH_MOUSE_EVENTS`
  is 0; 2026-12-18), after it gave the finger to the application (the "finger" event of the window, which a document
  turns into a touch pointer and touch events, `Display.finger()`: its answer keeps the finger, see the DOM guide); a
  trackpad isn't one (`SDL_TOUCH_DEVICE_DIRECT`). The event may also say along which axis alone the finger may
  scroll (`pan`, `"x"` or `"y"`: `touch-action` `pan-x`, `pan-y`, intersected up the parents, `touchActionOf()`;
  2026-12-19): `TouchScroll::pan()`, and a gesture along the other axis is a drag, as a kept finger is.
  The focus of a finger is given at its release (2026-12-19): its `mousedown` comes when it lands, but the DOM keeps
  what it pressed (`Display.tapped`) and calls `press()` (the focus, the caret, or the blur of the field typed in)
  at the `mouseup` of a tap, before the `click`; not when the press was cancelled (it scrolled) or was long. As
  on iOS: a scroll that starts on a field doesn't focus it, nor closes the keyboard. A finger doesn't select
  by dragging in a field that isn't focused (the system's handles do once it is).
  `setPointerCapture()` is the DOM's alone (`Display.captures`): the pointer events of that pointer go to the element
  until its finger is lifted, or the buttons of the mouse are up. All that `Display.mouse()` does is then for that
  element (`mouseCapture()`, 2026-12-28), as in browsers: the mouse events, the hover, no scroll bar, the `click`
  (Pointer Events 3) and the `dblclick` nidium sends after it (`clicked`); after the release the hover goes back to what is
  under the mouse. The capture of a finger ends before the mouse it makes is released: `lifted` keeps it for that click. A finger has no cursor either: the one of the
  mouse is hidden from the first event of a finger until a mouse moves (`UIInterface::pointedBy()`; a move that
  comes less than a second after a finger isn't one, the system moves its pointer where a finger is). The
  compositor has to give the touches: labwc turns them into a mouse when its `<touch mouseEmulation="yes">` says
  so, and nothing of this runs then.
  `window.scrollWheel(x, y, dx, dy, state, flags)` does what the system does, for tests
  (`tests/dom/display`), since a real wheel can't be driven.
- Colors of the native contexts are the ones of CSS (`SkiaContext::ParseColor()`): `#rgb`, `#rgba`, `#rrggbb`,
  `#rrggbbaa` (the alpha is last: 8 digits were read as `#aarrggbb` before December 2026), `rgb()` and `hsl()` with
  commas or spaces and an alpha that is a number or a percentage, the names, `transparent`. Not `oklch()`,
  `color-mix()`... which only the styles of the DOM read (`dom/cssvalues.js`).
- Mouse clicks can't be simulated from outside (events posted to the process are ignored, the ones posted at the HID level
  only work when the window is frontmost and move the real cursor): tests dispatch events.
- Typed text arrives in `window._ontextinput` (`e.val`), keys in the `keydown` event of `window` (`keyCode` 13, 8, 9, 27...).
  The `keyCode` is the one of the DOM, made from the key of SDL by `SDLKeycodeToDOMCode()`
  (`src/Interface/sdl/SDL_keycode_translate.h`), with `location` 1 and 2 for the left and right modifiers and 3 for
  the keypad. A key of SDL is either the character it types without a modifier or a key number with
  `SDLK_SCANCODE_MASK`: the two overlap once the mask is removed (Home is 'J', '9' is Caps Lock), so they aren't
  looked up together. ASCII punctuation that has no code of its own gives 0 ('$' is the code of Home, which an
  AZERTY keyboard types without shift), as do the keys that aren't listed.
  A text being composed (the accent of a dead key, an input method) comes in `window._ontextedit` (`e.val`, and
  `e.start`: its caret) until it's typed; an empty one ends it. `window.setTextInputArea(x, y, w, h)` tells the
  system where the caret is, for what it shows next to it. `window.startTextInput(options)` and
  `stopTextInput()` say that a field takes text, or none does anymore: a text field of the DOM calls them when
  it gets and loses the focus (`dom/editing.js`, `textInputOptions()` reads `type`, `inputmode`,
  `enterkeyhint`, `autocapitalize` and `autocorrect` as browsers on phones do; the stop waits for a microtask,
  so going from a field to another doesn't hide the keyboard). Where the keyboard is on the screen (SDL:
  `SDL_HasScreenKeyboardSupport()`, Wayland without a keyboard; a phone) it comes and goes then, made for
  the options; elsewhere text input is on from the start and the calls do nothing. An application without
  the DOM that takes text on a touch screen calls them itself.
- The icon and the name of an application that isn't built (2026-12-27): `UIInterface::loadIcon()` reads the `<icon>` of the
  `<meta>`, or the `icon.icns` (macOS) or `icon.png` next to the NML, through a `Stream` (an application Vite serves has its
  `public/icon.png`; what isn't a picture, as the page Vite answers for a missing file, is ignored, and only an icon that was
  named is an error). macOS: `setApplicationIconImage`. SDL elsewhere: `SDL_SetWindowIcon`, halved down to 256 pixels.
  The name, macOS: `_LSSetApplicationInformationItem`, private, as Chromium does, and the menus of the nib (`NameMenus()`).
  The label of the Dock is still "nidium": it's the file name of the bundle, which a process can't change. What `nidium build`
  makes has its own name and icon, and none of this runs there.
- `<resizable>true</resizable>` in `<meta>` lets the user resize the window (the default is a fixed size), down to
  320 by 240 points, or to what `<minsize>900x600</minsize>` says: what the layout of the application needs (under
  it flex items shrink below their content). `minWidth` and `minHeight` in the Vite plugin. `<titlebar>hidden</titlebar>` (on macOS; Windows is below; `titleBar: "hidden"` in the
  plugin) makes a window without title bar: the content view fills it (`NSWindowStyleMaskFullSizeContentView`, a
  title bar that is transparent and says nothing), and the three buttons of the system stay over what is drawn, where
  `<windowbuttons>x,y</windowbuttons>` says (`UICocoaInterface::applyTitleBar()` makes the title bar as high as it
  takes and puts them again after each resize: AppKit moves them back, and SDL resets the style of the window).
  Such a window is moved from what the application says: `canvas.windowDrag` (true, false, or null for what the
  parent says), which `app-region: drag | no-drag` sets in a standard application (`--nidium-app-region` for Stylo, which `ComputedDisplayStyle.cpp` reads; links and
  form controls are `no-drag` in the default stylesheet). The hit test of SDL
  (`SDL_SetWindowHitTest()` in `SDLUIInterface::onNMLLoaded()`) asks `Context::isWindowDragAt()` at each press, which finds the canvas at the top there
  (`CanvasHandler::hit()`, as for the mouse, but whatever `pointer-events` says) and what it or its closest parent says (until 2026-12-30 each frame made
  a list of the regions, and a page over one was walked whole at each frame: 9 ms instead of 2 for 50,000 boxes): SDL
  then lets AppKit move the window, and the press isn't one for the application. Without title bar it isn't
  SDL that moves it: the title bar that shows nothing is as wide as the window and as high as the buttons need,
  and AppKit moves a window from its title bar whatever is under it (a slider of the application there moved
  the window, 2026-12-18). So the window isn't movable (`setMovable:NO` in `applyTitleBar()`), and the monitor
  of the presses (`setTitleBarHidden()`) starts the move itself where `isWindowDragAt()` says so
  (`performWindowDragWithEvent:`, which a window that isn't movable still does), before SDL sees the press. The edges
  aren't its: AppKit resizes from 4 points outside to 3 inside, and at the corners up to 16 along an edge and 9 deep (asked to a window, macOS 27:
  `_resizeDirectionForMouseLocation:`, private, so the numbers are written in `isResizeEdge()`). Until 2026-12-29 a bar at the top took these presses: only
  the points outside of the window resized it from there. `window.dragsWindowAt(x, y)` is
  the same question, for tests. The root canvas
  follows, the layout is computed again and a frame is drawn at each step of the resize (with Metal, AppKit sends
  it with the new size of the window: sent before, it was stretched for a moment and boxes wobbled). A
  canvas created by hand (WebGL) has to be resized by the app (`canvas.width = ...`, then `gl.viewport(0, 0, w, h)`).
  While an edge is dragged SDL says 60 times a second that the window can be drawn (an "exposed" event its
  watchers get): a frame runs then if one is needed (`UIInterface::liveResizeUpdate()`), so what moves goes on
  moving whether the size changes or not (until 2026-12-13 a frame only ran at each change of size).
  `window.resizeByUser([w, h, w, h...])` gives the window these sizes one after the other as a drag of its edge
  does, for tests: at the next tick, the system tells each size (`UIInterface::windowResized()`), a frame is
  drawn from there, and nothing else runs between two steps (while an edge is dragged AppKit keeps the loop:
  no timer, no frame of the display). `window.setSize()` goes another way: the root canvas is resized by the
  call and the next frame is an ordinary one.
- `<corners>square</corners>` (macOS, 2026-12-31; `corners: "square"` in the plugin): `UICocoaInterface::setSquareCorners()` overrides
  `-[NSWindow _cornerMask]`, private, with an image that is full; the buttons, the shadow and the edges stay the system's. Nothing public does it
  for a window with a title bar. Tried on macOS 27: a nil mask changes nothing, `_cornerRadius` and the like only change the
  radius a little, a borderless window is square but has no buttons. A macOS without this method logs a warning, and the corners stay round.
- `<titlebar>hidden</titlebar>` on Windows (`WindowsUIInterface.cpp`, "A window without title bar", 2026-12-25): the
  window keeps the style of any window, so its shadow, corners, animations and edges are the system's; only
  `WM_NCCALCSIZE` gives the top of the frame to the client area. The system draws no buttons then: nidium does
  (`BoxWindowButtons`, a box over the root canvas, `Context::setWindowButtons()`), with the font of the icons of
  Windows ("Segoe Fluent Icons") and the metrics of Windows 11 (46 x 32 points). `WM_NCHITTEST` says which button is
  where, which is all the menu of the snap layouts needs; the presses are ours (`WM_NCLBUTTON*`), since the system would
  draw its own buttons, and what they do is posted as `WM_SYSCOMMAND`: closing asks the application as usual. The
  drag regions are `HTCAPTION`, for the double click, the snapping and the menu of the window. A maximized window goes
  past its display by the thickness of its frame: the client area starts that much lower. SDL works out sizes from the
  style, with a title: `patch/sdl_windows_no_title.patch` asks for the property `nidium.NoTitle` of the window.
  Every window goes through `TitleBarProc()`: with a hit test (`canvas.windowDrag`), SDL answers that the frame is the content, and no edge
  could resize the window (a patch of SDL until 2026-12-26).
  A dialog the application waits for (`alert()`) has a loop of its own: nothing of nidium runs in it (`whileResized()`, `m_InTurn`).
  The menu of the window (right button) is opened by nidium too (`showWindowMenu()`): the system doesn't, without its title.
  What the application does to its window (`setFullscreen()`, `maximize()`) resizes it inside of the call, and a click is
  handled in the walk of a frame: the frame of the new size ran in that one, and handled the click again (full screen went on
  and off, tried 2026-12-25). `WindowsUIInterface::runTurn()` keeps the size, and the buttons, for the end of the turn.
  The icons are light or dark after the last box drawn under them (`paintedUnderButtons()`, called by the walk of each
  frame: its color, or the first one of its gradient), else the background of the window; what a canvas draws isn't
  known (`window.titleBarButtons`).
  `env(titlebar-area-*)`, on both: Stylo has no such `env()` and it can't be added from outside, so the host writes
  `var(--nidium-titlebar-area-*)` instead (`known()`), set by a sheet of its own, made only if an application uses them
  (`titlebar_area()`): without a value the fallback is used, as on the web. Test: `tests/title-bar`, with a hidden
  window; with `--stay` it says what changes, for a script that sends messages to the window.
- `fontFamily` of the native contexts also accepts the fonts installed on the system ("Menlo", "Hiragino Sans").

## Asking where to save (`window.saveFileDialog()`)

`UIInterface::saveFileDialog()` gives one path, or null; `JSWindow` calls the application at the next turn of the loop on
every system, whether the dialog has a loop of its own (Windows, GTK) or is a sheet (macOS). The callback of JS belongs to
the window (`m_SaveDialogs`), the dialog only has a weak reference: a sheet that ends after the application was loaded
again calls nothing. With `NIDIUM_HIDDEN_WINDOW` nobody can answer: null, without a dialog.

- **The extension** is added by the system on macOS, which then asks about the right file. GTK adds none, and Windows
  leaves a known one that isn't in the list (`notes.txt` for `["sick"]`): `UIInterface::WithExtension()` adds it, and
  nidium asks itself before replacing the file of that name, since the system asked about another one.
- **On macOS a path of the panel is decomposed** ("É" is two characters), as the system gives it: APFS finds the file with
  either form, but a comparison in JS doesn't.
- **Trying it** (2026-12-28): the panel is drawn by another process, and `-[NSSavePanel ok:]` isn't implemented: from inside,
  a sheet can only be ended with an answer (`endSheet:returnCode:`). GTK goes to the Wayland of `XDG_RUNTIME_DIR` even without
  `WAYLAND_DISPLAY`, so under Xvfb it needs `GDK_BACKEND=x11` too (OrbStack shows its windows on the Mac), and
  `xdotool windowfocus`, since nothing gives the focus there. The dialog of Windows was only compiled.

## Documents given by the system (`openfiles`, macOS)

`AppDelegate` gets them (`application:openFiles:`, before `applicationDidFinishLaunching:` for the ones that start the
application), `UIInterface::openFiles()` keeps them until the window has a listener, and gives them at the next turn of the
loop: nothing of JS runs inside of the event of the system. `ClassMapperWithEvents::onListenerAdded()` tells when JS
listens. With a DOM, `window.addEventListener()` is its own: `dom/window.js` only listens to the native event once the
document has a listener for it, so that there is one place where files wait. In `nidium.app` itself, `.nml` and `.npa` are
applications, as before, and any other file goes to the one that runs. `nidium build` writes the types
(`notes/release.md`). Windows and Linux: not done, a path arrives in `process.argv`.

## Loading again (Cmd+R, Ctrl+R, SIGHUP, `document.run()`)

The process, its window and what draws in it stay; the isolate, the `Frontend::Context` and all the application made go
(`UIInterface::restartApplication()`). So nothing static may keep something of an isolate or of an application, and what outlives
it can't be made again for the next one. Three were wrong until 2026-12-24:

- `NodeMemory` told the new isolate what the old one had less of: V8 ends the process when its count gets under 0
  (`NodeMemory::Forget()`, before the isolate ends).
- Each application had its own context of Skia, when the surfaces of the window kept the first one: what is
  kept as a texture (a box with a shadow, a gradient, sides that differ) was of the other context, which Skia doesn't
  draw, without an error. There is one `LocalContext` for the process, and with OpenGL the `GLContext` Skia calls is its own.
- What Dawn had not answered resolved promises of the isolate that ended (`JSWebGPU::Shutdown()`: a `Request` that is
  abandoned only releases what it's given).

A key, the menu and the signal only ask (`askRefresh()`): it's done by the next `tick()`, not in the middle of an event. The fonts the
application loaded are forgotten (`Paragraph::ForgetTypefaces()`). `tests/dom/run.sh reload` loads one again 35 times, most while it
loads, and compares what it draws. Skia keeps its textures for some seconds: the memory is higher just after, then it's
what it was.

The window keeps the size the user gave it, unless the NML file now asks for another one than the last time
(`UIInterface::onNMLLoaded()`).

A timer of the application that ended could still run (found 2026-12-24 with the dev server, which reloads right after a
change): `APE_timers_destroy_unprotected()` went through a heap whose order each removal changes, and could miss some.

## The dev server of Vite

`tools/vite-plugin-nidium` gives `/index.nml` (the page of Vite, through `html.js`), nidium runs it from there, and the
client of Vite is the one of the browsers, unchanged. What it took from the engine:

- The loader: `/src/x.js` is on the server of the module that imports it (`OriginOf()`), when the modules of nidium itself are
  on the disk (`Path` with `allowAll`). A script of the page that another one was importing was compiled twice, and the first
  one was freed while it was used (`JSModuleLoader::fetched()`).
- `WebSocket` is an `EventTarget`, with `readyState` and the subprotocols (`additions/WebSocket.js`, over the native one that
  the server has): Vite only answers `vite-hmr`.
- A `<link>` of a server is fetched, with `Accept: text/css` (Vite gives a module otherwise), and fires `load` once it's
  there (`stylesheets.js`, `fetchSheet()`): Vite removes the one it replaces then.
- The methods of `console` work without it (`const { log } = console`).
- `location.reload()`.

The first load bundles the packages: a module can be answered 504 then ("Outdated Optimize Dep"), and Vite loads the page
again. `tests/dom/run.sh dev` changes an application while it runs (templates, styles, errors, the configuration).
