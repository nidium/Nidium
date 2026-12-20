// A page that fills the window and centers what it has
const page = new Canvas({ layout: { flexGrow: 1, justifyContent: "center", alignItems: "center" } });

page.setBox(new BoxStyle({ background: "#f2f2f7" }));
document.canvas.add(page);

// A text: two lines, in two styles
const text = new Paragraph();

text.begin(new TextStyle({ size: 20, weight: 600, color: "#1d1d1f" }), { align: "center" });
text.text("Hello, nidium\n");
text.push(new TextStyle({ size: 14, color: "#6e6e73" }));
text.text("A card made of one canvas");
text.pop();

// The card: a white box with round corners, as big as its text plus its padding
const card = new Canvas({ layout: { paddingLeft: 24, paddingRight: 24, paddingTop: 16, paddingBottom: 16 } });

card.setMeasure(text);
card.setBox(new BoxStyle({ background: "#ffffff", radius: 12 }), text);
page.add(card);
