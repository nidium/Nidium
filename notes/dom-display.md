# DOM: display, scrolling, text, paint, canvas, media, focus, text fields

The rest of the DOM (nodes, events, selectors, markup, styles, the window) is in [dom.md](dom.md).

- Display: nidium displays a document, `dom/display.js` is what belongs to HTML. Each node of the document
  has a node of a `DisplayTree` (`Display.nodeOf()`), which is told what the document is told (`inserted()`,
  `removed()`, `text()`, `attribute()`, `state()`: the `DocumentStyles` of the document relays). The tree
  computes the styles, makes the boxes and the texts, lays them out and paints them without any script.
  What is left in JS: the sheets given to the tree, the events of the mouse, what an element says of its
  box (`scrollTop`, `clientWidth`, `getComputedStyle()`), and what nidium doesn't draw yet, on a canvas
  given to the node as its box (`createBox()`, `node.setCanvas()`): a field, a `<canvas>`, a
  control, a background that has a picture (`url()`), a box that scrolls and its bar. Changes are applied once per frame:
  `Display.flush()`, called by the `_onbeforelayout` hook of the window (`JSWindow::callBeforeLayout()`,
  after the `requestAnimationFrame()` callbacks, before the layout), gives the tree the sheets that changed
  and the states, then the tree styles (`styleFlush()`) and tells which of the elements that have a canvas
  of `display.js` got another style (`takeChanged()`, `stylesChanged()`). One whose style only places it, or
  sizes it, isn't in there: its script would draw the same thing, and a canvas that is resized is painted again
  (`Styler::kPlaceStructs` in `DisplayTree.cpp`; `object-fit` and `object-position`, which are in the struct of
  the place for Stylo, have a bit of their own: `OBJECT_BIT` in the host). So nothing `display.js` reads of a
  style can be `width`, `left`, a margin...: it isn't told when they change. Moving an image or a gradient costs what
  a plain box does (2026-12-22, 500 that all move: 2.4 to 2.7 ms of processor time a frame). 1,000 elements moved at each frame
  (`left` and `top`) cost 0.6 ms of JS, 5,000 cost 2 ms and a frame of 17 ms (2026-12-21; nodes of a display tree:
  0.5, 1.3 and 14 ms). `align-content`
  (`center`, `end`) on a block moves what it has when it's higher than it, as in CSS: it's how a `<button>`
  has its label in its middle (default stylesheet). This is the flexbox of
  Yoga, not the layout of CSS: a flex container is one; a block is a column; grids, floats and tables aren't
  laid out, `position: fixed` is `absolute`, no `z-index`, transforms.
  `<select>` only shows its value. The mouse events the canvases get become the ones of the DOM
  (`pointer*`, `mouse*`, `click`, `dblclick`, `contextmenu`, `wheel`), with `:hover` and `:active`. Clicks
  in a row (`detail`: a word, a line) are presses at the same place, 4 pixels at most from the one before.
  The cursor is the `cursor` of the element under the mouse (`Display.updateCursor()`, after the styles of
  what is hovered): `canvas.cursor` of the canvas that is there, which takes the names of CSS (`default`,
  `pointer`, `text`, `grab`, `grabbing`, `crosshair`, `col-resize`, `row-resize`..., `none`). A canvas
  without cursor has the one of its parent, so only the canvas under the mouse has one. On macOS a cursor is
  one of SDL (`UICocoaInterface::setSystemCursor()`): its view has a cursor rectangle, what is given to
  AppKit directly doesn't last.
  `tests/dom/run.sh display` checks all this by reading pixels and the geometry of the canvases.
