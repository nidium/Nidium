// A display tree, shown in the canvas that fills the window
const tree = new DisplayTree(document.canvas);

// Its stylesheet: the names are the ones of our elements
tree.addSheet(`
    page { display: flex; height: 100%; justify-content: center; align-items: center;
           background: #f2f2f7; font-family: "Helvetica Neue" }
    card { display: block; padding: 16px 24px; border-radius: 12px; background: white; text-align: center }
    title { display: block; font-size: 20px; font-weight: 600; color: #1d1d1f }
    note { display: block; font-size: 14px; color: #6e6e73 }
`);

const page = tree.createElement("page");
const card = tree.createElement("card");
const title = tree.createElement("title");
const note = tree.createElement("note");

title.appendChild(tree.createText("Hello, nidium"));
note.appendChild(tree.createText("A card made of elements and a stylesheet"));
card.appendChild(title);
card.appendChild(note);
page.appendChild(card);
tree.root.appendChild(page);
