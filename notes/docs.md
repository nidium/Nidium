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

`docs/guide/tutorial` (2026-12-20) builds one application three times, with canvases, the display tree and the
DOM: its code blocks are excerpts, verbatim, of `examples/contacts/{canvas,display-tree,dom}` (each block is in
the file as it is, except a section comment left out). A change to one goes to the other. They were checked by
running each application hidden, reading the window with `document.getScreenData()` at each step (selection,
hover, scrolling with `window.scrollWheel()`, the filter, a window resized with `window.setSize()`).