- Scrolling: a box with `overflow: auto` or `scroll` is scrolled by its canvas (`scrollableX/Y`: what is out
  of the box isn't drawn), and so is the window when the document is higher than it. The wheel and the trackpad
  are native (see "Scrolling" in [applications.md](applications.md)); the `mousewheel` event of the canvases is the `wheel` of the DOM. `display.js` keeps the position in its limits after each
  layout (`clampScroll()`, which also lets go of the boxes that aren't in the document anymore: `scrollers` would
  keep them, `putBack()` adds the ones that come again), fires `scroll` once per frame (on the element; on the
  document for the window),
  and shows a bar while it's scrolled (a canvas over the right side of the box, `showBar()`). The bar is
  used with the mouse (`barMouse()`, before anything else in `Display.mouse()`): it comes when the mouse is
  over the side where it is (`laneAt()`, from the place of the boxes: a bar that isn't shown gets no event),
  wider and on a track as long as the mouse stays, its thumb is dragged, a press above or under it scrolls
  by nearly what is seen. The document gets none of these events (no focus, no click), only the hover. A thumb that is dragged
  goes on when the mouse is out of the window: SDL keeps the mouse for the window while a button is down, and
  the moves and the release that are over no canvas go to the one that was pressed
  (`Context::triggerHeldEvents()`, after the events of the canvases; before 2026-12-18 they were dropped, and
  the release never came). It's the same for a selection and for what follows `pointermove` on the document. The
  window tells when the mouse leaves it (`_onmouseleave`, `Display.leave()`): nothing is hovered anymore. Elements have
  `scrollTop`, `scrollLeft`, `scrollHeight`, `scrollWidth`, `clientHeight`, `clientWidth`, `scrollTo()` and
  `scrollBy()`: the sizes are the ones of the last layout (nothing forces one), and a position that is set is
  clamped after the next, so `scrollTop = scrollHeight` goes to the end of what was just added. A box that
  scrolls isn't the canvas of its text (its text has its own), and what it scrolls ends after its padding
  (`CanvasHandler::m_ContentHasEdges`). The wheel stops where the native code says what is scrolled ends
  (`CanvasHandler::scroll()`: the children of the canvas), which has to be what `contentOf()` finds: a canvas
  added over a box that isn't a part of what it has (its bar) is `position: "fixed"` for `setLayout()`, which
  is neither scrolled nor counted. A box with `position: fixed` in CSS is given as `absolute`. It's also where the absolutely positioned boxes it has are placed
  (`relative` for Yoga, even when it's `static` in CSS): its canvas scrolls and clips them anyway, and its bar
  is one of them. Not done: `window.scrollY` and `scrollTo()`,
  smooth scrolling, a bar for what is scrolled sideways, `position: sticky`, the horizontal scrolling of a text that
  doesn't wrap (its canvas is as wide as its box), and the clip follows the box, not its round corners.
- Text is laid out by paragraphs (see Text in [skia.md](skia.md)). What a box has of text and inline boxes between
  two blocks is a run: one `Paragraph`, drawn by one canvas that Yoga measures with it. All of this is the
  display tree's (`Graphics/DisplayTree.cpp`). `collect()` goes through
  the children and writes what the paragraph is made of in a list (a text style to push, a pop, a string,
  the box of an atom); the paragraph is only built again when this list changed, so looking at a box again is
  cheap. White space is collapsed there, as `white-space` says, across the text nodes of the run.
  - A box that only has text is the canvas of its run: its paddings are added by Yoga. Otherwise a
    run has its own canvas, in the order of the document among the blocks.
  - An inline box without padding, border nor margin is a span: no canvas, a style pushed in the paragraph of
    the box it's in, through any number of spans. Its
    `text-decoration` goes to the text of its children, its `background-color` is the one of its text. The mouse
    finds it from the place of its characters (`tree.nodeAt()`), so `:hover` and the events of a link work. An inline
    box that has a block inside is displayed as a block (`collect()` takes back what it added).
  - The other inline boxes (`inline-block`, `inline-flex`, the controls, a span with a padding) are atoms: a
    placeholder in the paragraph, and their canvas next to the one of the text in a canvas for both (the one
    Yoga measures can't have children), placed out of the flow. A placeholder needs the size of its atom, which
    the layout gives: after the layout, the tree (`DisplayTree::place()`, and `Display.place()` from the
    `_onafterlayout` hook of the window for the boxes of `display.js`) gives the
    paragraph the sizes that changed and puts the atoms where the lines have them; when something moved it
    returns true and the layout is computed again (`Frontend::Context`, 4 times at most per frame). An atom
    doesn't break in lines.
  - `system-ui`, `-apple-system`, `ui-sans-serif` are the font of macOS (San Francisco, `.AppleSystemUIFont`
    for CoreText: it has no family that is listed) and `ui-monospace` its monospaced one; `sans-serif` stays
    Helvetica Neue. The form controls use `system-ui` by default.
  - The text properties that are applied: `font-family` (the whole list), `font-size`, `font-weight`,
    `font-style`, `color`, `line-height`, `letter-spacing`, `word-spacing`, `text-align` (`justify` too),
    `direction`, `white-space`, `text-transform`, `text-decoration-*` (but the thickness), `text-shadow`,
    `vertical-align` (`sub`, `super` and lengths on spans; `middle`, `top`, `bottom` on atoms),
    `text-overflow: ellipsis` (with `white-space: nowrap` and a hidden overflow) and `line-clamp`.
    `<br>` is a line feed. Not done: `text-indent`, `word-break`, `hyphens`, tabs, floats, `::first-line`.
- Who paints: a box whose paint is a color, gradients, borders, shadows, an outline, a text and the image of an `<img>`
  (`Display.showImage()` gives it to the node) is painted by nidium
  (a `BoxContext` with the `BoxStyle` of its `DisplayStyle`, made by `ComputedDisplayStyle.cpp`), and so is
  the canvas of a run. `Display.paint()` is for the boxes of `display.js`: the fields, the
  controls, and whatever has a `url()` in its `background-image` or scrolls (an `<img>` too, then).
- Paint (`dom/paint.js`): what a box draws behind its content, parsed once per computed style (`paintOf()` in
  `display.js`) and drawn in this order: the shadows around it, its color, the layers of `background-image`
  (the last one first), the shadows inside it, its borders.
  - A layer is a tile (a `linear-gradient()`, a `radial-gradient()`, a `url()`) with its `background-size`
    (`cover`, `contain`, lengths, `auto`), `background-position`, `background-repeat` (repeated or not, on each
    axis), `background-origin` and `background-clip`, clipped to the round corners of the box
    (`ctx.roundRect()`, native). A gradient is made once per size of tile and kept on the layer; a radial one
    is a circle of radius 1 that is scaled when it's drawn, which gives the ellipses. A picture is asked once per style: one
    that failed isn't asked again at each paint (`images.js` forgets it, so that another element can).
  - The background of the root element, or of the body, is the one of the window: its color and its layers
    are drawn by the viewport, at the size of the window (`Display.updateBackground()`).
  - `box-shadow`: any number of them, with spread, blur and `inset`. `ctx.boxShadow()` (native) draws one as
    CSS has it: around the box only (nothing under it, a transparent box stays so) or inside it only. The
    canvas of the box has a `coating` as wide as what its shadows and its outline need (`paint.reach`).
  - Borders that are the same on the four sides are one stroke. The others are drawn by `ctx.boxBorders()`
    (native): what is between the round shape of the box and the one of what is inside, each side with its
    color up to the diagonals of its corners (so borders of a box without size draw a triangle). Only
    `solid` : the other styles (`dashed`, `dotted`, `double`...) are drawn as it.
  - Images (`dom/images.js`): each URL is loaded once with the `Image` of nidium and shared by what uses it;
    a box that waits for one is painted again when it comes. `<img>` is a leaf box that has the size of its
    image, or the one its `width`/`height` attributes give (one of them alone, or one CSS size alone, keeps
    the proportions through `aspectRatio`), drawn where `object-fit` and `object-position` put it. It has
    `naturalWidth`, `naturalHeight`, `complete`, `currentSrc`, `decode()`, and fires `load` or `error`.
    `width` and `height` are the attributes, and the size of the image without them (not the one of its box).
    `new Image(width, height)` makes an `<img>`, as in HTML (`standard.js`): the `Image` class of nidium, which
    `images.js` loads the pictures with, isn't a global of a standard application.
  - Not done: `conic-gradient()`, gradients that repeat (drawn once), `background-attachment`, `border-image`,
    `srcset`/`<picture>`, `loading="lazy"`, one radius per corner, `filter`, `mask`, `clip-path`.
- `<canvas>` (`HTMLCanvasElement` in `dom/html.js`): `getContext("2d")`, `getContext("webgl")` and
  `getContext("webgpu")` (see [webgpu.md](webgpu.md)) give the
  contexts of nidium, of a canvas of nidium the element owns once one was asked (`s_Surface`): it's drawn
  whether the element is displayed or not, and `fitSurface()` in `display.js` puts it in the canvas of the
  box, inside its paddings and borders (the mouse there is on the element: `s_PartOf`, as for a bar).
  - As in HTML, `width` and `height` are the pixels of its bitmap (`canvas.setSurfaceSize()`, see [graphics.md](graphics.md)),
    stretched to the box, whose size they are when CSS gives none (300 by 150 by default, the proportions are
    kept when CSS gives one size). A unit of the context is a pixel of the bitmap: for a sharp one on a
    display with a ratio of 2, the application makes it twice as big as its box and scales, as on the web.
    Setting `width` or `height` gives another bitmap, empty (the state of the context is kept, but the
    transform). With a WebGL context, only another size does, and the viewport stays what it was (see
    [webgl.md](webgl.md)).
  - `autosize` (attribute, `autoSize` property: of nidium, read when the first context is asked) is what the
    canvases of the framework of 2016 did: the bitmap is the box, with the pixels of the display, a unit is a
    point (also for `gl.viewport()`), and it follows the size of the box: the element then gets a `resize`
    event, what was drawn has to be drawn again.
  - `ctx.canvas` is the element, a WebGL context has `drawingBufferWidth`/`Height`, and `drawImage()`,
    `createPattern()`, `texImage2D()` and `texSubImage2D()` take a `<canvas>` or an `<img>` (wrapped once on
    the prototypes of nidium, `wrapSources()`).
  - What the 2D context of nidium doesn't have of the one of HTML is added to its prototype
    (`completeContext2D()`): `font` (a font of CSS: its size, its first family, bold and italic set
    `fontSize`, `fontFamily` and `fontStyle`; the text is kept by nidium with the state, `fontText`),
    `resetTransform()` and `ellipse()`. The properties of the native classes can't be redefined (they are
    permanent): what the DOM changes has to have another name there. `setShader()` (`additions/Context.js`,
    loaded for standard applications too) puts a fragment shader over what a 2D context drew.
  - The surface is the only child of the canvas of the box, in its flow: out of the flow Yoga would place it
    in the closest parent that is positioned, which isn't its box.
  - Mouse events have `offsetX`/`offsetY` (from the inside of the borders of the target, `Display.fire()`).
  - `toDataURL()` gives the bitmap as a PNG (`canvas.toDataURL()` of nidium, native: `JSCanvas::Snapshot()`
    makes an image of what a 2D or a WebGL context has, the latter read by the CPU ; any other type asked
    is a PNG too, as HTML allows), and an `<img>` loads a `data:` URL: `images.js` gives the bytes to the
    `Image` of nidium (`image.src = arrayBuffer`). `drawImage()` takes a canvas with a WebGL context
    (`Snapshot()` again): its drawing buffer, so nothing after a frame unless it's preserved.
  - Not done: `toBlob()`, a JPEG from `toDataURL()`,
    `object-fit`, and in the 2D context: `getTransform()`, `Path2D`, `isPointInStroke()`,
    `createConicGradient()`, `filter`, the metrics of `measureText()` but `width`, a list of fonts (the first
    family is the font).
- `<video>` and `<audio>` (`dom/media.js`, the classes are made there for `html.js`): the media elements of HTML
  over the player of nidium. A `<video>` has a `Video` of nidium that draws on a canvas the element owns, whose
  bitmap has the size of the video (`setSurfaceSize()`); an `<audio>` has a `source` node of the audio graph. Their
  sound goes to one `target` node through a `gain` node per element (`volume`, `muted`).
  - What is there: `src`, `load()`, `play()` (a promise), `pause()`, `currentTime`, `duration`, `paused`, `ended`,
    `seeking`, `readyState`, `networkState`, `error` (`MediaError`), `volume`, `muted`, `loop`, `autoplay`,
    `buffered`/`seekable`/`played` (`TimeRanges`), `canPlayType()`, `videoWidth`/`videoHeight`, `poster`,
    `getVideoPlaybackQuality()` (the pictures shown and dropped, `Video.shownFrames`/`droppedFrames` of nidium:
    how tests tell that a video plays well), and the
    events (`loadstart`, `durationchange`, `resize`, `loadedmetadata`, `loadeddata`, `canplay`, `canplaythrough`,
    `play`, `playing`, `waiting`, `pause`, `timeupdate` every 250 ms, `seeking`, `seeked`, `ended`, `volumechange`,
    `error`, `abort`, `emptied`), fired later in the order of HTML (`later()`: a microtask). `new Audio(url)` makes
    an `<audio>` (`standard.js`; `Audio.getContext()` of nidium stays on it).
  - The state of an element is one record (`s_Media`). The events of the player of nidium are only what moves it
    (`ready`, `frame`, `seek`, `end`, `error`); the ones of the element come from what the element was asked. Seeks
    are given to nidium one at a time (`seek()`, `sought()`): the last time asked replaces the ones that wait.
    While it's paused `currentTime` is the time it was paused at or sent to, not the clock of nidium.
  - `display.js` draws what `media.pictureOf()` gives, as an `<img>` (`paintImage()`: `object-fit`, `contain` by
    default, `object-position`, round corners): the poster until it's played or sought, then the canvas of the
    video, at each `frame` event (`observer.frame()`: a repaint, nothing else). Its size is the one of the video
    (of its poster before, 300 by 150 without), as an `<img>` has the one of its image. `drawImage()`,
    `createPattern()` and `texImage2D()` take a `<video>` (`media.sourceOf()`).
  - An element that plays is kept (`active` in `media.js`) whether a script refers to it or not; one that is
    removed from its document is paused; the others are collected with their player.
  - Files are opened by their path, and only the ones under the directory of the application (`Core::Path`).
  - Not done: `controls` (an `<audio>` is never displayed, a `<video>` has no bar), `playbackRate` (setting
    another speed throws), `<source>` and `<track>`, `preload` (everything is opened at once), `progress` and
    what tells about the network, and a `<video>` whose file has no video stream fails.
- Focus (`dom/focus.js`): `focus()`, `blur()` and `document.activeElement`, the events (`blur`, `focusout`,
  `focus`, `focusin`), `:focus`, `:focus-within` and `:focus-visible` (after a key, and always for a text field).
  What can have it: form controls that aren't disabled, links with a `href`, anything with a `tabindex`. A press
  of the mouse gives it to the closest such parent (to nothing otherwise), the Tab key to the next one in the
  document (positive `tabindex` first), a label to its control, `autofocus` when the layout is ready. Enter and
  the space bar click what has it (buttons, checkboxes, links). `outline` is drawn around the box: its canvas
  has a `coating` as wide (`Display.around()`), and an inline box with an outline isn't a span anymore.
- Text fields (`dom/editing.js`): `<input>` of the text types and `<textarea>` are edited. The value and the
  selection are on the element (`selectionStart`, `setSelectionRange()`, `setRangeText()`, `select()` in
  `html.js`); editing changes them as the user does, through `html.internals.setText()` and never through the
  `value` property, which React replaces on the element to know what it wrote itself. Each change fires
  `beforeinput` (cancelable) and `input` with its `inputType`; `change` comes when the field loses the focus
  or on Enter, which also submits the form of an `<input>`.
  - The caret stops between grapheme clusters (`Intl.Segmenter`, also for the words): an emoji is deleted at
    once. Keys are the ones of macOS there (alt: words, cmd: lines and commands, the ctrl keys of Cocoa) and the
    ones of the others elsewhere (ctrl). Copy, cut and paste use `document.setPasteBuffer()`/`getPasteBuffer()`
    and fire `copy`, `cut`, `paste` (`ClipboardEvent`, text only). Undo keeps the value and the selection before
    each group of edits (typing in a row, until a space).
  - Composition (`window._ontextedit`): the text being composed is in the value, underlined, between
    `compositionstart` and `compositionend`; SDL ends it (an empty text) before it sends what was typed.
  - `display.js` draws a field from a `Paragraph` of its value (`Display.fieldOf()`: the placeholder when it's
    empty, a bullet per code unit for a password, so that offsets are the ones of the value), scrolled to its
    caret, with the selection and a caret that blinks (one timer, only while a field has the focus). What
    depends on the lines (up, down, the ends of a line, the place of the mouse) is asked to this paragraph
    through `editing.hooks`. A click puts the caret, the second selects the word, the third the line.
  - `textFormats` (of nidium, not of the web) is what a rich text editor needs of a field: a list of
    `{start, end, bold, italic, underline, strike, color, background, size}` (offsets in the value, the later
    ones win over the ones before) that the paragraph of the field is built with, so the caret, the selection
    and the mouse follow. The field stays a plain one: editing doesn't know the formats, who sets them moves
    them when the value changes (in its `input` listener). `~/dev/nidium-demo/dom-form/rich.js` is such an
    editor (and `dom-showcase/text.js`): a number per code unit for its look, and what was replaced found from the caret.
  - Tests give keys as nidium does: `window.fireEvent("keydown", { keyCode, shiftKey, metaKey... })`,
    `window.fireEvent("keypress", { char })`, `window._ontextedit({ val, start })`. One that copies or pastes
    replaces `document.setPasteBuffer` and `getPasteBuffer` first: they are the clipboard of who runs it.
  - Not done: `<select>`, `contenteditable`, the selection of the text of the page, `type="number"` as more
    than text, scrollbars, drag and drop of text, spell checking.

## Bringing an element into view

`Display.bringIntoView(element, block, inline, margin)` scrolls the boxes that scroll around an element, then the window,
for it to be where `block` and `inline` say (`start`, `center`, `end`, `nearest`), from where the last layout put it
(`DisplayNode.getBounds()`: any element, drawn in a canvas of its own or in its parent's). `Element.scrollIntoView()`
asks for it at the next frame, and again for two frames while the element has no place (just added);
`showFocus()` brings the field that has the focus into view (`nearest`, 8 points around it) when it gets the focus or
its caret moves, and when the window changed size (the keyboard of a phone). 2026-12-18.
