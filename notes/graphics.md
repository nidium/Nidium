# Canvases, the display tree, frames

## Canvases and the compositor (`src/Graphics`)

`src/Graphics`: `CanvasHandler` is the node of the tree of elements (position, Yoga layout, events) and owns a
`CanvasContext`, either 2D (`SkiaContext`/`Canvas2DContext`), WebGL (`Canvas3DContext`) or WebGPU (`JSGPUCanvasContext`, see [webgpu.md](webgpu.md)). `Frontend::Context` composes the
tree on screen (`Context::frame()`): Skia draws the 2D canvases in the framebuffer of the window, each run of them
as one set of images (`CanvasContext::composeImage()` gives the texture of a canvas, not a copy; drawing them one
by one is ten times slower, Skia tries to merge each draw with the previous ones). A canvas with its own OpenGL
program (a shader, deformed vertices) is drawn directly (`preComposeOn()`): Skia is flushed before, and
its state reset after.

## Canvases that record (`getContext("2d", { record: true })`)

A 2D context made with `record: true` has no surface: its
`SkiaContext` records what is drawn (`CreateRecording()`), and the frame draws the record on the window
(`composePicture()`), clipped to the size the surface would have. Repainting it costs no render pass, and it has no
texture. A record that costs to draw again (a path, a shadow: `willDraw(cost)`) and wasn't changed for 3 frames is
drawn once in a texture (`CanvasRecord::cache()`), dropped when the canvas is drawn again, and given back when it
wasn't composed for 3 frames (`CanvasRecord::Sweep()`, at the start of each frame: a row scrolled out, a canvas
hidden or destroyed). The textures are kept by picture (`RecordImages()`, a box copies the record of its context),
and a record that shows again is drawn in a texture at once (its `frames` stay counted), without JS. One larger than two windows, or than
8192 pixels a side, never has a texture: most of it is out of the window. Measured
2026-12-20 with `tests/bench/list` (3000 rows of an application, a shadow, paths, gradients, scrolled at 120 rows a
second, M5 Max): the process stays at 314-336 MB (it went to 1228 MB in 15 s when the textures were kept; the
pictures themselves weigh about 18 KB a row), a frame 1.3-1.4 ms against 0.9-1.0 ms with surfaces (which repaint
each row that comes, 0.23 ms of JS each); 300 rows scrolled up and down: 0.42 ms against 0.51 ms, and no `paint`
event once each row was painted. A translucent canvas
is drawn as a whole (in a layer, 20 us each) unless its record is one shape (`willDraw(cost, flat)`,
`recordNeedsLayer()`): the frame then plays it with paints that have its opacity (`OpacityCanvas` in
`Frontend/Frame.cpp`), which is what hundreds of translucent elements that move need. What needs pixels gives the
context a surface for good (`useSurface()`: reading or writing pixels, `clearRect()` of a part, another blend mode,
a shader, 5 frames drawn over each other without `clear()`). The state of the SkCanvas is rebuilt on the new canvas
each time (`restoreCanvasState()`: `_State` keeps the clips and the matrix of each `save()`), so add what changes
the SkCanvas state there. A function of `SkiaContext` that draws calls `willDraw()`.

What a context is made with is an option of the `getContext()` that makes it (2026-12-20):
`record`, and `surfaceSize: { width, height }` (below), read in `JSCanvas::JS_getContext()` only when the
canvas has no context yet: a second `getContext()` returns the context and doesn't look at its options
(no getter runs, `dom/display.js` gives the same frozen object at each paint). They were a property and
a method to call before `getContext()` (`canvas.ownSurface = false`, `canvas.setSurfaceSize()`), which
still work: `CanvasHandler::m_OwnSurface` and `m_SurfaceWidth` are what the option sets too, and the
option wins when both are given. `ownSurface` read tells if the context has a surface now. The options are
read with getters, which are JS: one that gives the canvas a context throws. A canvas with a surface
size never records, whatever is asked: a record has no pixels to stretch, and was drawn at the size of
the surface in pixels of the display (a record of 10x10 in a canvas of 100 points showed 5 points).

`new Canvas({ width, height, layout })` is `new Canvas(width, height)` then `setLayout(layout)`
(`JSCanvas::ApplyLayout()`, which both call): the layout is read before the canvas has its JS object
(a layout that throws makes no canvas), and replaces the size as `setLayout()` does. Fields that could
join them, not added: `id`, `cursor`, `opacity`, `scrollable*`, `coating`.

## Boxes of CSS (`BoxContext`)

A canvas can also be a box of CSS (`canvas.setBox(boxStyle, paragraph)`, `CanvasHandler::setBox()`): its context
is a `BoxContext` (`CONTEXT_BOX`), native and owned by the `CanvasHandler`, which paints a background, borders,
shadows, an outline and a text from a shared `BoxStyle`, with the functions of `SkiaContext` (so the same pixels
as JS gives). It draws through a `SkiaContext` it makes for the time of the painting and only keeps its
record (`SkiaContext::takeRecord()`, a `CanvasRecord`: the picture and what the compositor needs to know of it,
also what a 2D context that records has), which is much lighter than a context. No `paint` event, no JS when it's
painted (`docs/guide/graphics/canvas.md` for applications).

## The display tree (`DisplayTree`)

`Graphics/DisplayTree.{h,cpp}` makes such boxes from a tree of nodes (`DisplayTree`, `DisplayNode`,
`DisplayStyle`; `Binding/JSDisplay.cpp` for JS, `docs/guide/graphics/display.md`): elements that have a style
and texts, of which it makes the boxes, the runs (a paragraph for the text and the inline elements between two
blocks), the spans and the atoms (`syncChildren()`, `collect()`, `endRun()`, `settle()`, `order()`,
`layout()`, `place()`: the algorithm `dom/display.js` had in JS until 2026-12-18, see Text in
[dom-display.md](dom-display.md)). Its canvases are `CanvasHandler`s without a JS object, owned by their
node. The frame calls `flush()` before the layout and `place()` after it (`Context::m_DisplayTrees`). Nodes
are embedded in their JS object and finalized in any order: an item (a box, a run) takes itself out of what
holds it when it goes, and a run keeps the text styles it was made with (`shared_ptr`, compared by value:
the `DisplayStyle` they come from can be gone).

The tree also computes the styles (`DisplayTree::addSheet()`, `adopt()`, `styleFlush()`;
`Graphics/ComputedDisplayStyle.cpp` makes a `DisplayStyle` from computed values), and is what displays a
document: `dom/display.js` gives each node of the DOM one native node and tells it what the document is
told (see Display, in [dom-display.md](dom-display.md)). What the tree doesn't draw (a field, a `<canvas>`, a
control, a `<video>`) is a canvas of `display.js` given to the node as
its box (`node.setCanvas()`, a "foreign" box), painted and driven by the code of `display.js`, with a
style read from Stylo: to become native one by one (`ROADMAP.md`). `getComputedStyle()` is answered by
the tree too, pseudo-elements included (`node.computed(property, pseudo)`).

Gradients and images are drawn by the box itself (`Graphics/BoxLayers.*`, 2026-12-22). The colors of a gradient are premultiplied, as CSS says (red to `transparent` has no grey), and a
part of a picture (`object-fit`) uses its mipmaps as a whole one does; the 2D context of a script does neither, as the web (2026-12-29). `BoxStyle::layers` has the
gradients and the pictures of `background-image` (16 tiles at most are drawn one by one, more are one shape with a shader that repeats: `BoxLayer::tiles()`), parsed once per set of values and shared by the styles that have the same
ones (`Layers()` in `ComputedDisplayStyle.cpp`), a gradient with the shader of the last size it was painted in. A picture
is loaded by who has the tree (`takePictures()`, `setPicture()`). The image of a node
(`DisplayNode::setImage()`, `node.image`) is a `BoxContent`, painted over the style where `object-fit` and
`object-position` put it (`DisplayStyle::content`). Processor time of a frame, 500 boxes of 40x20 on an Apple Silicon Mac,
with the JIT / without: all removed and made again, 10 / 13 ms with a gradient (30 / 40 drawn by `display.js`), 7.5 / 11
for an `<img>` (26 / 36), 6.4 / 8.8 for a plain box; the color of the border of all of them changed, 6.4 / 7.0 (13 / 21),
3.4 / 3.9 (7.5 / 11.5) and 2.9 / 3.5. `tests/dom/display` draws each style in a box of nidium and in the canvas
of a script (`node.paintBox()`), and compares the pixels.

