# Three ways to build an interface

The examples of [Three ways to build an interface](../../docs/guide/tutorial/three-ways.md): three small things
built with each level nidium gives an interface.

| Step | `canvas/` | `display-tree/` | `dom/` |
|---|---|---|---|
| `1-card`: a box with a text, in the middle of the window | `Canvas`, `BoxStyle`, `Paragraph` | elements and a stylesheet | markup and CSS |
| `2-layout`: a bar, a sidebar, a content area | flexbox in `layout` | flexbox in CSS | flexbox in CSS |
| `3-list`: fifty rows that scroll, one selected by a click | `overflow: "scroll"`, `mousedown`/`mouseup` | `overflow-y: auto`, `nodeAt()` | `overflow-y: auto`, `click` |

```sh
./bin/nidium.app/Contents/MacOS/nidium examples/tutorial/canvas/1-card/index.nml
```

The pages show these files whole: change both together.
