# DOM: display, scrolling, text, paint, canvas, media, focus, text fields

The rest of the DOM (nodes, events, selectors, markup, styles, the window) is in [dom.md](dom.md).

- Display: nidium displays a document, `dom/display.js` is what belongs to HTML. Each node of the document
  has a node of a `DisplayTree` (`Display.nodeOf()`), which is told what the document is told (`inserted()`,
  `removed()`, `text()`, `attribute()`, `state()`: the `DocumentStyles` of the document relays). The tree
  computes the styles, makes the boxes and the texts, lays them out and paints them without any script.
  What is left in JS: the sheets given to the tree, the events of the mouse, what an element says of its
  box (`scrollTop`, `clientWidth`, `getComputedStyle()`), and what nidium doesn't draw yet, on a canvas
  given to the node as its box (`createBox()`, `node.setCanvas()`): a field, a `<canvas>`, a
  control, a `<video>`. Changes are applied once per frame:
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
  laid out, `position: fixed` is `absolute`, no `z-index`. Transforms: "Transforms" in `notes/graphics.md`.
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
- Where an element is (`src/Embed/dom/geometry.js`, 2026-12-24): `getBoundingClientRect()` is `DisplayNode.getBounds(true)` (the window, with the
  scrolls, the bounce and the transforms), `offsetLeft/Top/Width/Height` are `getOffset()` (the layout alone). Both start with `placeNow()`: the
  document is styled and laid out if something changed, every time, where `scrollHeight` stops after 8 layouts in a frame (`layOut()`): a place that is
  wrong is worse than a slow loop. `clientWidth` and `clientHeight` are the same since 2026-12-31 (`sizeNow()`; before, the last layout: 0 in the `onMounted()` of Vue). Floating UI gives the coordinates it gives in
  Chrome (flip, shift, in a positioned box, in one that scrolls, in a scaled one), the `layout` of Motion and the moves of
  `<TransitionGroup>` as well. A read is 1 to 2 us (Chrome: 0.2 to 0.4), a change and a read with 1,000 rows 0.4 ms (0.1).
- `font-variant-ligatures` and `font-feature-settings` (2026-12-31, for nIRC: Fixedsys draws `=>` as an arrow) are features given to HarfBuzz through the
  `TextStyle` of Skia (`Features()` in `ComputedDisplayStyle.cpp`), one value for each: the settings win over the ligatures. The rest of `font-variant` does nothing.
- The size of a control (`giveSize()`, `setIntrinsicSize()`, 2026-12-31) is what Yoga measures (`CanvasHandler::setNaturalSize()`) for the sides
  its style leaves out, in a flex container and out of the flow: written in the style of its Yoga node, as it was and still is in a block, nothing
  stretched it. Compared with Chrome in 324 cases (container, `align-self`, sizes, margins). A read of a place or a size gives the controls their size first (`tellSizes()`): one that was
  just added had none until the next frame.
- What keeps its proportions (`<img>`, `<video>`, `<canvas>`, `<svg>`; 2027-01-02) is measured everywhere, blocks and texts included: `setNaturalSize()` with a
  ratio, and `patch/yoga_proportions.patch` for the rest (`notes/dependencies.md`). Before, its two sizes were written in its style: `max-width: 100%`
  made it narrower without making it lower. The `width=""` and `height=""` of an `<img>`, a `<video>` and an `<svg>` are presentational hints of the host of
  Stylo (`size_of_attributes()`), so sizes of its style that any rule wins over, and an icon that has them isn't stretched; the ones of a `<canvas>` are its
  natural size. `intrinsicSize()` only says the natural one, and the ratio of the attributes until an image is loaded. Compared with Chrome in 144 cases:
  what differs is rounded to a pixel, or is in the roadmap (a height in percents in a text, the least a text with an image can be).
