// A canvas with a background color
function box(layout, color) {
    const canvas = new Canvas({ layout });

    canvas.setBox(new BoxStyle({ background: color }));
    return canvas;
}

// A canvas that shows a text, as big as the text
function label(string) {
    const text = new Paragraph(), canvas = new Canvas();

    text.begin(new TextStyle({ size: 15, weight: 600, color: "#1d1d1f" }));
    text.text(string);
    canvas.setMeasure(text);
    canvas.setBox(null, text);
    return canvas;
}

// A column: the bar on top, then the rest
const app = box({ flexGrow: 1, flexDirection: "column" }, "#ffffff");
const bar = box({ height: 48, flexShrink: 0, justifyContent: "center", paddingLeft: 16 }, "#e5e5ea");

// A row: the sidebar keeps its width, the content takes what is left
const main = new Canvas({ layout: { flexGrow: 1, flexDirection: "row" } });
const sidebar = box({ width: 160, paddingLeft: 16, paddingTop: 16 }, "#f2f2f7");
const content = box({ flexGrow: 1, paddingLeft: 24, paddingTop: 16 }, "#ffffff");

document.canvas.add(app);
app.add(bar);
app.add(main);
main.add(sidebar);
main.add(content);

bar.add(label("My application"));
sidebar.add(label("Sidebar"));
content.add(label("Content"));