**Long lists** (`Graphics/DisplayRows.cpp`, 2026-12-22). Without anything to ask, the rows of a long list that are far from what is
seen have a box and nothing in it (`DisplayNode::m_Away`): their nodes and styles are there, no canvas, text nor layout is made for
what they have, as under `display: none`. A list is a box with 50 children or more, in a column that stretches them, in something
that scrolls (`considerRows()`). A row waits if it's a plain block in the flow (`MayWait()`: not what scrolls, nor what a script
draws). `placeRows()` runs after the layout: when a row that is away is within a quarter of a screen of what is seen, the ones
within a screen are made, in the passes of the same frame. Not one at a time: Yoga goes through the whole list whenever one of its
rows changes (50 million instructions a frame rather than 7 for 10,000 rows). The ones that are more than two screens away go back
after three screens of scrolling. The height of a row that is away is the one of its style, else the one it had, else a guess: the
average of the rows that look like it (the same style, children of the same styles: `KindOf()`, 64 kinds at most, the average of
all otherwise), and a line through their heights and the length of their text (`LongList::Measured`). The guesses are made again
once twice as many rows of a kind were measured; when rows above what is seen turn out to be higher, the scroll follows (`holdAnchors()`, below).
What a node has is looked at with its parent when that one waits to be (`kWithParent` in `flush()`), all the way up: a row
looked at before its list was made with all it has, which a list put in an empty element that is displayed (where an application
is mounted) had for every row until 2026-12-26. A list that leaves the tree is looked at again when it comes back, and a row
whose canvas goes (`display: none`) isn't away anymore (`NotAway()`).
`NIDIUM_NO_LAZY_ROWS=1` makes everything, to compare. 10,000 rows (4 boxes and 3 texts each), millions of
instructions to build and show for 4 seconds: 4,400 with everything made, 1,100 without (DOM: 8,500, 5,400; Chrome 4,300),
and 561 MB, 94 without. Scrolled fast, a frame takes 7.5 million, 3.5 with everything made: rows are made on the way. Test: `Display long list`.
A script that reads the place, the size or the scroll of something in a row that is away has it made and laid out at once
(`DisplayNode::makeNow()`, called by the bindings only: the engine never makes a row by looking at it); after 8 of them the
whole list is made, for good (`m_NoWait`), as each one lays out the list. Not while the canvases are walked (`Context::isWalking()`).
`content-visibility: visible` on the list or a row makes everything (`DisplayStyle::whole`). Stylo only has this property for
Firefox (`engine = "gecko"`), so its host keeps it as `--nidium-content-visibility`, like `app-region`, which also tells
`visible` from nothing said; `CSS.supports()` doesn't know it.
How wrong `scrollHeight` is (2026-12-22, lists of 3,000 rows, after 25 screens), with one average, one per style, with the
styles of the children, with the text: messages of 5 to 900 characters 28%, 5%, 5%, 0%; pictures and texts in rows of one class
14%, 0.7%, 0%, 0.4%; 60 short rows then long ones 78%, 57%, 57%, 0% (81% before any long one is seen, whatever the guess).
A row that changes while it's away forgets the height it had (`Stale()`: a closed accordion kept the height of the open one), and
a list whose width changes measures its rows again. A position
set to `scrollHeight` is the end until the frame settles (`DisplayScroll::atEnd`, `holdEnds()`), in any box that scrolls.
Not solved: a list whose width follows its content only knows the rows that were made; a jump far into a list of unknown
heights lands where the guess says, and `scrollHeight` is a guess too. What is out of the flow isn't a row: 500 boxes of 100 absolute ones were 500 lists
to look at, 0.7 ms a frame where nothing changed (2026-12-30; 0.08 now).

**What is seen stays** (scroll anchoring, 2026-12-22, `holdAnchors()` in `DisplayScroll.cpp`). Each box that scrolls has an anchor: the
first thing seen in it, inside of what is larger than half of what is seen and starts above it (`AnchorOf()`), and where it was in
what is scrolled. After each layout the box is scrolled by what its anchor moved, then has the anchor of where it is; the wheel
between the two changes nothing to that. Not at 0, as in Chrome: what is added there is seen. A script that sets the position has the
anchor of where it goes at once, `scrollIntoView()` what it brought until the rows around are made (`target`). An anchor whose
content changed while its parent has as many children isn't followed: a script fills its rows again under a spacer, and following it
would scroll by itself forever (Chrome does; libraries say `overflow-anchor: none`, kept by the host of Stylo as
`--nidium-overflow-anchor`, `DisplayStyle::noAnchor`).
For the recipes of the web to work (`scrollTop += scrollHeight - before`), reading `scrollHeight` or `scrollWidth`, `scrollTop` when it isn't 0, setting `scrollTop`,
and `scrollIntoView()` flush the tree and lay it out when something changed (`DisplayTree::layOut()`), and the frame then has
nothing left to lay out. 8 times a frame at most: 200 rows added with `scrollTop = scrollHeight` after each, in a list of 3,000, would lay
it out 400 times. `clientWidth` and `getBounds()` don't. A canvas places itself again after such a layout
(`Context::getPlacement()`: it was once per walk, and positions in the window were the ones of the last frame).

