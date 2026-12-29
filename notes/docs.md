# The documentation (`docs/`)

Markdown only, published on www.nidium.org/docs (repository `nidium/website`, `docs/`:
`npm run sync` there copies it). `docs/menu.json` is its menu: a new page has to be added to it.

`docs/guide` has the guides, for who builds applications (and `internals`, `misc/contributing.md`: for who works on
nidium). `docs/api` is the reference, one page per class: a member is `### name` (`### name()` for a method), its
signature in a `ts` block, what it does, its parameters when there is more to say than their names and types.
`docs/api/dom` has the classes of the DOM (`src/Embed/dom`): a page names the
classes it's about (`classes:`), a small class is in a table of one (`htmlelements.md`, `event.md`). The guides explain
and link there: no lists of members in them.

After adding, renaming or removing something JS sees, change its page and run `tools/check_docs.py` (both products
built): it fails when the reference and the engine differ.
nidium-server is left out of `docs` for now, on purpose (the user found it confusing, 2026-12-17): nidium is
the program that runs `.nml` files there, without "frontend" nor "server" products

An object the reference describes inside the signature of a member, instead of on a page of its own, is listed in
`INLINE` there (`__nidium__`, and `profile` inside it): the names of that signature are then compared with the
object itself, which a page of its own would get for free. Nothing checked them before 2026-12-29, and
`__nidium__.language` and `__nidium__.profile` were undocumented from the revival until then. Those names are read
flat, so the check doesn't know what nests inside what, only that each one is documented and exists. A member only
some builds have is in `BUILD_OPTION` (`gpu`, which needs `NIDIUM_WEBGPU`), otherwise a Linux build reports it as
documented and missing.

`docs/guide/tutorial` (2026-12-20) builds three small things (a card, a layout, a list) with canvases, the
display tree and the DOM: its code blocks are the files of `examples/tutorial/{canvas,display-tree,dom}/<step>`,
whole and verbatim. A change to one goes to the other. They were checked by running each example hidden and
reading the window with `document.getScreenData()` (a window resized with `window.setSize()`, a row clicked,
the list scrolled with `window.scrollWheel()`): the three levels give the same pixels. `examples/contacts`, a
larger application at the three levels, is only named at the end of the first page.

Wording (every page rewritten 2026-12-22, at the user's request: it should read as written by a person): no "what ..." nor
"the one of" in the place of a noun, "macOS keys" rather than "keys of macOS", two sentences rather than fragments
chained by colons, "returns", "passes", "supports" rather than "gives", "has", "Fired when", "Returns" in the reference,
"frame" for a video. `misc/reinventing-the-wheel.md` and the "built from scratch" lines of the introduction stay as they are.

The numbers compared with Chrome (`docs/guide/concepts/performance.md`, `docs/guide/dom/performance.md`) are at the
refresh rate of the display the pages name, 120 Hz, nidium and Chrome each with its window shown
(`tests/bench/move`, `tests/dom/apps/rows`; measured again 2026-12-20). Chrome headless can't be used for it: it
draws 60 frames a second whatever the display, which is why the first numbers, of 2026-12-17, were at 60 Hz.

The site doesn't follow `master` by itself: a change here is online once it's pushed, then synced and deployed from the
repository of the website.

`tools/check_docs.py` only checks that members exist, not what is said of them. The review of 2026-12-21 (every page
against the code, the doubtful claims run) found most mistakes in the oldest pages of the reference: arguments of
callbacks, return values, defaults, examples that throw. An example goes in a page once it was run.
