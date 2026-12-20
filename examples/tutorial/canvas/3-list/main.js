const style = new TextStyle({ size: 14, color: "#1d1d1f" });
const selectedLook = new BoxStyle({ background: "#dbe8ff", radius: 8 });

// The list: what doesn't fit scrolls, with the wheel and the trackpad
const list = new Canvas({ layout: { flexGrow: 1, overflow: "scroll", paddingLeft: 8, paddingRight: 8 } });

list.scrollableY = true;
list.setBox(new BoxStyle({ background: "#ffffff" }));
document.canvas.add(list);

let selected = null, pressed = null;

function select(row) {
    selected?.setBox(null, selected.text);     // the one before has no box anymore
    row.setBox(selectedLook, row.text);
    selected = row;
}

for (let i = 1; i <= 50; i++) {
    const text = new Paragraph();

    text.begin(style);
    text.text(`Item ${i}`);

    const row = new Canvas({ layout: { flexShrink: 0, paddingLeft: 12, paddingTop: 10, paddingBottom: 10 } });

    row.text = text;
    row.setMeasure(text);
    row.setBox(null, text);
    row.cursor = "pointer";

    // A click is a press and a release on the same canvas
    row.addEventListener("mousedown", () => { pressed = row; });
    row.addEventListener("mouseup", () => {
        if (pressed === row) {
            select(row);
        }
    });

    list.add(row);
}
