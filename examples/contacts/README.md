# Contacts, three ways

The same application (a list of contacts that scrolls, a detail, buttons, a chart) built with each level nidium
gives an interface:

- `canvas/`: native `Canvas` objects, each made with its `layout`, painted with `setBox()` and the 2D context;
- `display-tree/`: a `DisplayTree` of elements and texts, styled by a stylesheet;
- `dom/`: the standard DOM, with markup in the NML file, `app.css` and `click` events.

It's the complete application at the end of [Three ways to build an interface](../../docs/guide/tutorial/three-ways.md),
whose small steps are in `examples/tutorial`.

```sh
./bin/nidium.app/Contents/MacOS/nidium examples/contacts/dom/index.nml
```

Each directory has its own copy of `contacts.js` (the data): what an NML file names is read from its directory.