- Scrolling is the display tree's (`Graphics/DisplayScroll.cpp`, 2026-12-22, see "What a box scrolls" in [graphics.md](graphics.md)):
  positions, limits, bars, `scrollTop`, `scrollHeight`, `clientWidth`... (the DOM reads the node), `scrollIntoView()`. The wheel and
  the trackpad are native (see "Scrolling" in [applications.md](applications.md)); the `mousewheel` event of the canvases is the
  `wheel` of the DOM. What `display.js` does: it fires `scroll` once per frame for the nodes `takeScrolled()` gives (`scrollPass()`: on the
  element, on the document for the window), and gives the mouse to the bars before anything else (what is under it is only looked for when it's on the lane of one: `laneAt()`; `tree.scrollBarEvent()` in
  `Display.mouse()`): the document gets none of what is done to a bar (no focus, no click), only the hover. A thumb that is dragged
  goes on when the mouse is out of the window: SDL keeps the mouse for the window while a button is down, and
  the moves and the release that are over no canvas go to the one that was pressed
  (`Context::triggerEvents()`; before 2026-12-18 they were dropped, and
  the release never came). It's the same for a selection and for what follows `pointermove` on the document. The
  window tells when the mouse leaves it (`_onmouseleave`, `Display.leave()`): nothing is hovered anymore. The sizes are the ones of
  the last layout (nothing forces one). The wheel over a `<textarea>` that has more text than it shows is for this text
  (`node.keepsWheel`, set by `paintField()`: nothing around it scrolls). A box with `position: fixed` in CSS is given as `absolute`.
  Not done: `window.scrollY` and `scrollTo()`,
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
  - `order` (2026-12-28): `syncChildren()` sorts the items of a flex container, so its canvases are in this order and the layout, what is
    over what and the mouse follow. The one of Yoga isn't used: it only lays out. The children of a `display: contents` item aren't sorted
    (their canvases are in the one of this item).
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
  - The text properties that are applied: `font-family` (the whole list; `@font-face`: "The fonts of the application" in [skia.md](skia.md)), `font-size`, `font-weight`,
    `font-style`, `color`, `line-height`, `letter-spacing`, `word-spacing`, `text-align` (`justify` too),
    `direction`, `white-space`, `text-transform`, `text-decoration-*` (but the thickness), `text-shadow`,
    `vertical-align` (`sub`, `super` and lengths on spans; `middle`, `top`, `bottom` on atoms),
    `text-overflow: ellipsis` (with `white-space: nowrap` and a hidden overflow), `line-clamp`, `overflow-wrap` and
    `word-break` (`break-all`, `break-word`).
    `<br>` is a line feed. Not done: `text-indent`, `hyphens`, tabs, floats, `::first-line`.
  - Text goes out of its box (2026-12-24): a long word, a line that isn't broken, letters higher than their line, a
    shadow. After each layout the canvas asks its paragraph how far (`CanvasHandler::placeText()`,
    `Paragraph::spill()`) and takes it as its `coating`, the same on the four sides; what goes out on the right and under
    also counts in what there is to scroll. How high the letters are comes from the metrics of the font, not from the glyphs
    (`Paragraph::Around()`). With a `line-height` of `normal` the ascent, the
    descent and the gap of the font are each rounded to a whole number, as in a browser (`patch/skia_line_height.patch`, 2026-12-26: Skia
    rounded their sum, 16 points instead of 17 for `system-ui` at 14px, which cut the end of a "g"). Compared with Chrome 11 fonts
    at 16 sizes: the same heights, but for Helvetica (browsers have 15% more on macOS for it, Times and Courier) and for a line with
    characters of another font (emoji, Chinese in a Latin font): it's as high as that font here, and not in Chrome. What is rounded down can
    be out of the line (at 16px the top of an "Å"), so such a text always has a point around it. Measured with 9,000 texts: at most 4%
    of the processor time of a frame, no texture. A box that hides its overflow clips its text at its borders (`BoxContext::paint()`),
    that point included, as a browser does.
  - The automatic minimum sizes of CSS are the ones of Yoga (`LayoutConfig()`): it asks each item that is flexed, or that says its basis,
    how small its content can be. A text answers without being laid out again (`MeasureLeast()` in `CanvasHandler.cpp`: its longest word, or
    its longest line if it isn't broken), an image, a `<canvas>` or a field gives its own size (`DisplayTree::layout()`), what hides its overflow
    says 0. So a text is laid out at widths that aren't the one of its box: who reads its lines goes through `TextInBox()`.
- Who paints: nidium (a `BoxContext` with the `BoxStyle` of the `DisplayStyle`, made by `ComputedDisplayStyle.cpp`),
  for every box and every run. An `<img>` gives its image to the node (`Display.showImage()`), and an `<svg>` the
  image made of its markup (`showVector()`, once per frame whatever changed in it; the image before stays until the
  new one is there; the sheet says `object-fit: contain` for it). `Display.paint()` is for the boxes of `display.js`
  (the fields, the controls, a `<video>`): it asks the node to paint what its style says (`node.paintBox(context)`),
  then what it shows (`node.paintContent(context, image)` puts the picture of a `<video>`). The room around the canvas
  and what is behind it are given by the tree (`CanvasHandler::wearBox()`), and `node.insets` are the borders and the
  paddings as they were laid out. Until 2026-12-23 `dom/paint.js` painted these boxes, with its own parsers.
- In this order: the shadows around the box, its color, the layers of `background-image` (the last one first), the
  shadows inside it, its borders, its outline.
  - A layer is a tile (a `linear-gradient()`, a `radial-gradient()`, a `url()`) with its `background-size`
    (`cover`, `contain`, lengths, `auto`), `background-position`, `background-repeat` (repeated or not, on each
    axis), `background-origin` and `background-clip`, clipped to the round corners of the box.
  - A gradient that repeats (2026-12-28) is the same shader with `kRepeat`, on a line made to go from its first color to its last one
    (`BoxLayer::shader()`); circles are a conical gradient whose first one can be out of the center. Without a length: its last color.
  - `conic-gradient()` (2027-01-02): a sweep of Skia turned by 90 degrees less than its `from`; its angles are lengths on a line of 360. Colors out of
    the line (`red -50%, blue 150%`): what is before its start is cut at a color between the two around it, and the line is made longer for what is
    after its end (a circle shows more than its line, when it ends at the closest side).
  - Pictures: the tree gives each URL of a `background-image` it had in no style once (`tree.takePictures()`, asked
    by `Display.place()`), `display.js` loads it (`images.js`) and gives it (`tree.setPicture()`), and the
    boxes that have it are painted again. The styles with the same URL share one `BoxPicture`, forgotten with the
    last of them.
  - The background of the root element, or of the body, is the one of the window: its color and its layers
    are drawn by the viewport, at the size of the window (`Display.updateBackground()`, `node.paintBackground()`).
  - `box-shadow`: any number of them, with spread, blur and `inset`. `ctx.boxShadow()` (native) draws one as
    CSS has it: around the box only (nothing under it, a transparent box stays so) or inside it only. The
    canvas of the box has a `coating` as wide as what its shadows and its outline need (`BoxStyle::reach()`).
  - Borders that are the same on the four sides are one stroke. The others are drawn by `ctx.boxBorders()`
    (native): what is between the round shape of the box and the one of what is inside, each side with its
    color up to the diagonals of its corners (so borders of a box without size draw a triangle). Styles other
    than `dashed` and `dotted` are drawn as `solid`.
  - `dashed`, `dotted` (2027-01-02, `DrawBrokenBorders()`, `BreakStroke()`): as Chrome, dashes of 2 and 1 widths (3 and 2 when the line has less than 3
    pixels of the screen), dots a width apart, and the space between them is adjusted for a side to end as it starts. Sides that are the same with round corners
    are one stroke that closes; otherwise each side is a stroke, clipped to its part up to the diagonals.
  - A radius per corner (2027-01-02): `BoxCorners` (`BoxLength.h`), lengths across and along, whose percentages are of the width and of the height; whatever
    draws or clips takes the `SkRRect` of `of()`, `Inside()` the borders or `Around()` a shadow. A glass has the four in the uniform `corners`, the
    shader takes the one of its quadrant.
  - Images (`dom/images.js`): each URL is loaded once with the `Image` of nidium and shared by what uses it,
    which is what keeps it (the cache has a `WeakRef`, and the last 100 asked, for what leaves a page and comes back);
    a box that waits for one is painted again when it comes. `<img>` is a leaf box that has the size of its
    image, or the one its attributes or its style give (see "What keeps its proportions"), drawn where `object-fit` and `object-position` put it. It has
    `naturalWidth`, `naturalHeight`, `complete`, `currentSrc`, `decode()`, and fires `load` or `error`.
    `width` and `height` are the attributes, and the size of the image without them (not the one of its box).
    `new Image(width, height)` makes an `<img>`, as in HTML (`standard.js`): the `Image` class of nidium, which
    `images.js` loads the pictures with, isn't a global of a standard application.
  - Not done: `background-attachment`, `border-image`,
    `srcset`/`<picture>`, `loading="lazy"`, `filter`, `mask`, `clip-path`.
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
  - The rounded corners of the element cut its surface, as they do an `<img>` (2026-12-28): `addSurface()` marks the canvas
    (`CanvasHandler::setInBox()`), `innerShape()` is the shape inside the borders, and what draws it clips to it (`Context::frame()`, the
    textures of what moves, `drawTo()`). A box that paints nothing has no `BoxStyle`: the radius comes from
    `DisplayStyle::content`, by `setCorners()`.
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
    them when the value changes (in its `input` listener). `~/dev/nidium-demo/demos/dom-form/rich.js` is such an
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
