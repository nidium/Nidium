# DOM (work in progress, December 2026)

What displays a document (boxes, scrolling, text, paint, `<canvas>`, media, focus, text fields) is in
[dom-display.md](dom-display.md).

Goal: run unmodified React 19 and Vue 3 (`react-dom`, the DOM runtime of Vue) on a standard DOM, which replaced the
elements of the framework of 2016 (where every node, text included, was a canvas). Plan: 1. tests and targets, 2. globals of
the window, 3. nodes, 4. events, 5. `querySelector` and markup, 6. styles (stylesheets, cascade, on the
flexbox of Yoga), 7. text and inline layout, 8. focus and text fields; then, not started and not to be started
without asking: geometry and observers, the other form controls (`<select>`, validation, submission). Steps 1 to
8 are done.
The framework of 2016 was removed on 2026-12-11: the DOM is what an NML file gets.
The DOM and CSS are **what React and Vue need, not the ones of a browser**: simple and fast come first, nothing
is added for compatibility with the pages of the web, and the web-platform-tests only catch regressions (their
count isn't a goal). Ask before adding what no target application uses.

- `localStorage` and `sessionStorage` (`dom/storage.js`, 2026-12-27; also without a document): a `Proxy` on a `Map`. The one that's kept is a
  `DB` in `private://localStorage`, an entry for each key, read whole when it's first used, then only written. LevelDB opens a
  database once: the first instance of an application has it, another one gets an empty storage and a warning. A reload closes it
  with the context (`tests/dom/run.sh reload` checks it). No quota and no `storage` event: the files of web-platform-tests about them aren't in the list.
- Standard applications to try by hand, both with the look of macOS (only CSS: `system-ui`, borders, shadows):
  `~/dev/nidium-demo/demos/dom-showcase` (pages in a sidebar: text fields and a rich text editor, form controls, a
  long document that scrolls and is zoomed, elements animated at each frame (dots on springs, a row of tiles
  that grow under the mouse on a glass, cards that go to their slots, two columns broken in lines again at
  each frame), thousands of elements, what a box paints and what it filters behind it (`backdrop-filter`, and a liquid glass: a `<canvas>` whose
  `backgroundEffect` is a shader that bends its `backdrop` on a round rim),
  `<canvas>` with a chart, bitmaps of several resolutions, WebGL and a shader, three.js on WebGPU (`three.js`: the package is in its `node_modules`, `npm install` there), a `<video>` with
  controls made of elements, drawn by canvases, and an `<audio>`; `app.js` has what the pages share, a slider, a switch and a segmented control made of elements; `showcase.css` has the styles: variables for the colors (the accent is chosen in the sidebar), nesting, `color-mix()`, `:has()`, and a title bar that is a glass over what scrolls, which is why it comes after the pages in the document; the window has no title bar (`<titlebar>hidden</titlebar>`), the sidebar and that bar move it)
  and `~/dev/nidium-demo/demos/dom-form` (one window: the rich text editor and a form).
- `tests/dom` measures it (see its README): a subset of web-platform-tests with its own harness (`run.sh wpt`,
  compared to `wpt.expected`: a file that passes fewer tests fails the run, `--update` records progress), a todo
  application driven through 8 stages, written three times (`react-todo`: React with JSX and TypeScript, built by
  Vite; `vue-sfc`: single file components of Vue in TypeScript, built by Vite; `vue-todo`: Vue from npm without a
  build), and a three.js scene drawn with WebGPU (`run.sh targets`: the types of the Vite ones are checked and
  they are built first), a benchmark with the numbers of Chrome (`run.sh bench`).
  `setup.sh` fetches the tests and the npm packages (not in the repository; Vite, TypeScript and vue-tsc too).
- The code is in `src/Embed/dom` (ES modules). `dom/standard.js` replaces `document` by a `Document` (`install()`,
  before the scripts of `<assets>`), fills its `<body>` with the `<layout>` (`ready()`), then fires its events
  once the module scripts ran (`loaded()`). The functions of the document of nidium (`loadFont()`,
  `getFrameStats()`...) are copied on it.
- `dom/tree.js` has the nodes (`Node`, `Text`, `Element`, attributes, lists, what changes the tree), `dom/html.js`
  the classes of the HTML elements (reflected attributes, state of the form controls, `<template>`),
  `dom/document.js` `Document` and `DOMImplementation`, `dom/style.js` `CSSStyleDeclaration` (`element.style`,
  kept in the `style` attribute). The state of a node is behind symbols exported by `tree.js` (`symbols`), and the
  functions the other files need are in its `internals`. Children are a linked list; `childNodes`, `children` and
  the `getElementsBy...` lists are proxies filled when they are read, again once a version counter changed.
  Attributes are plain records (`{ns, prefix, local, name, value, owner, node}`), their `Attr` node only exists
  once a script asks for it. A class reacts to its attributes and to the tree by overriding `s_AttrChanged`,
  `s_Removed`, `s_ChildrenChanged`, `s_Cloned`; what displays the document registers an observer
  on it (`s_Observer`: `inserted`, `removed`, `text`, `attribute`, `control`).
  A node is only created by the DOM (`construct()`, `createText()`...): the constructors throw otherwise.
- `src/Embed/dom/events.js` has `Event`, `EventTarget` and the dispatch: the path of an event is built by calling
  the `s_GetParent` method of each target, that nodes override. Every class of the web is finished with
  `finishInterface()` (enumerable members, `Symbol.toStringTag`). `dom/uievents.js` has the other event classes
  (`MouseEvent`, `KeyboardEvent`...), which only hold what their constructor is given. What a click does (a
  checkbox, a submit button, a label) is the `s_Activation` method of the element, with `s_PreActivation` and
  `s_CanceledActivation` for what changes before the listeners run; only a `MouseEvent` does it.
- `dom/selectors.js` : `querySelector()`, `matches()` and `closest()` (`dom/markup.js`) are asked to the native node of
  the element, which answers with Stylo (`selectors.hooks.nodeOf`, `Display.asked()`). Every tree has native nodes, and not only the
  document: whatever is put in an element is told to `display.js` (`inserted()`), displayed or not. What was cloned or
  parsed and never changed gets them when it's asked about, from its root down. A fragment or another document gets a node
  that isn't an element (`tree.createHolder()`, `set_holder()` in the host) the first time it's asked about, and is told from then on. Before
  an answer, `settle()` tells what waits for the next frame (the `style` attributes, the states). The states of HTML
  (`:checked`, `:disabled`...) are worked out by `state()`, for the styles and the queries alike.
  Until 2026-12-23 a second engine in JS answered (1,650 lines): 150,000 random queries gave the same with both. Measured then on 600
  elements, JS / Stylo, in us: `.sel` 4.2 / 2.4 (38 / 3.2 without JIT), `.row > a` 5.4 / 6.8 (64 / 11), `matches()` 0.02 / 0.07
  (0.30 / 0.24). What Stylo doesn't have: `:dir()`, `::-webkit-` pseudo-elements nobody knows (an error, as in a
  sheet), `:nth-child()` with an offset near -2^31; an id with half of a surrogate pair is read as U+FFFD.
