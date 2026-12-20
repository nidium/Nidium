const tree = new DisplayTree(document.canvas);

tree.addSheet(`
    list { display: block; height: 100%; overflow-y: auto; padding: 0 8px;
           font: 14px "Helvetica Neue"; color: #1d1d1f }
    row { display: block; padding: 10px 12px; border-radius: 8px }
    row.selected { background: #dbe8ff }
`);

const list = tree.createElement("list");

for (let i = 1; i <= 50; i++) {
    const row = tree.createElement("row");

    row.appendChild(tree.createText(`Item ${i}`));
    list.appendChild(row);
}
tree.root.appendChild(list);

// The canvas of the window gets the mouse: nodeAt() says what is under it
let selected = null, pressed = null;

const rowAt = (e) => tree.nodeAt(e.x, e.y)?.closest("row") ?? null;

document.canvas.addEventListener("mousedown", (e) => { pressed = rowAt(e); });
document.canvas.addEventListener("mouseup", (e) => {
    const row = rowAt(e);

    if (row !== null && row === pressed) {
        if (selected !== null) {
            selected.className = "";
        }
        row.className = "selected";
        selected = row;
    }
});
