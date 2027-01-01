# DOM tests

What tells how far the DOM of nidium (`src/Embed`) is from what the frameworks of the web expect. Three things:

- **web-platform-tests**: the tests the browsers share (https://github.com/web-platform-tests/wpt), for the parts
  nidium implements. `wpt.expected` lists the files that are run, with the number of tests each one passes today.
- **targets**: the same todo application written three times, driven through the DOM by `apps/drive.js` in 8
  stages (load, render, attributes, click, list, input, keys, unmount). "keys" is the user typing: the focus, then
  what nidium gets from the keyboard.
  - `apps/react-todo`: React with JSX and TypeScript (`src/main.tsx`, a stylesheet it imports), built by Vite with
    `@nidium/vite-plugin` (`tools/`): React from npm is CommonJS, which nidium doesn't read.
  - `apps/vue-sfc`: Vue with single file components in TypeScript (`<script setup lang="ts">`, `<style scoped>`,
    a static part the compiler would give to `innerHTML`), built by Vite too.
  - `apps/vue-todo`: Vue from npm as published (ES modules), with render functions, and no build.

  `run.sh targets` checks the types of the two Vite applications (`tsc`, or `vue-tsc` when there are `.vue`
  files), builds them (`vite build`, into their `dist/`) and runs `dist/index.nml`: a build that fails is a target
  that fails.

  `apps/three-scene` is three.js with its WebGPU renderer in a `<canvas>`: 9 stages (load, backend, render, pixels,
  lights, texture, pictures, animation, resize) that read what the window shows. "backend" checks that three.js
  really draws with WebGPU: it tries WebGL 2 without saying so when something is missing. In a build
  without WebGPU (Linux) it checks WebGL 2 instead, and it's skipped when there is neither.
- **bench** (`apps/rows`): rows created, updated, swapped and removed with the DOM API alone. `index.html` runs the
  same file in a browser, to compare.

```sh
tests/dom/setup.sh                 # once : fetches web-platform-tests (wpt/) and the npm packages (apps/node_modules/:
                                   # React, Vue, three.js, and vite, typescript, vue-tsc to build the targets)
tests/dom/run.sh                   # web-platform-tests, then the targets
tests/dom/run.sh wpt --filter dom/events --verbose      # some files, with the tests that fail
tests/dom/run.sh wpt --update      # writes the new counts in wpt.expected
tests/dom/run.sh targets
tests/dom/run.sh display           # what is displayed : pixels, geometry of the boxes, mouse events
tests/dom/run.sh interact          # what somebody who uses a document does, through what an application can
                                   # ask
tests/dom/run.sh styles            # random documents, selectors and changes : the styles of every element have to be the ones
                                   # of the rules it matches() (SEED=<number> and ROUNDS=<number> for other ones)
tests/dom/run.sh changes           # random changes of a page of thousands of elements : the frames that only go through what changed show
                                   # what the ones that go through all of it do, twice 250 steps
tests/dom/run.sh reload            # an application loaded again (Cmd+R) once it's displayed, then while it loads : same picture
tests/dom/run.sh dev               # the dev server of Vite : an application (dev/app) is changed while nidium runs it
tests/dom/run.sh bench
```

`run.sh` fails when a file passes less tests than `wpt.expected` says (a line starting with `-`), or when a target
passes less stages than the number written in `run.sh`. After making the DOM better: check that nothing went down,
then `--update` and commit `wpt.expected` with the change.

A check of `display.js` that names a font of macOS measures something else everywhere else: `Menlo` is unknown on
Linux, where an unknown family falls back to the default sans (`20px Menlo` and `20px NoSuchFontAtAll` both give
`m` 20 wide at 20px, against 12 for `20px monospace`), so its 0.6em advances were macOS's own. A generic family and
the advances of a monospace (`m` as wide as `i`) say the same thing on any platform (2026-12-29).

The card of `display.js` was the one box whose height came from a line of a system font: its plain line is 18 on
macOS and 19 on Debian, so the card was 65 there and 66 here (DejaVu Sans has the same ascent and descent in regular
and in bold, which is why the line holding `<b>bold</b>` was 19 on both). It is written in one of the fonts of
`display/fonts` now, boxes reaching 0.8em over the baseline and 0.2em under it (`make.py`), so a 16px line is
exactly 16px wherever it runs and the card is 44 with one line and 60 with two, on every platform (2026-12-29).
Nothing else in the suite is given a font: what the rest measures is still the one of the system.

`run.sh` hides the window (`NIDIUM_HIDDEN_WINDOW`, [tests.md](../../notes/tests.md)). The suites set the position of
the mouse themselves and read what the hover, the cursor and the scroll bars do with it, so a real pointer over the
window is a second mouse nobody accounts for: it holds a hover target, keeps a scroll bar shown, changes the cursor
and keeps waking frames. `display` on a Debian desktop, 14 runs each way (2026-12-29): 5 of 14 reached its expected
725 of 726 with the window shown, 13 of 14 with it hidden, and the 42 checks that failed across the first set were
every one of them about the mouse ("which is over the box", "its thumb is dragged", "a cursor that changes under
the mouse", "a document at rest runs no frame", "events"...), none of which failed once in the second.

Left after that, in 2 of 38 runs: "with an object", and once the three checks of the animations around it ("a value
that is set takes it back", "and only takes what it sets", "a transform out of view runs no frame"). The suite
reaches 726 of 726 on Debian since (2026-12-29).

"with an object" animates an object and a style in one block and compares them. They are never consistent while it
runs: the object is written and the style is resolved at different points of the frame, so the two are a tick apart,
and which leads depends on where the frame is sampled. Measured on the same 100 ms animation, 100 px wide, frames of
8 ms (2026-12-29): from `requestAnimationFrame` the style trails the object by exactly one tick (`left` at each frame
is the `5 + x * 10` of the frame before), while from the `setTimeout` the check uses it leads by 2 to 24 px, `left`
landing in 60-64 across runs where `x` ranges over 3.1 to 5.6. A margin of 20 px is two and a half ticks of that
animation, so the skew plus one long frame cleared it; the check takes the default of `near` now, 40, which a real
decoupling (around 60 px) still fails. 24 runs after it, all at 725 of 726.

The other three were seen once each and never again, in 48 runs. The two that failed together need an animation of
400 ms to still be playing, and what came between its start and them was a wait of 150 ms, an animation of 60 ms and
a wait of 20 ms: a timer runs late and a frame can be lost, so enough of them ended it first. Nothing waits for it
now, it is put where it has to be (`pause()`, `currentTime`, `play()`, which the checks around it already used), and
there is no deadline left to miss. That the deadline is what failed them is a reading of the sequence; it was never
reproduced.

"a transform out of view runs no frame" is a threshold rather than a deadline: `quiet()` asks for fewer than 6
frames in 250 ms, and anything else still drawing, an animation left over from the block before included, puts it
over. Why it went over once isn't known, and a `true` said nothing about how far: it gives the count it saw now, so
the next failure says whether it was 7 frames or 70.

`display/index.nml` is a window of 400 by 660, and `pixel(x, y)` in `display.js` reads it: a sample has to be inside
it, whatever the box it is about. One at 403 was read as the pixel 400 to its left on the row below, which happened
to be blue where the display has two pixels per point and the seam between a green button and a blue one where it
has one, so the check passed on macOS and failed on Linux (2026-12-29). `pixel()` answers "is outside the window"
now instead of reading another row.

## How the files of web-platform-tests are run

One after the other in the same application (`wpt.nml`), not one document each as a browser does:

- `wpt-harness.js` is the API of `testharness.js` written again without any use of the document, so that it runs
  whatever the state of the DOM. `selftest/harness.any.js` checks what it reports (5 tests of 10 pass).
- `wpt-run.js` reads a file: a `.any.js`/`.window.js` with its `// META: script=` lines, or a document, from which it
  takes the scripts in order. What is left of the document is given to `document.body.innerHTML` before the
  scripts run, when it can be read as XML (see the numbers below).
- The scripts of a file are the body of one function: what they declare isn't shared with the next file, but
  `var` and functions at the top level aren't properties of `window`. The properties a file adds to the window
  (a variable it didn't declare) are removed after it, and the classes it changed are put back as they were.
- A file gets 4 seconds (12 with `timeout=long`), a test 2 to 3.
- `wpt-list.sh` prints the list (with `0/0` for each file: keep the counts of `wpt.expected` for the ones it
  already has). A line `skip <file>` isn't run: files that need what can't be given here (testdriver, workers,
  frames, other windows, `document.write()`). The tests of other APIs that share a directory with the ones run
  aren't listed (streams of HTML, the sanitizer, trusted types), nor the pages of the CSS directories that are
  compared with a picture. `wpt.skip` lists files that only wait until their time is over (4 seconds each, the
  run took 380 seconds with them and takes 112 without): take one out when what it waits for exists.

## Numbers

| | 2026-12-10, before the new DOM | step 2: globals of the window | step 3: nodes | step 4: events | step 5: selectors | step 5: HTML parser | step 6: styles | markup read as XML | step 8: focus and text fields |
|---|---|---|---|---|---|---|---|---|---|
| web-platform-tests | 43 of 4830 tests, in 481 files | 9462 of 22084 | 12096 of 23787 | 12246 of 23787 | 16006 of 28255 | 22404 of 34665, in 557 files | 29736 of 43243, in 1177 files | 21610 of 35613, in 1102 files | 21623 of 35617 |
| react-todo | 0/7: `require("react")` doesn't look in `node_modules` | 1/7: the container isn't a DOM element | 1/7: renders; the driver needs `querySelector` | same | 7/7 | 7/7 | 7/7 | 7/7 | 8/8: a stage types in the field with the keyboard |
| vue-todo | 0/7: `process.env` is undefined | 0/7: stops creating a `<template>` | 1/7: renders; the driver needs `querySelector` | same | 7/7 | 7/7 | 7/7 | 7/7 | 8/8: a stage types in the field with the keyboard |
| bench, create 1000 rows | 8 ms of script, 22 ms until the frame (Chrome 1.1 and 16 ms) | | | | | | | | |
| bench, create 10000 rows | 94 ms and 216 ms (Chrome 10 and 78 ms) | | | | | | | | |

On 2026-12-17, at 60 Hz, the bench gives 2.3 and 24 ms for 1000 rows (Chrome 159: 1.4 and 26 ms), 21 and 156 ms for
10000 (Chrome: 10 and 95 ms): most likely the compiled code
of the DOM, which is kept from one collection to the next since 307b0e6a.

The tests are there to catch regressions, not as a goal: the DOM is what React and Vue need, not the one of a
browser. The numbers went down on purpose when the HTML parser was removed (the `dom-web-spec` branch keeps it,
with the XML parser, `DOMParser` and `XMLSerializer`): markup is read by the XML parser of nidium, and the files
of web-platform-tests are HTML. The runner rewrites what is simple to write as XML (attributes without quotes or
value, `<br>`...) and gives it to `document.body.innerHTML`; a file whose markup still isn't XML runs with an
empty body. Before the removal 29736 tests of 43243 passed, in 1177 files.

Some tests read their data with `fetch()`, which nidium doesn't have: the harness defines one for these runs, that
only reads the files of the checkout.