- Other frameworks (tried 2026-12-24 with a counter, a list and a conditional block, built by Vite; not in the tests): Preact as it
  is; Solid needs the closing tags and the quotes its compiler leaves out of the templates (`omitNestedClosingTags`,
  `omitLastClosingTag`, `omitQuotes` to `false`), Svelte 5 `compilerOptions.fragments: "tree"`: the markup is XML.
- There is no HTML parser, on purpose. `innerHTML`, `outerHTML` and `insertAdjacentHTML()` (`dom/markup.js`)
  read markup with the XML parser of nidium (`NML.parse()`, rapidxml, also what reads the `<layout>` of an
  application): it must be well formed (`<br/>`, quoted attributes with a value, `&amp;` `&lt;` `&gt;` `&quot;`
  `&apos;` `&#...;` only), a `SyntaxError` is thrown otherwise, and text made of spaces only between two tags
  is dropped. React and Vue create their nodes one by one: markup is for `v-html` and `dangerouslySetInnerHTML`.
  The compiler of Vue writes the static parts of a template as HTML strings (`<br>`, `<input disabled>`) given
  to `innerHTML`: build Vue applications with `compilerOptions: { hoistStatic: false }`. What is written
  (`innerHTML` read) is XML too. The `dom-web-spec` branch has what was removed in December 2026: the HTML
  parser of the specification, an XML parser in JS, `DOMParser` and `XMLSerializer`.