**What a box scrolls** (`Graphics/DisplayScroll.*`, 2026-12-22). The canvas of the box has the position; `DisplayScroll` has the
rest, for every box that scrolls whoever draws it, and for the root when the canvas of the tree scrolls (`followHost()`).
`m_Scrollers` lists the ones that are displayed. After each layout `placeScrolls()` brings positions back in their limits and shows
the bar of what moved. What a canvas has is measured by the walk, after the layout, so it's the one of the last frame: a position past
it is measured again first (`CanvasHandler::measureContent()`), which is how `scrollTop = 1e6` reaches a row that was just added.
`getScrollRange()` is the one limit, for a wheel, a finger and a script. A node keeps its position when its canvas goes
(`display: none`) or becomes another one (`KeepScroll()`), and gives it to the next. The bar is a canvas along the right side,
`setFixedInParent()`: neither scrolled nor a part of what is scrolled; `order()` puts what the box has under it. A timer makes the bars
go (`FadeBars()`), which only runs while one is shown. The mouse is given by who has it (`barEvent()`). A box that scrolls costs what a
plain one does to make (500 of them); drawn by `display.js` it was twice that. It's also where the boxes out of the flow that it
has are placed (`relative` for Yoga, even when it's `static` in CSS): its canvas scrolls and clips them, and its text has a canvas of
its own.

Rules of the tree that were broken once (2026-12-22): a run has raw pointers to its spans and its atoms, and a node only
knows the last run it's in, so a run that takes a node of another one tells it (`DisplayRun::setParts()`, `forget()`);
the same for a run whose box goes to another tree (`m_AtomicIn`). `attached()` queues again what is dirty, not only what
has children to look at. A span has no canvas: its `opacity` is in the colors of its text (`textStyle()`), and an atom
in it doesn't have it. The text styles a style gives are the last 16 (`kMostVariants`): a color that is animated makes
one at each frame. `nodeAt()` finds what is transparent, not what is `visibility: hidden`
nor `pointer-events: none` (`HasPointer()`; on the text of a span that isn't found, the closest span around it, then its box). A font that comes makes
the paragraphs that name its family again (`fontsChanged()`). To look for a use after free here: `DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib`.

`pointer-events` (2026-12-28) is `DisplayStyle::pointer`: 1 or 0 from Stylo, which inherits it, -1 (what the parent says) for a
`DisplayStyle` made in JS without `pointerEvents`. It's read twice: by `hit()` (`nodeAt()`: the events of the DOM, the hover, the
scroll bars) and, given to the canvas of the box (`Styles()`), by the walk that finds the canvas of an event
(`CanvasHandler::setPointerEvents()`, inherited as `windowDrag` is): that one says what the wheel and a finger scroll. A native canvas
has it as `canvas.pointerEvents`. A node with `display: contents` has no canvas: without Stylo, what it says is only seen by `nodeAt()`.

After a change of the tree or of `display.js`: `tests/dom/run.sh interact` (137 checks through what an
application can ask), `run.sh display` (714), `run.sh styles` (random documents,
selectors and changes: the styles have to be the ones of the rules an element `matches()`: what is
styled again after a change, against what is true) and `run.sh targets`.

What 5,000 nodes whose style changes at each frame cost (2026-12-17, a frame of 14.8 ms): Stylo 2.7 ms,
giving the styles to the nodes 5.4 ms (the values come as text, a `DisplayStyle` is made of each),
the boxes 1.7 ms, the layout and the window 2.7 ms. `ROADMAP.md` has the detail and what would cut it.

## Background effects

What is behind a canvas can be drawn by nidium (`canvas.backgroundEffect`, `BoxStyle`'s `effect`, `backdrop-filter`):
`Graphics/BackgroundEffect.{h,cpp}` filters what the window has there (blur, colors) and runs a shader (SkSL), `Context::frame()`
says when. The canvas keeps the filtered image (`CanvasHandler::backdrop()`) with a number made of everything that was composed
under it (`Composed::under`, made once what moves has its textures: they are less sharp): the same number, the same image, so what moves over it costs no blur. An effect is a part of the key
of its canvas, with its own pixels (`Composition::effect`, `effectBounds`). An image that has to be made again reads pixels this
frame draws: the parts of a partial redraw are joined until one has all of what it reads (around a part the window has an older
frame, with what was over the effect). `NIDIUM_VERIFY_REDRAW=1` makes the effects again for the full redraw: without that join
it finds hundreds of frames. The other differences it finds (1 to 5 in 255 on the edge of a round corner cut by a part) are the ones of
Skia, with or without effect. `getFrameStats().backdrops` counts the images made.

To make that number, each effect looked at every canvas before it: 128 `backdrop-filter` and 48,600 boxes took 4 ms a frame. The list is
in the order of the tree, so it's cut in blocks of 64 with the pixels each one has, and an effect only looks in the ones it reads
(2026-12-29, the same number).

The blur is in points of the canvas: 16px in a page that is shown at 25% is 4 (`Composed::ofPoint`, the pixels of a point; until 2026-12-29
it was 16 whatever the transform). Under 0.3 pixel it's nothing at all: no pixel is read, no image is made
(`readsBackdrop(pixels)`), which is what the board of sick has zoomed out: panned with its animations and `will-change`, 12.8 ms of CPU a frame before, 7.4 after,
74 then 107 frames a second. With Ganesh only the part that is read is copied: `makeTemporaryImage()` of Skia is a copy of
the whole window there (150 `backdrop-filter`: 20 ms of GPU, 11 since).

### The effects of nidium (`Graphics/EffectLibrary.*`, 2026-12-27)

`liquid-glass()` is a function next to the ones of CSS, in `backdrop-filter` and in the `filter` of a `BackgroundEffect`: one syntax,
read by `BackgroundEffect::addFilter()`. An effect is an entry of the table in `EffectLibrary.cpp`: its name, its parameters (points or a
number, with a default) and its SkSL. Nothing else has to know it: Stylo is told the table (`LibraryEffect::Describe()`,
`nstylo_set_effects()`, `notes/stylo.md`). To add one: the entry, its section in `docs/guide/graphics/effects.md`, tests in `BackgroundEffect.js`.

- The parameters are uniforms (`setUniform()`), and the shader also gets `extent` and `corner` (half its size with the spread, its
  radius), which `draw()` fills: a program needs them to know where its rim is. A shader of an application doesn't have them: the
  names could be its own.
- All the parameters at 0 must show the backdrop as it is: that's what a transition to `none` goes to.
- A program is compiled once for the process. A style that changes makes another `BackgroundEffect`, at each frame of a transition:
  `filterId()` is a hash of what the filter does, not the number of the object, so the blurred image is kept while only the
  parameters change.
- One shader for an effect: the last function wins, and `shader` with one of them throws. A chain would be a shader that has the
  one before as its `backdrop`, when two effects make sense together.

## A canvas, its context and its surface

A canvas and its context are two JS objects: the context traces its canvas, and each one tells the other when
it's destroyed (`CanvasHandler::detachContext()`), `CanvasContext::getHandler()` can be null.

The surface of a canvas has the size of its layout, in pixels of the display, unless it was given its own
(the `surfaceSize` of `getContext()`, `CanvasHandler::hasSurfaceSize()`; `canvas.setSurfaceSize()` changes it
after, or gives it before the context is made): the layout then
leaves it alone, the frame stretches it to the canvas (`Context::frame()`, and `getComposedSize()` for the ones
drawn with `preComposeOn()`), and a unit of its contexts is a pixel of it. Each context therefore has its
pixel ratio (`CanvasContext::getPixelRatio()`, `SkiaContext::m_Ratio`): what a context draws or measures never
asks the system for the one of the display.

What Skia takes in pixels has to be multiplied by it: the offset and the blur of the shadows of a 2D context, which
the transformation of the application doesn't change, and what `drawImage(canvas)` reads of another canvas (its size
and the part that is taken are in the units of that canvas; an `Image` counts in its own pixels). The tests of a
display of ratio 1 don't see any of it: run them on a Retina one.

A canvas without context has no surface: it's laid out, gets the mouse events and the `paint` event, but isn't
composed. The surfaces are kept by `SurfaceCache`: the one of a destroyed canvas is given to the next canvas of the
same size, or released after 1 to 2s (`SurfaceCache::sweep()`). The surface of a canvas that wasn't composed for 3
frames (scrolled out, hidden) is given too (`CanvasSurface::canBeClaimed()`; its canvas gets `contextlost`, then
`paint` when it shows), but only when the canvas can draw again what it showed: its last `paint` event had a
listener (`CanvasHandler::canGiveSurface()`, set by `JSCanvas` when it fires the event, `hasJSEventListener()`).
A canvas drawn once, as a `<canvas>` of the DOM, keeps its surface: until 2026-12-20 it lost what it showed
(20 `<canvas>` made while a list was scrolled emptied the ones of 20 rows out of sight). A surface is found by
the size it was made with: one made before the first layout of its canvas is never given (the TODO of
`CanvasSurface::resize()`). What a context does to the SkCanvas of its
surface is above a `save()` the surface makes (`CanvasSurface::Guard()`): the first clips of a context have no
`save()` before them, and a clip can't be made bigger, so `reset()` drops everything down to this one for the
next canvas. Don't `restoreToCount(1)` such a canvas elsewhere.

## Frames (`src/Frontend`)

`src/Frontend`: NML loading (`NML`), assets, frame & input handling.

A frame is only drawn when something may have changed (`Context::needsFrame()`): some JS ran, a message was
delivered, an event of the window arrived or a `requestAnimationFrame()` callback waits. Native code changing what is
displayed without any of these calls `Context::requestFrame()` (see `JSVideo::frameCallback()`).

A frame that runs (callbacks, layout, events, `paint`) only draws and presents the window if it would show something
else: `Context::frame()` first asks every canvas of the composition list what it displays (`composePicture()`,
`composeImage()`), and compares the list (`Context::Composition`: the canvas, its position, clip and opacity, and
what identifies its pixels) with the one of the last frame drawn. JS that changes nothing visible (a timer, drawing
on a hidden canvas) then costs the layout, not a frame. The two hooks the DOM has in each frame
(`_onbeforelayout`, `_onafterlayout`) are JS too: one that says it had nothing to do (it returns true, or
null for the second) isn't counted (`JSWindow::idleEntries()`), so a document at rest runs no frame at all
(it ran one at each refresh until December 2026). One that did something is counted: the listeners of the
events it fired can have changed what is displayed after it looked. What identifies the pixels: the id of the record or of the
snapshot of the surface (Skia changes it when something is drawn), a counter for WebGL through ANGLE (any call) and
for a `ShaderLayer` (the program ran again). A context that can't tell leaves `Composed::content` to 0 and the window
is always drawn: the canvases drawn with `preComposeOn()` (the shaders of the OpenGL builds). With OpenGL the
same picture is drawn twice before frames are skipped (two buffers). What makes the window lose its content calls
`Context::forceDraw()`. `document.getFrameStats()` counts the frames run and the ones drawn (used by the tests).
`NIDIUM_NO_FRAME_SKIP=1` draws every frame that is run (what was done before, to compare), and
`NIDIUM_CONTINUOUS_FRAMES=1` runs and draws a frame at every refresh, as in 2018.

## Animations (`Graphics/Animation.h`, `Embed/additions/animate.js`)

`Animate()` runs its function once, in a block (`Animation::beginBlock()`): the setters of the 31 properties of a canvas that
can be animated have an `AnimatedSetter` on the stack, which compares what the canvas had before and after, and gives the
difference to the animation whose block runs. No proxy: the setter is ours.

- **The canvas has the value that shows**, the one the layout and the drawing read, and the animation has the end
  (`AnimatedTrack`), which the getters of JS return (`Animation::End()`). The contrary would need a second value
  everywhere Yoga is read. A native that sets one of these properties itself has to call `Animation::Release()` (as
  `setSize()`, `setCoordinates()` and the scroll of the user do), or the next frame puts back the value of the animation.
  `setLayout()` forgets them all.
- A property has one track at most: a new animation starts from what shows, and a value set outside of a block takes the property
  back. The tracks of a canvas are a list from it (`m_AnimatedTracks`, 8 bytes for the ones that have none).
- `Animation::Frame()` samples the ones that run in `Context::callFrame()`, at the time the frame will be shown, before
  the callbacks. One that starts has its first sample at the next frame, as on the web: a script that takes long after
  `Animate()` skips nothing. `NeedsFrame()` is what makes frames run, not for one that waits for its delay.
- With `reverse` it ends where it started, so that is what the getters say (UIKit says the other end, and jumps there when
  it's over).
- A spring is given the speed of what it takes over, for each property. Its own duration ends when it's within 1/2000 of its end.
- A color of an object (`ColorTrack`, 2026-12-24) goes from 0 to 1 and is written as `rgba()`, mixed as CSS does (times the alpha); its
  ends are the texts of the application. No names of colors: JS has no table of them. It takes over without the speed there was.
- The objects of the application are changed by `animate.js`, one callback a frame for an animation: a set from C++ costs more
  than JS with the JIT. A function given as an easing is read 257 times, once.

Measured 2026-12-23 (M5 Max), 1,000 canvases that move: 14.2 million instructions a frame, 16.3 with a
`requestAnimationFrame()` loop that sets `left` (without the JIT 14.2 and 17.1); most is the layout. A setter outside of a block:
10.6 to 12.5 ns for `left`, 9.5 to 10.3 for `opacity`. 1,000 objects: 0.3 million, 2.5 without the JIT. Skia can be told that a path changes
(`SkPath::setIsVolatile()`): no difference on 50 paths, 3% more on big ones, so it isn't.

## Transforms (`Graphics/Transform.h`)

`translateX`, `translateY`, `scaleX`, `scaleY`, `rotation`, `originX` and `originY` of a canvas (`CanvasTransform`, allocated for the
ones that have one) are applied when the window is drawn. The layout, the places (`p_Left`, `place()`) and the clips
stay the ones **before** any transform. The walk makes a `TransformScope` for a canvas that has one, which it and all it has are
drawn in: its matrix to what is around it, the clip that was there, and the scope around. `ComposeContext::scope` is null
for the others, which cost a test.

- In a scope the clip of the walk is the rectangle around the real one, turned back: enough to know what to skip. What is drawn is
  clipped by the real ones, one after the other (`EnterScope()`).
- `Composition::transform` is the identity of the scope (its matrices and clips), `bounds` are where it ends in the window.
- What is under the mouse: `TransformScope::fromWindow()` in the walk, `CanvasHandler::windowToLayout()` out of it (`layerX`, the hit
  test of the display tree), which does nothing when no canvas has a transform (`s_Transforms`).
- `setTransform()` calls `spilled()`: what is drawn out of its box changed (`addInk()` maps it, so the parents of a transformed
  canvas can still be skipped, unlike with `zoom`).
- A record kept as an image has the pixels of its size: drawn larger, the record is used (`composePicture(..., larger)`). Drawn at less than half
  of its size too (2026-12-29): a zoomed out board had an image of each of its shadows, for a few pixels. 43,000 elements of sick: 7.0 GB for the
  process, 1.5 since; a pan without `will-change` went from 43 to 48 ms of CPU a frame. And all these images are in the budget of the caches
  (`CanvasRecord::cache()`): they are held, Skia can't drop them, so over it the next ones are drawn from their record.
- **A clip that is turned costs a lot** (1,000 canvases that turn: 31 million instructions a frame with them, 11.7 without). The ones
  that cut nothing aren't set (`ClippedAround()`), nor the one of a record to its canvas when all it draws is inside: it's
  asked once, at the second frame that draws the same record (`DrawsInside()`).
- With OpenGL, the canvases drawn by their own program (a shader) have the matrix in their vertices, and
  `n_Untransform` gives the shader its `gl_FragCoord` back. Their clip is a scissor: the rectangle around.
- The canvas of the window has none. `getVisibleRect()` and `getDimensions()` are before the transforms.

**The ones of CSS** (`StyleTransform`, in the `CanvasTransform` of the canvas of the box; made by `Transform()` in
`ComputedDisplayStyle.cpp` from what Stylo computes: `translate`, `rotate`, `scale`, then `transform`). A list is one matrix, and what a
percentage of the size moves is apart, so another size works nothing out again. 3D functions are multiplied in 3D and seen
from the front. They are a `kOtherPart` of the style: no layout, but when a box gets its first one or loses it, which makes
it what its absolute children are placed from (`YGNodeSetAlwaysFormsContainingBlock()`). What reasons from the places of the layout,
and had to know them:
- the mouse and `offsetX` (`fromWindow()`), the scroll bars, a text field (the caret, and where the system types: `toWindow()`);
- `scrollIntoView()` (`CanvasHandler::layoutTo()`). It's asked before the frame is styled: the styles are told first
  (`sync()`), nothing corrects a transform afterwards as the anchor does for the layout;
- the rows of a long list (`placeRows()`): a virtual list of the web moves itself with `translateY()`. A row that has one never waits.

The range of a box that scrolls doesn't count what a transform moved. Tests: "Transforms" in `tests/dom/display/display.js`. The matrix
is made by the host of Stylo (`Doc::drawn()`), with the opacity: numbers, not the text of a computed value.

Against Chrome 159, both with their window shown at 120 frames a second (2026-12-23, M5 Max, 1000x800 at 2x, every process of Chrome
counted), in milliseconds of processor time and millions of instructions a frame:

| What moves | canvases | DOM | Chrome |
|---|---|---|---|
| 1,000 boxes, `translate` set by a script | 2.0, 11 | 4.6, 66 | 3.3, 44 |
| the same, `rotate` | 2.3, 14 | 4.6, 68 | 4.7, 61 |
| `translate` run by the engine (`Animate()`, `element.animate()`) | 2.3, 12 | | 4.8, 34 |
| `rotate` run by the engine | 2.8, 15 | | 6.8, 85 |
| 300 cards (text, shadow), `translate` by a script | | 5.0, 31 | 3.2, 53 |
| the same, `rotate` | | 4.9, 31 | 42, 520 (32 frames a second; with `will-change` 4.7, 38) |
| 5,000 boxes, `translate` by a script | 4.8, 52 | 16.7, 327 (62 frames a second) | 8.8, 182 (120) |

Measured 2026-12-23 (M5 Max), 1,000 canvases animated by `Animate()`, in millions of instructions a frame: `left` 14.2, `translateX`
10.5, `scale` 10.8, `rotation` 11.7. Tests: `Transform.js`.

## Past the end of what scrolls (`Graphics/ScrollBounce.*`, 2026-12-24)

AppKit and UIKit only bounce in their own scroll views: nidium does it, from the events of the gestures (trackpad, and
fingers through `Interface/TouchScroll`), never for the notches of a wheel.

- `scrollTop` and `scrollLeft` never go past their limits: the bounce is a distance of its own (`m_Bounce`), added where
  the children are placed (`shownScroll()`, rounded to a pixel of the display: half a point with a ratio of 2; it was an integer until
  2026-12-24, so scrolling moved by two pixels at a time). So `scroll` events, anchors, `holdEnds()` and the bars know nothing of it,
  and `getScreenData()` or `place()` see it, as they see a transform.
- While the fingers pull, `f(x) = (1 - 1 / (0.55 x / size + 1)) * size`, the resistance of the scroll views of iOS:
  never more than the size of the canvas. What was pulled is given back before the content scrolls the other way. A
  bounce that is caught goes on from where it is (the contrary of `f`).
- Then a critically damped spring (12 a second: half a second from 20 points). The momentum that gets to the end gives
  it its speed (its last distance over the time since the event before, 4,000 points a second at most), and the rest of
  this momentum is dropped (`m_MomentumSpent`): the one of macOS lasts longer than the spring, and bounced again.
- Who bounces: `handleScroll()` looks for the closest canvas that can scroll that way, and only when there is none takes
  the closest one that has something to scroll along this axis. `overscroll-behavior` (`Canvas.overscrollBehavior`)
  stops the search there (`contain`), or stops it without a bounce (`none`). The window takes the one of the root
  element, or else of the body (`DisplayTree::overscrollHost()`).
- `Context::bounce()` moves them at the start of each frame and asks for the next one. While the fingers hold it still,
  no frame is asked for. A gesture that starts lets go what another one held (`Context::letGo()`): its end may never have
  come.

## The budget of the caches (`SkiaContext::SetCacheBudget()`, `window.cacheBudget`)

What is kept to draw faster is the two caches of Skia: what the GPU has (the textures of the pictures, of the
glyphs, of the records kept as images, what the canvases gave back: `GrDirectContext::setResourceCacheLimit()`)
and the pictures decoded by the CPU before they are textures (`SkGraphics`, a quarter of the budget, 32 MB at
most). Over its limit Skia drops what was used the longest ago, and a smaller budget is applied at once.
256 MB by default, 96 MB on iOS (`NIDIUM_CACHE_BUDGET` in `SkiaContext.cpp`), `NIDIUM_CACHE_BUDGET=<megabytes>`
in the environment to try another one, `window.cacheBudget` for an application, `window.cacheUsage` for what is
kept. The surfaces of the canvases aren't in it (they are what the canvases show, `SurfaceCache`).
`NIDIUM_TRACE_MEMORY=1` prints each second what the system counts to the process (`phys_footprint`, on macOS
and iOS) and what the caches have.

It says what Metal allocated too (`MetalContext::AllocatedSize()`).

What a process has more than that while it draws (looked into 2026-12-24, M5 Max) is the driver's: blocks of 8 MB, about
180 MB as soon as something is drawn at each frame, freed within 4 s of the last one. A program of 40 lines that draws one
square of 200x200 with Metal has the same. It grows with the passes of a frame (320 MB for 400 `backdrop-filter` made again
at each frame). A page of 600 pictures that scrolls, 820 MB: 257 of textures (the budget), 176 of the driver, 40 for the images
of the window, the rest is decoded pictures and the documents. A hidden window and one that shows are the same.

**A pool for each turn of the loop** (`UICocoaInterface::runLoop()`, 2026-12-24). The loop runs inside
`applicationDidFinishLaunching:` and never goes back to AppKit's, whose pool was the only one: each command buffer and each
encoder Skia asked Metal for stayed until the end (15 MB a second with 400 `backdrop-filter` over a `<canvas>` that is
drawn at each frame). UIKit has a pool for each turn, iOS never had it. So on macOS too, **an object of Cocoa that isn't
retained, and the `UTF8String` of a string, only last until the end of the turn**. To look for what has no pool in the other
threads: `OBJC_DEBUG_MISSING_POOLS=YES` (a video leaves some 200 small objects when it's opened, none for each picture).

## A frame where nothing changed (`Context::isAtRest()`, 2026-12-29)

A `requestAnimationFrame()` loop or a timer that changes nothing runs frames, and each one went through every canvas to find that the window
already showed it: 14 ms with 50,000 elements (asked by sick). The frame now stops after the layout when a walk would find what the last
one found:

- `CanvasHandler::Changes()` is the number it had before that walk. `touched()` and `spilled()` add to it, as do the layout of Yoga when
  something is dirty or the window has another size, the opacity, a context that comes or goes, `setKept()`. **Whatever changes what a canvas draws,
  or where, has to call one of them**: it was already so for the textures of `will-change` and for `m_InkKnown`, it's now for the window too.
- What can't tell is asked (`AtRest::asked`): the canvases that are in the list and that a script draws in (2D, WebGL, WebGPU: the same questions as
  `frame()` asks, `composePicture()` and `composeImage()`), and the version of the background effects.
- Never while something moves as a whole (`m_Moving`), when a texture of `will-change` waits (`finishFrame()`), after `forceDraw()`, nor when a
  canvas can't say what it shows.
- `getWalk()` counts these frames too, `getPlacement()` doesn't (nothing was placed).
- **What takes several frames has to say that it isn't finished**, or it waits for the next change: `more` at the end of `frame()` asks for another
  frame, and makes it go through the canvases. `KeptTextures::finishFrame()` says it for its textures, `CanvasRecord::Waits()` for the images of the records
  (still for 3 frames before one is made, not used for 3 frames before it's given back). Without it, the first version kept 13.7 MB of shadows
  that were hidden, and made the images of 2,400 shadows in the third frame of the first scroll, 46 ms (17 since; found by a review, the same day).
- What counts frames has to know which ones: `KeptTextures::m_Frame` is the walks (was it in the last one?), `m_Current` the frames of the application (what
  a surface is marked with), `s_Frame` both (`Rested()`: how often something changes).
- `document.getFrameStats().walked` counts the frames that went through the canvases, for the tests.

With `NIDIUM_VERIFY_REDRAW=1` the walk is done all the same, and a frame that would have stopped when it had something else to show prints
`[redraw] MISMATCH ... nothing told it`. It found the scroll that is pulled past its end. What it can't find is what the walk does besides the list:
`setKept()`, whose textures are made after a walk. Tests: `A window at rest shows what changes`, `A window that comes to rest finishes what it started`
(BackgroundEffect.js), and all the others.

The document of sick, all of it in the window (52,500 elements, M5 Max, CPU of the process for a frame): at rest 14.1 ms before, 0.35 after. One
box that moves over it: 14.6 before, 10.1 to 10.9 after (what the effects read, "Background effects"), half in the walk, half in the list.

## The steps of a frame (`Frontend/Frame.cpp`)

`Context::frame()` is the list of its steps, each one a method (2026-12-30; it was one function of 1,500 lines), and `Context::Frame` what they
give to each other: `layOut()` (callbacks, layout, display trees), `isAtRest()` (nothing changed: it stops there), `walk()` (`layerize()`),
`resolve()` (what each canvas shows, and where), `openGroups()`, `settleUnits()`, `settleGroups()` (layers, textures of what moves), `signBackdrops()`,
`DamageBetween()` the last list and this one, then if something changed `redrawAreas()`, `drawMoving()`, `compose()` for each part, `verifyRedraw()`.

## The walk of a frame (`CanvasHandler::layerize()`)

**A frame can run in another one**, before its walk: a click that opens a dialog, a callback of `requestAnimationFrame()` that sets the size of the window.
Not during its walk (`m_Walking`, 2026-12-29): a "paint" listener that did it got a canvas drawn with the transform of another for
a frame, the list being made has indices and pointers to the scopes and the groups. `frame()` says no, and a whole frame follows (`m_FrameInWalk`).

Each frame goes through the canvases, from the one of the window: it places each one (the cached values of
`p_Left` and `p_Top`, in the window), resizes the ones the layout changed, fires the events of the mouse and
`paint` on the ones that are in the clip, and builds the composition list. It doesn't go into a canvas that clips
what it has (`overflow: hidden`) and is out of the clip, nor, since 2026-12-20, into one that doesn't clip when
all it draws is out of the clip: the last walk that went through its children kept how far out of its box
something of them is drawn (`m_InkLeft`... , `addInk()`: the boxes of its children with what they draw around
them, `reach()`, and what their own children draw out of them; a child that clips counts for its box). That stays
true (`m_InkKnown`) until something changes in it:

- its layout: Yoga says which nodes it laid out again (`YGNodeGetHasNewLayout()`: the node, its parents and
  the direct children of what was laid out; for a child out of the flow, the static parents between it and its
  containing block too, `AbsoluteLayout.cpp`). The walk clears the flag of what it goes through, and always goes
  into a canvas that has it. This is what https://www.yogalayout.dev/docs/advanced/incremental-layout describes;
- what the layout doesn't tell, which calls `spilled()` (the canvas and all its parents are walked again): a
  canvas shown or hidden, an opacity that leaves 0, `coating`, an effect behind the canvas, `setBox()`, `zoom`,
  the scroll of a canvas that doesn't clip, `position`, a canvas added or removed. **Whatever else comes to
  change where a canvas draws without changing its layout has to call it.**

Not known (always walked): a canvas that has a child placed in the window (`position: "absolute"` of the canvases)
or zoomed. The pixel grid can move what a clean subtree has by a pixel when a parent moves by less (Yoga rounds
again the whole tree; with the flag since 2026-12-30, `patch/yoga_inside.patch`): the clip is tested a point further than what is drawn.

What isn't walked keeps its size and what it scrolls (the layout is the same), but not its place, which changes
when a parent scrolls: `CanvasHandler::place()` works it out when it's asked (`getPropLeftAbsolute()`,
`getDimensions()`: what `DisplayNode::bounds()` and `DisplayTree::hit()` read), from the closest parent the last
walk placed (`Frontend::Context::getWalk()`, `m_PlacedWalk`, `m_ChildrenLeft`...). `canvas.__left` and `__top`
are another thing (from the `left` and `top` properties, `absolutePosition()`).

**Many children one under another** (2026-12-22, `m_RowsFrom`, `findRows()`): a walk that finds nothing changed in a canvas
(`m_InkKnown`, no new layout) doesn't look at each of its children either, when it has 32 or more in order from top to bottom:
it starts from the first one it went to the last time, moves to the first that is near the clip, and stops at the first under
it. What comes after them (a bar, what is out of the flow) is walked as before. Any child that comes or goes forgets it. A list of
10,000 rows that scrolls: 13.6 million instructions a frame before, 3.5 after (3.4 in Chrome, every process counted).

Measured 2026-12-20 (M5 Max, 120 Hz, runs of the build before and after, one after the other), a list of the DOM
of 3,000 rows (a card with a shadow, an avatar with a gradient, two texts, a badge: about ten canvases a row,
of which a card whose shadow is drawn 2 points out of its row): a frame while nothing moves 3.0-3.5 ms before,
1.5 ms after; scrolled at 120 rows a second 4.0 ms, 2.35 ms after; 300 rows 1.4 ms, 1.2 ms after. The same list
made of 3,000 canvases (`tests/bench/list`) and 5,000 squares that move: the same as before (0.3 ms, 1.5 ms,
4.6 ms). What is left for the DOM list: each row is still looked at (0.7 ms for 3,000).

Tests: `Canvas out of the clip, what it has` (CanvasPixels.js: places asked, something that comes into the clip
by its layout, shown, made opaque, what is scrolled), the list of `tests/dom/display`. Each fails when its part is
taken out (the flag of Yoga ignored, `spilled()` or `place()` that do nothing).

What a small move costs among many boxes (2026-12-29, 50,000 boxes in 500 scopes, one that moves: 9.8 ms of CPU a frame, then 7.1; 5.6 and 5.3 with
43,000 elements of sick) is the walk (160 ns an element) and the list. What is the same for all that a scope has is worked out once
(`Context::measureScopes()`: its matrix in pixels, its scales, what the clips around it leave of it, unless it's turned), and two lists are compared once. What is left needs a list that is kept by subtree.

## The sections of the list (`Frontend::FrameSection`, 2026-12-30)

A frame where one thing changes goes through what changed, whatever the page has. What a walk found in a canvas, with what each of them
shows and where (`Composed`, `Composition`), is a *section*: one item in the lists of the next frames, that isn't walked, resolved nor
compared, and that `compose()` only goes into where the window is drawn again. Sections can be in one another.

**Which ones.** Nothing in the application says it. Two kinds, through the same `CanvasHandler::InSection`:

- a canvas where the last walk listed 16 others or more (`m_Listed`, `m_Slot`);
- a run of siblings (`CanvasHandler::Run`): the children of a canvas that has 64 or more are walked by 32, as if each run was in a canvas
  of its own. Without them a page of 1,500 cards, or one box with 20,000, gained nothing. A child that comes joins the run next to it, over 64 a run
  is made again (`joinRun()`, `LeaveRun()`, `makeRuns()`).

A section is made by the second walk that finds the same thing: what moves at each frame never has one, nor what it's in, and costs what it did.

**When it's still good** (`InSection`, `Context::takeSection()`), all of:

- what the walk gives it is the same, a hash (`KeyOf()`: place, clip, `TransformScope::id`, pixels of the display, the GPU);
- nothing in it changed: `CanvasHandler::changed()`, that `touched()`, `spilled()` and `invalidate()` call, writes when on the canvas, its run and all its parents. It
  stops at the first one that has it since the last walk. **Whatever changes what a canvas shows without the layout has to call one of them**;
- the layout didn't go into it: `YGNodeGetHasNewLayoutInside()`, a flag we add to Yoga (`patch/yoga_inside.patch`). `YGNodeGetHasNewLayout()` is also set for what is
  answered from the cache, and reading the one of each child cost 3 ms for 50,000. For a run, the places of its children too (a hash);
- its canvases show what they showed, for the ones that don't tell: a `<canvas>` that records, and a box whose record can go to a texture or back
  (`CanvasRecord::isCostly()`; asking is also what counts its frames and keeps its texture from `Sweep()`). One a script draws in all the time isn't tried for 30 walks;
- it isn't under the buttons of the window, when they are drawn here.

**What is never in one**, and makes the canvases around it walked: an effect behind a canvas (it reads all that is under it), a canvas that is kept (`will-change`, itself can be
one when it's drawn as usual) or that moves as a whole, one that is translucent and has others, a `<canvas>` with a surface (its image would be copied when a script draws).
What is next to them still has its sections.

**Who holds what.** The sections of `m_Drawn` are in `m_DrawnSections`, the ones in another are in that one; canvases only have a weak pointer. So `m_Drawn` is replaced at each frame that is
walked, even one that shows the same. A section has its scopes (`shared_ptr`, `TransformScope::around`). The items of the lists stay plain data: a `shared_ptr` in each cost 7% of a frame where all moves.

**Comparing** (`Expand()`): after what is the same at both ends, the sections that only one of the two lists has are replaced by what they have, so a section that is
made or lost isn't a change.

`NIDIUM_VERIFY_REDRAW=1` walks and resolves again each section it could have taken and compares: "something changed in a section, and nothing told it".
`NIDIUM_NO_SECTIONS=1` goes through everything. Test: `tests/dom/run.sh changes`, random changes of a page with both, and the pictures of the first compared (`compare.py`) with the
ones where every canvas is walked; breaking `changed()` on purpose makes both fail.

Measured with `tests/bench/many` (nothing in it says `will-change`; M5 Max, hidden window), millions of instructions of the process for a frame, before and after:

| | 50,000 boxes in 500 | 1,500 cards (19,500 elements) |
|---|---|---|
| a color changes | 83, 2 | 33, 2 to 5 |
| its place changes (a layout) | 87, 4 | 43, 12 |
| everything moves | 595, 598 (3% more cycles) | 404, 407 (4%) |

A board of a design tool (52,000 elements, then 156,000), one light that turns around a page: 13.1 and 18.7 ms of processor a frame before, 5.1 and 5.4 after.

## The opacity of a group (2026-12-24)

The opacity of a canvas is the one of it and all it has, at once, as in CSS and UIKit (until then it was multiplied into
each canvas, and a parent was seen through its children). The walk (`CanvasHandler::Whole`) records each translucent canvas that
has children with its part of the list (`Context::m_Groups`, the parents before what is in them): the items of the list are in the order
they are drawn, so a group is a range. `ComposeContext::opacity` is then the one of the canvas alone, or 1 when it's a group.

- `Context::Layers` opens the layers (`saveLayer()`) that an item needs, and closes the others, when it's drawn: a group with nothing
  in the part that is drawn has none. A layer has the bounds of its group.
- Without a layer (`Group::live` false), each has the opacity: one canvas alone, or 8 at most that don't touch each other (`kApart`:
  the same picture). Also, and there the parent is seen through: a background effect that reads the window, a program of OpenGL (WebGL and
  shaders of the OpenGL builds), which can't be in a layer. The groups around these have none either.
- `Composition::opacity` is the whole product and `Composition::group` the groups it's in: a parent that fades redraws where all its
  children are, and an effect over it filters again.

## What moves as a whole (`Context::movesAsOne()`, 2026-12-24)

A canvas whose transform or opacity isn't the one of the last walk (`m_ScopeId`, `m_LastOpacity`), and that had enough canvases drawn
in it (`m_ScopeContent`: 16, or 2 when it's translucent, as it would be a layer), is drawn once in a texture, which is what is
composed while its content is the same. `Context::m_Moving` has one entry for each, gone 5 frames after it stopped (then it's drawn as
usual, as sharp as it can be). `Context::m_Units` are the ones of a walk, each a range of the list, never one in another.

- The walk goes through all of it (`LayerizeContext::m_Whole`), out of the clip of the window too: the texture is right
  whatever shows of it later. `m_ClippedInside` and `m_Inside` are what clips *in* it (`ComposeContext::inside`); `clip` is
  still what shows, which the events of the mouse use. What is drawn that way gets its `paint` before it's seen.
- `Context::frame()` makes a hash of what the items are, without the transform nor the opacity of the canvas that moves (the groups in it
  are in the hash). The same hash as the frame before makes the texture. `Composition::moving` is that hash with the scale:
  going in and out of the texture is a change, that the partial redraw sees.
- The textures made in the same frame are one image (`Moving::place`), in rows. One each took a pass each to draw, then a texture to bind
  each at every frame: 300 groups that fade took 3.2 ms a frame, 1.6 in one image.
- A transform in it is in the texture (2026-12-24): its `TransformScope` says so (`whole`), with what clips it there (`inside`) and what it is
  without what is around (`innerId`, for the hash: `id` has the transform of what moves). `EnterInner()` draws in it, `InnerArea()` is where
  it is. One that changes at each frame makes the outer one refused after 8 changes, then it's tried by itself.
- Refused until it stops: an effect behind a canvas, a canvas placed in the
  window, a program of OpenGL, more than twice the window, 8 changes without its texture having been used. All the textures: 4 windows.
- A scale: the texture is made 1.25 times larger than what is needed, and again when it's 1.1 times too small or twice too
  large. At most 3 times the pixels of the window.
- `m_InkKnown` can't be asked of what moves: `setTransform()` calls `spilled()` at each frame.

One panel with 1,000 elements (M5 Max, 120 Hz, visible window, CPU ms a frame, Chrome in the same run): translate 0.92 (4.8
without a texture, Chrome 1.62), scale 0.91 (4.9, 0.83), rotate 0.94 (4.6, 2.09), opacity 0.90 (2.4, 1.89). 300 cards of three canvases,
the build before the opacity of a group / after, the two in turn: fade 2.8 / 1.6, fade and slide 2.8 / 2.1, slide at half 2.7 / 2.1, fade
while the inside changes 5.0 / 4.8, at half while the inside changes 3.5 / 4.5 (a layer each at every frame; Chrome 9.5). 300 cards of one canvas
and 1,000 boxes: the same. The panel with 1 or 100 turned elements in it, that slides: 0.95 (4.9 when they refused
the texture, Chrome 1.6); that fades: 0.93 (3.5, 0.8); with one that spins while it slides: 4.7, not in a texture (2.6).
`NIDIUM_NO_MOVING_TEXTURE=1` to compare, `getFrameStats().moving` counts the textures drawn. Tests: the last
section of `tests/dom/display`; with that variable only the ones that count textures fail (the picture is the same).

## What is kept as a texture (`will-change: transform`, `Graphics/KeptTextures.*`, 2026-12-29)

For a board of hundreds of pages in a parent that is panned and zoomed (asked by sick: 429 pages, 43,000 elements). `movesAsOne()` can't do
it: the board is larger than any texture. The page says which elements are worth keeping, `DisplayStyle::kept` →
`CanvasHandler::setKept()`. `Context::m_KeptTextures` has a `Kept` for each.

- At rest everything is drawn as usual. When the matrix of one changes, the walk asks `textureFor()` and doesn't go into the canvas
  (`DrawnKept` in `layerize()`): one item of the list, `ComposeContext::kept`. It still goes in when it's under the buttons of the window
  (the ones that are drawn here), then replaces what was listed. 100 ms without a move and they go back to the usual drawing, 1,500 canvases a
  frame (`kSettleCost`): all at once was a frame of 40 ms, too late for a move that starts again.
- The textures are made after the frame is drawn (`finishFrame()`): 3 ms or 1.5 windows of pixels a frame, one while something moves, the ones of the
  window first, the others by their distance to it. `sharp` has the scale it's shown at, `small` 24k pixels, for a zoom out and what
  is out of the window. No sharp one is made while the scale changes (`m_ScaledAt`), for any of them: it would be of a scale that is gone. A
  texture less sharp than 0.7 of what is needed isn't used while the frame has the time to draw the canvas (`kDirectCost`).
- They have mipmaps: a texture shrunk without them flickers.
- The sides of the box are on whole pixels of the window, moving or not (2026-12-29): with a side in the middle of a pixel, a white page and the dark
  design that covers it were each drawn there with a part of their opacity, and a light line blinked around the pages. `OnPixels()` gives the matrix (each
  side to the closest pixel, at least one pixel, nothing when it's turned), for the walk, `drawTo()` (`toImage()`) and `make()`. In the walk it's a
  `TransformScope` more (`onPixels`), that all that is drawn follows. The mouse, `getBoundingClientRect()` and `KeptTextures` itself (is it moving, at which
  scale is its texture) follow `asked`, the matrix without it: a page of 7.8 pixels is 7 or 8 wide during a pan, its texture would be made again each time.
  When it's a pixel wider than its texture that one is stretched: its texts are a bit softer until it stops, its sides are the same.
  A page too small for a texture has it too, so what it's in doesn't move as one texture when it's mostly such pages (`tooSmall`): it would be on the
  pixels of that texture. In something that fades or moves as a whole for another reason, it isn't done.
  Checked again 2026-12-30, now that a color that is covered isn't drawn (`isCovered()`): without it no light line in the test, but 477 pixels of the sides change when the move ends.
- A window that is resized counts as a move (2026-12-30, `windowResized()`): its image is a new one, all of it is drawn again at each size. The board of sick with all its
  52,000 elements in view: 80 ms a size before (98% of it drawing), 5 to 6 after. `Context::sizeChanged()` tells it: the frame doesn't know its size before it's drawn.
- Within half a second of a move a frame gives 1 ms to the textures instead of 3 (2026-12-30, `kMakeTimeMoved`): `present()` waits for the GPU, about 0.35 ms a texture, which `kMakeTime` doesn't count, so
  a zoom that hesitates more than 100 ms got frames of 13 to 24 ms (seen in the recording of a real pinch). Zooms with pauses of 105 to 300 ms on the board of sick, frames over 12.5 ms: 28 to 31 of 1,055
  before, 10 or 11 of 1,074 after (MacBook at 120 Hz). What stopped is drawn as it is meanwhile, so it is sharp as soon; a move that starts again before they are all made shows more of the older textures.
- What changes: `touched()`, called by `spilled()`, `invalidate()`, the scroll, the opacity (told to the parent: its own opacity and transform
  aren't in the texture). The flag of Yoga for a new layout isn't enough: it's also set for what is next to something that
  changed, and all the pages were made again; `LayoutOf()` compares the places (from its corner: where it is itself doesn't count). Whoever clears that
  flag for a kept canvas calls `CheckLayout()` first: the walk did it while nothing moved, and the next move showed the layout before. A 2D context, WebGL or an effect of
  the application draws without a word: a signature of their content is compared at each frame (`foreign`).
- More than 4 changes, each within 10 frames of the one before: drawn as usual until 300 ms without one. Only that one.
- Refused: less than 8 canvases, its own backdrop filter, one in it unless the element is opaque and clips (it can only read the element then), a zoom,
  a canvas placed in the window, a program of OpenGL.
- A texture that can't be made (too high, no room) isn't counted: it made another frame be asked for, for good.
- With OpenGL, making one leaves its framebuffer bound: the frame binds the one of the window again before the swap (macOS didn't show it otherwise), and
  `readScreenPixel()` binds it itself.
- Budget: 8 windows of pixels, from 64 to 256 MB. `makeRoom()` drops the sharp ones that left the window first, then the small ones.
- In a kept element no record is put in a texture of its own (`ComposeContext::inKept`): these textures were left at each move and made again after, 13 to 17 ms
  a few frames into a move. So its shadows are drawn again when it's shown smaller, where elsewhere their texture is shrunk without mipmaps: the only
  difference of pixels at rest (1 of 255 at 100%; up to 19 on the edges of shadows, 53 on an outline, when the board is at a fraction of a pixel), and it's
  the sharper one. While it moves it's shrunk with its mipmaps (edges inside differ by up to 150 of 255 below 50%). Drawing them again everywhere costs 35% more without the property (the board at 2%: 18.4 → 25 ms).
- It forms a containing block, as in CSS (`applyTransform()`).

Measured on that document (M5 Max, hidden window 1440x900 @2x, 120 Hz, animations off, only the transform of the board set at each frame), without /
with the property. Pan at 2%: median 18.4 / 8.3 ms, 95% 19.4 / 10.3, processor 99% / 33%. Zoom around 3%: 22 / 8.3, 32 / 10.2, 98% / 28%.
Pan at 19%: 8.3 / 8.3, processor 57% / 36%. No frame above 11 ms, but one of
20 to 35 ms 10 s after the start: the collection of V8 that compacts, not this. Five minutes of pans and zooms: the memory of the process stays at 1.27 GB. `getFrameStats().kept` counts the textures made, `NIDIUM_NO_KEPT_TEXTURE=1` to compare. Tests: the last
section of `tests/dom/display`.

Those tests ask for the pixels of the texture and the pixels of a straight draw of the same frame to be the same (`without()`): the property may not change
what is shown. That holds where the rasteriser is exact, which is what they were written for. The software rasteriser of Mesa (`llvmpipe`) is not: the sides
of a box inside a page come out a fraction over, so about 7500 pixels of that scene differ by more than 40 of 255 and the glyphs by up to 231, at the edges
of the boxes and through the text, not at the edges of the shadows (measured on Debian 13, 2026-12-31). A probe at the top of the block asks the rasteriser
the question (`without(0)` while a texture is live) and the comparisons stand down where the answer is no, which is said on the line of the result; the
checks that don't read the texture back are made everywhere. The OpenGL of a GPU wasn't measured: on the machine of that measure, naming another EGL than
the one of Mesa reads the whole window back as white (`notes/tests.md`), and two blank frames compare equal, which says nothing.

## A background that is hidden (`CanvasHandler::isCovered()`, 2026-12-29)

A box that only has a color, whose first child that is drawn has the same place, the same size and an opaque background without rounded corners, isn't
in the list of what is drawn (`layerize()`, `drawTo()`). It's for the pixels more than for the time: where their edge is in the middle of a pixel (a
transform), each has a part of its opacity, and the color of the parent showed around the child. Chrome 159 does the same (measured: nothing of the parent
with one child that covers it, a line with two halves). Nothing is remembered: it's looked at by each walk, on the child it goes to next. Pan of 43,000
elements that are all drawn: 18.5 to 19.1 ms with it, 18.9 to 19.2 without. An opaque background is a color, or a gradient whose colors are all opaque and
that is painted in one piece over the whole box (`BoxLayer::hides()`, from the same `place()` as `paint()`): not one in tiles, nor a picture. 10,000 boxes
each under a gradient, moving: 4.7 to 4.9 ms of CPU for a frame, 5.2 to 5.4 when only the colors counted. A parent with a shadow, a border, a text or an image is drawn as
before (they are in the same record as its color), and so is one that several children cover together.

## An element as an image (`Graphics/Capture.*`, 2026-12-26)

`node.toImage()` (and `element.toImage()`, `dom/geometry.js`) draws a canvas and all it has on a surface of its own, at any
scale, and encodes it. `CanvasHandler::drawTo()` is a second, simpler walk: `layerize()` depends on the window everywhere (the
clip, the places, the mouse, the groups and what moves as a whole), and only paints what is seen. What the two do the same
way is in functions they share (`isDrawn()`, `takeSize()`, `paintIfNeeded()`, `drawsInside()`, `imageRect()`, `BackgroundEffect::draw()`): **a rule
about how a canvas is drawn goes there**, and gets a scene in the "as in the window" checks of `tests/dom/display`, which compare
the pixels of the window with the ones of `toImage()`. It draws the records (`composePicture()` with `larger`, never the image that is kept of one), so
nothing is stretched but the surfaces (a `<canvas>`, WebGL).

- What the walk never went to has no size nor record: `drawTo()` does what the walk would (`takeSize()`,
  `paintIfNeeded()`), and leaves the flag of Yoga (`YGNodeGetHasNewLayout()`) to it.
- The rows of a long list are made first, for good (`DisplayNode::makeRows()`): out of the window none would be.
- Left out: what is placed in the window (`position: "absolute"` of the canvases), and what a program of OpenGL draws
  (`preComposeOn()`). As in the window, a translucent parent
  isn't drawn as a whole when something in it reads what is under it: each of its canvases has the opacity.
- CoreGraphics encodes the JPEG on macOS and iOS (that Skia has no libjpeg). No WebP: CoreGraphics doesn't write it.

A frame of 360x420 with a field, a blur and 200 rows, at 2x: 6 ms, PNG included (95 the first time: the rows, the pipelines).
Tests: `toImage()` in `tests/dom/display`.

## Partial redraw

A frame that is drawn only draws the parts of the window that changed (Metal only): the difference between the
two lists gives the damage (`damageBetween()` in `Context::frame()`: where each canvas that changed, came or went
was and is, `Composition::bounds`; a change of order gives up and draws everything), each part is drawn alone
(clip, clear, then only the canvases that touch it, in order), and the rest of the image is left as it is. The
window has 2 or 3 images used in turn, and the one a frame draws in is 2 or 3 frames old: each image accumulates
the damage of the frames it missed (`MetalContext::addDamage()`, given back by `nextSurface()`), and is drawn
entirely the first time and after `damageAll()`. There are 8 parts at most (`AddRedrawArea()`): over it, the two whose rectangle adds
the least are one, again and again (until 2026-12-28 it was one rectangle around all of them: 18 small discs that pulse on a board had
all of it drawn at each frame, 2.95 million pixels, 0.19 now). Whatever makes a canvas draw somewhere must therefore be in its
`Composition` (the key that is compared) and inside its `bounds`: something drawn on the window that isn't there
stays wrong on screen. `NIDIUM_VERIFY_REDRAW=1` checks it: each frame that drew a part of the window is compared,
pixel by pixel, with the whole window drawn apart, and a difference prints a `[redraw] MISMATCH` line (also
counted in `document.getFrameStats().mismatches`). Run the frontend tests and a few applications with it after
changing the composition; `NIDIUM_NO_PARTIAL_REDRAW=1` draws the whole window, to compare. Known
differences, which aren't forgotten parts: a background with round corners that is a gradient or an image
(`BoxLayer::paint()` clips to the round shape when it's a few tiles) is smoothed differently by Skia when
another clip is there, so the pixels of such corners differ a little (`dom-showcase`, Animation page).

With OpenGL the
window is always drawn entirely (the content of the back buffer after a swap isn't known; `EGL_EXT_buffer_age`
would tell on Linux).

## Pacing

On macOS the frames are paced by the display: a `CVDisplayLink` thread calls `UIInterface::displayTick()` at each
refresh, which wakes the loop up to run `UIInterface::tick()` (events of the system, then a frame if needed), and the
buffers are swapped without waiting (swap interval 0), so the loop is never blocked by the display.
`requestAnimationFrame()` callbacks get the time the frame will be displayed at. When the link doesn't tick (display
asleep, or `NIDIUM_NO_DISPLAY_LINK=1`), the `HandleEvents` timer runs `tick()` every 8ms as before

**A frame has a deadline** (macOS, 2026-12-30, `UICocoaInterface::tickStarts()`). A main thread that works a few milliseconds a frame is put on the efficiency
cores (95% of its cycles), and a gesture that starts again after 0.2 s had its first frames two or three times longer. While the user does something, and for a second
after (`UIInterface::userActs()`), the tick is in an `os_workgroup_interval` that ends at 3/4 of the refresh. Found by keeping the processor busy during the pauses, which
removed the late frames. What was hit:
- the thread must not stay in the workgroup without an interval that runs: slower than out of it;
- `CVDisplayLinkGetNominalOutputVideoRefreshPeriod()` says 0 before the link runs: the period is read at each tick of the link;
- `AudioWorkIntervalCreate()` (the only public way to have one) takes 30 to 40 ms the first time: on another thread, from the first frame;
- always on, a small animation that never ends goes from 155 to 470 mW, hence only while the user acts. `NSActivityLatencyCritical` and a real-time thread did less;
- the exact deadline (2.5 to 6 ms) changes nothing.

A board of 52,000 elements zoomed by pinches of 20 frames with pauses of 0.15 to 0.35 s, two M5 machines: 4 to 12 late frames of 280 without, 1 to 3 with; from the first event after a pause to
its frame, 15 to 21 ms (median) without, 9 to 14 with. A longer `kSettled` (300 ms, `KeptTextures.cpp`) was tried: worse without the deadline (what settles kept the
processor awake), nothing gained with it. `NIDIUM_NO_FRAME_DEADLINE=1` to compare.
While the user resizes the window all the frames are in one tick, the one of the press: each has a deadline of its own (`UIInterface::frameOfSystem()`). In the one of the
tick, long past, a size of the board of sick took 9.5 ms; 5.7 now, 4 without any deadline (the hidden window of a test: not measured with a real drag).

### At rest

The display stops ticking when nothing is drawn (2026-12-24; iOS since 2026-12-18, [platforms.md](platforms.md)). After
`kIdleTicks` ticks in a row that drew nothing (`UIInterface::countIdleTick()`), `restDisplay()` stops what the platform
asks at each refresh, and `m_DisplayIdle` is set. What may need a frame calls `wakeDisplay()`: an event of the system, or a
turn of the loop where JS ran, a message was handled or `requestFrame()` was called (`UIInterface::loopTurn()`, which compares
the counts `Context::needsFrame()` uses). `HandleEvents()` still ticks twice a second, for native code that did none of that, or
sooner when an animation in its `delay` is due (`Context::nextFrame()`: nothing else tells, it was up to 500 ms late on iOS).

- **macOS.** The events come from the run loop of the main thread, which the loop of nidium isn't. At rest the wait is therefore
  `nextEventMatchingMask:` (`waitAtRest()`), with the kqueue of nidium as a source of that run loop (a `CFFileDescriptor`; an
  event of ours, `kLoopEvent`, ends the wait) and the next timer as the limit. The event is left in the queue, for
  `pollEvents()`. AppKit can call JS while it waits (the end of a file dialog): it's in a `LoopTurn`. The first frame runs at
  once, not at the first refresh the link tells, with the time it will be displayed at (`m_DisplayedIn`).
- **Linux.** The connection to X11 or Wayland is a descriptor of the loop. An event that Xlib read ahead with something else
  waits for the timer (500 ms at most). No rest while a key is held: with Wayland, SDL repeats it when it's asked for its events.
- **Windows** (`WindowsUIInterface`). A thread waits for the clock of the compositor (`DCompositionWaitForCompositorClock()`) and
  calls `displayTick()`. At rest the main thread waits for a message, for the completion port of the loop
  (`APE_loop_handle()`) or for the next timer (`MsgWaitForMultipleObjectsEx()`). The messages are asked for at the top of a turn,
  outside of any JS. While somebody moves or resizes the window the system has its own loop: SDL's `EXPOSED` events run our turns
  (`whileResized()`). 2026-12-25, window hidden: 0.1% of a core at rest.
- `NIDIUM_NO_REST=1` never rests, to compare with.

Measured 2026-12-24, 10 s, window hidden, M5 Max at 120 Hz: a document that draws nothing 0.12% of a core and 7 wake ups a second
(0.93% and 142 without rest), a caret that blinks 0.5% (1.2%). In the Linux machine (Xvfb) 14 context switches a second
(126), 10 with Wayland; a key gets to the application in 3 to 6 ms (5 to 10). `kIdleTicks` is 10: with 30 a caret kept the link half of the
time (0.84%), with 4 something that changes every 100 ms cost more than without rest (1.86% against 1.70%: to stop and start a
`CVDisplayLink` isn't free). At rest macOS groups the timers of an application in the background: one of 613 ms was 3 to 8 ms late.
