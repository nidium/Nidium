# DOM tests

What tells how far the DOM of nidium (`src/Embed`) is from what the frameworks of the web expect. Three things:

- **web-platform-tests**: the tests the browsers share (https://github.com/web-platform-tests/wpt), for the parts
  nidium implements. `wpt.expected` lists the files that are run, with the number of tests each one passes today.
- **targets** (`apps/react-todo`, `apps/vue-todo`): the same todo application written with React and with Vue, as
  published on npm, driven through the DOM by `apps/drive.js` in 7 stages (load, render, attributes, click, list,
  input, unmount).
- **bench** (`apps/rows`): rows created, updated, swapped and removed with the DOM API alone. `index.html` runs the
  same file in a browser, to compare.

```sh
tests/dom/setup.sh                 # once : fetches web-platform-tests (wpt/) and the frameworks (apps/node_modules/)
tests/dom/run.sh                   # web-platform-tests, then the targets
tests/dom/run.sh wpt --filter dom/events --verbose      # some files, with the tests that fail
tests/dom/run.sh wpt --update      # writes the new counts in wpt.expected
tests/dom/run.sh targets
tests/dom/run.sh bench
```

`run.sh` fails when a file passes less tests than `wpt.expected` says (a line starting with `-`), or when a target
passes less stages than the number written in `run.sh`. After making the DOM better: check that nothing went down,
then `--update` and commit `wpt.expected` with the change.

## How the files of web-platform-tests are run

One after the other in the same application (`wpt.nml`), not one document each as a browser does:

- `wpt-harness.js` is the API of `testharness.js` written again without any use of the document, so that it runs
  whatever the state of the DOM. `selftest/harness.any.js` checks what it reports (5 tests of 10 pass).
- `wpt-run.js` reads a file: a `.any.js`/`.window.js` with its `// META: script=` lines, or a document, from which it
  takes the scripts in order. What is left of the document is given to `document.body.innerHTML` before the scripts
  run (all of it at once: a script doesn't see the document half parsed).
- The scripts of a file are the body of one function: what they declare isn't shared with the next file, but
  `var` and functions at the top level aren't properties of `window`.
- A file gets 4 seconds (12 with `timeout=long`), a test 2 to 3.
- `wpt-list.sh` printed the first list. A line `skip <file>` isn't run: files that need what can't be given here
  (testdriver, workers, frames, other windows).

## Numbers

| | 2026-12-10, before the new DOM | step 2: globals of the window | step 3: nodes | step 4: events | step 5: selectors |
|---|---|---|---|---|---|
| web-platform-tests | 43 of 4830 tests, in 481 files | 9462 of 22084 | 12096 of 23787 | 12246 of 23787 | 16006 of 28255 |
| react-todo | 0/7: `require("react")` doesn't look in `node_modules` | 1/7: the container isn't a DOM element | 1/7: renders; the driver needs `querySelector` | same | 7/7 |
| vue-todo | 0/7: `process.env` is undefined | 0/7: stops creating a `<template>` | 1/7: renders; the driver needs `querySelector` | same | 7/7 |
| bench, create 1000 rows | 8 ms of script, 22 ms until the frame (Chrome 1.1 and 16 ms) | | | | |
| bench, create 10000 rows | 94 ms and 216 ms (Chrome 10 and 78 ms) | | | | |

Most files of web-platform-tests are documents: their markup is given to `document.body.innerHTML`, so the count
depends on the HTML parser as much as on what a file tests.

Some tests read their data with `fetch()`, which nidium doesn't have: the harness defines one for these runs, that
only reads the files of the checkout.