- Styles: nothing in JS parses CSS (`css.js`, the parser and the rule objects of the CSSOM, and
  `cssvalues.js`, the tables of properties, the colors and `calc()`, were removed on 2026-12-18: 3,500 lines).
  A sheet is its text. `dom/stylesheets.js` is what belongs to HTML: the default stylesheet, the sheets of
  `<style>` and `<link>` (`CSSStyleSheet`: `disabled`, `media`, `ownerNode`, `href`, `replaceSync()` for the
  ones a script makes; no `cssRules` nor `insertRule()`, on purpose), `document.styleSheets` and
  `adoptedStyleSheets`, `getComputedStyle()`, `matchMedia()` and `CSS.supports()`, which ask the display
  tree (`setDisplay()`). The lists of `matchMedia()` are checked again at each size of the window, the first
  layout included (2026-12-19): a list made by a script before it answered for the size of the NML, and a phone
  (or a window resized at its start) has another one, with no `change` until then. Its `DocumentStyles` is the observer of a document: it tells who displays it (its
  listener, the `Display`) what the document is told, and that the sheets changed. Each sheet has a version
  (`changed()`: its text, its media, `disabled`); `Display.sync()` keeps the ones the tree has that are still
  there in the same order (`givenSheets`: sheet, version, number), removes the others and adds the new ones
  where they are (`before`), with the file reader of `standard.js` as their importer (`hooks.read`: only the
  files of the application). `element.style` keeps declarations as written; a property that isn't declared
  under its name (`style.marginTop` after `margin: 1px`) is asked to `DisplayTree.declared()`, and so is the
  `font` of a 2D context (`fontOf()` in `html.js`). What `display.js` draws with text (a field, the
  label of a button) has the style nidium made for it (`node.getText()`).
  The states (`:hover`, `:active`, `:focus`, `:focus-visible`, `:checked`, `:disabled`...) are told to the
  nodes by `display.js` (`states()`, `setState()`; the ones of a control aren't asked again for an attribute none depends on, `stateless`): whatever makes an element focused, hovered or checked
  without telling it is a wrong style.
  What a change costs, in a document of 15,000 elements (2026-12-18): the `style` attribute or a class of
  the element 0.4 to 0.5 ms; a sheet added, removed, disabled or changed 2 to 2.5 ms (as Chrome); a row added
  before 5,000 others when a rule uses `+`, `~` or `:nth-child()` 7 ms (every sibling after it is styled again,
  as Firefox does: `children_changed()`); a class an ancestor selector reads 8 ms. `docs/guide/dom/performance.md` has the table.
  An element that gets or loses what the list of a `:nth-child(2 of .a)` is about has its siblings styled again
  (`nth_changed()`, 2026-12-28): Stylo marks the parent (`HAS_SLOW_SELECTOR_NTH_OF`) and leaves that to its host.
  Not there: pseudo-elements are only computed (`getComputedStyle(e, "::before")`), `@container`,
  animations are read and not applied (transitions are: `notes/stylo.md`), and a declaration is kept as written (`el.style.margin`
  isn't normalized).
- What Vite and the routers ask of the window and of `<link>`, found with a Vue application that uses Pinia and
  Vue Router (`~/dev/nidium-demo/demos/onde-vue`): `history` only keeps a state (`dom/window.js`: no pages, which is
  enough for `createMemoryHistory()`); `link.relList.supports()` answers ("stylesheet" only) instead of throwing;
  `link.href` is resolved; and a stylesheet `<link>` fires `load` (or `error`) once it's read, which the code of
  Vite waits for before a dynamic `import()` of a part that has styles.
- In a standard application the global object becomes a `Window` (`dom/window.js`: its prototype is replaced, it's
  the last target of the events of the document) and the events of nidium's window are fired again as DOM events:
  `ready` (also named `load`), keys on `document.activeElement`. An exception nobody caught is first given to the `_onuncaught(error, promise, file, line, column)` function of the
  global object (`JSUtils::ReportPendingException()`), which fires `error` or `unhandledrejection` on the
  window: it's only written on the console if no listener cancels the event.
- Natives for every context (`JSGlobal.cpp`, `JSWeb.cpp`): `queueMicrotask`, `structuredClone`, `atob`/`btoa`,
  `performance`, `self`, `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder` (UTF-8 only). The classes of
  `JSWeb.cpp` are JS over a few natives (`JSWebScript.h`), also registered in the threads; `crypto` the same way
  (`JSCrypto.cpp`, `notes/crypto.md`).
  `JSGlobal::ThrowDOMException()` throws a `DOMException` when the class exists (frontend), a `TypeError` otherwise.
- npm packages: `import` reads `package.json` (`exports`, `module`, `main`) and looks in the `node_modules` of the
  parent directories; ES modules only (React, which is CommonJS, goes through Vite). `process.env.NODE_ENV` is
  `"development"` unless set.
- `requestAnimationFrame()` callbacks run in the order they were registered and get a time on the clock of
  `performance.now()`, which never goes back (`Context::callFrame()`): the display tells when its frame will be
  shown, a frame that isn't one of the display is told now, and a tick that waited goes on with the time it
  had (an edge of the window dragged for ten seconds was a time ten seconds in the past, and what adds up the
  time between frames stopped for as long: found with the turntable of Onde, which is drawn 60 times a second
  at most).

Found by a review and fixed (2026-12-22), to keep true:

- Several nodes inserted at once are told to the display from the last one to the first (`tree.insert()`): each goes
  before the next one, which has to be there already.
- `style.js`: a shorthand that is set replaces its longhands (`longhandsOf()`: the ones Stylo says), and one set again goes after what would win
  over it. A longhand removed from a shorthand (`margin: 5px`, then `marginTop = ""`) stays.
- A disabled control gets no press nor click of the mouse (`Display.muted()`), but `dispatchEvent()` of a click still
  checks a disabled checkbox, as in browsers (a web-platform-test says so).
- An element under the mouse that is removed gives `hover` to its parent (`Display.unhover()`): the parent hears `mouseout`,
  which `onMouseLeave` of React is made of.
- The option a `<select>` shows is remembered until a choice, an attribute of an option or the tree changes (`choices`):
  what writes `s_Selected` or `s_None` increments it.
- What outlives an element must let go of it: a listener with a `signal` is taken off it when it's removed, a
  `matchMedia()` list without listener isn't kept, the picture of an `<svg>` is dropped when it has another one.
