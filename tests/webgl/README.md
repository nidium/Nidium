# WebGL tests

The conformance tests of the WebGL working group of Khronos (https://github.com/KhronosGroup/WebGL, `sdk/tests`),
run against the WebGL of nidium: what tells what is missing or wrong, and what catches regressions.

```sh
tests/webgl/setup.sh                    # once : fetches the tests (khronos/, 60 MB)
tests/webgl/run.sh                      # the pages of WebGL 1 (940), compared with cts.expected
tests/webgl/run.sh --filter conformance/attribs/ --verbose     # some pages, with what fails
tests/webgl/run.sh --update             # writes what each page passes in cts.expected
NIDIUM=bin-gl/nidium.app/Contents/MacOS/nidium tests/webgl/run.sh --expected /tmp/gl.expected --update
                                        # another build, with a file of its own to compare with
```

A run takes 12 minutes while a third of the pages end on a timeout (6 at once, 20 seconds each).

`run.sh` fails when a page passes less checks than `cts.expected` says (a line starting with `-`), or ends in
a way it didn't (`TIMEOUT`, `THREW`, `CRASH`, `HANG`). After making WebGL better: check that nothing went down,
then `--update` and commit `cts.expected` with the change.

## How a page is run

The tests are HTML pages, and nidium has no HTML parser:

- `cts-pages.py` reads the lists of the suite (`00_test_list.txt`, with their `--min-version` and
  `--max-version`) and writes each page as what the runner needs, in `gen/`: the steps that make its document
  (elements, text, scripts, in order) and its inline scripts as files.
- `cts-run.js` (in `cts.nml`, a standard application) runs one page: it makes the document from the steps,
  loads the scripts in order as scripts of the page (`load()`: what they declare is global), and counts what
  the harness of the suite (`js/js-test-pre.js`) reports to `window.parent.webglTestHarness`, as the page that
  runs the suite in a browser does. It gives the page what it expects of a browser and nidium hasn't: its URL
  (`location`: the other files are found from it), `XMLHttpRequest` and `fetch()` for the files of the suite,
  script elements added by scripts (how a page ends). What the harness writes in the page is dropped
  (`_addSpan()`: markup that isn't XML).
- One page per process (`cts-one.sh`): pages declare `let` and `const` at the top level, lose their context
  or crash. `NIDIUM_HIDDEN_WINDOW=1` keeps the windows hidden; `run.sh` runs 6 at once (`--jobs`).
- A page gets 20 seconds (`CTS_TIMEOUT`). One whose script stopped on an exception ends 3 seconds after it's
  loaded (`THREW`): what ends a page comes after.

Not run: `deqp/` (the tests of dEQP ported to JS, for WebGL 2), and what a page needs that nidium doesn't have
fails there (workers, `OffscreenCanvas`, `ImageBitmap`, iframes).
