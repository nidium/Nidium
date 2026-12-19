import { contacts } from "./contacts.js";

let selected = null, showFavorites = false;     // a row (a node), and the filter

/* ---- The tree: displayed in the canvas that fills the window, styled by a stylesheet ---- */

const tree = new DisplayTree(document.canvas);

tree.addSheet(`
    * { box-sizing: border-box }
    app, bar, main, list, row, names, line, detail, head, bio, button, chart, day, fill { display: block }

    app { display: flex; flex-direction: column; height: 100%; background: #f5f5f7;
          font: 14px "Helvetica Neue"; color: #1d1d1f }

    bar { display: flex; align-items: center; gap: 12px; height: 52px; flex-shrink: 0; padding: 0 16px;
          background: white; border-bottom: 1px solid #e5e5ea }
    .title { font-size: 17px; font-weight: 600; flex-grow: 1 }
    .muted { color: #86868b; font-size: 13px }

    button { padding: 6px 12px; border: 1px solid #d1d1d6; border-radius: 6px; background: white;
             font-size: 13px; font-weight: 500 }
    button:hover { background: #f2f2f7 }
    button.on { background: #fff4d6; border-color: #f3a712 }

    main { display: flex; flex-grow: 1; min-height: 0 }

    list { width: 260px; flex-shrink: 0; overflow-y: auto; padding: 8px;
           background: white; border-right: 1px solid #e5e5ea }
    row { display: flex; align-items: center; gap: 10px; padding: 6px 8px; border-radius: 8px }
    row:hover { background: #f2f2f7 }
    row.selected { background: #dbe8ff }
    row.hidden { display: none }
    names { flex: 1; min-width: 0 }
    .name { font-weight: 500 }
    .name, .muted { white-space: nowrap; overflow: hidden; text-overflow: ellipsis }

    avatar { display: flex; align-items: center; justify-content: center; flex-shrink: 0;
             width: 36px; height: 36px; border-radius: 50%; color: white; font-size: 14px }
    avatar.big { width: 72px; height: 72px; font-size: 27px }

    detail { flex: 1; min-width: 0; padding: 28px; display: flex; flex-direction: column; gap: 16px;
             overflow-y: auto }
    detail > * { flex-shrink: 0 }
    head { display: flex; align-items: center; gap: 16px }
    .big-name { display: block; font-size: 22px; font-weight: 600; margin-bottom: 4px }
    bio { line-height: 21px; color: #3a3a3c }
    detail > button { align-self: flex-start }

    chart { display: flex; gap: 8px; height: 90px }
    day { display: flex; flex-direction: column; justify-content: flex-end; flex: 1; gap: 4px;
          text-align: center; font-size: 11px; color: #86868b }
    fill { border-radius: 4px }
`);

/* ---- Building blocks ---- */

/* An element of a name, with a class, and what it has: other elements or texts */
function el(name, className, ...children) {
    const node = tree.createElement(name);

    if (className) {
        node.className = className;
    }
    for (const child of children) {
        node.appendChild(typeof child === "string" ? tree.createText(child) : child);
    }
    return node;
}

/* A text of its own, to change later: node.text = "..." */
const text = (value) => tree.createText(value);

function avatar(contact, big) {
    const node = el("avatar", big ? "big" : "", text(contact.initials));

    node.styleText = `background: ${contact.color}`;   // what this element declares itself
    return node;
}

/* ---- The window: the parts that change are kept in variables ---- */

const count = text("");
const filter = el("button", "", "Favorites only");
const list = el("list", "");

const name = text(""), role = text(""), bio = text("");
const favorite = el("button", "", text(""));
const chart = el("chart", "");
const bigFace = el("avatar", "big", text(""));

const days = [];

for (const letter of "MTWTFSS") {
    const fill = el("fill", "");

    days.push(fill);
    chart.appendChild(el("day", "", fill, letter));
}

const app = el("app", "",
    el("bar", "", el("span", "title", "Contacts"), el("span", "muted", count), filter),
    el("main", "",
        list,
        el("detail", "",
            el("head", "", bigFace, el("names", "", el("span", "big-name", name), el("span", "muted", role))),
            el("bio", "", bio),
            favorite,
            el("span", "muted", "Activity this week"),
            chart)));

tree.root.appendChild(app);

/* A row per contact */
const rows = [];

for (const contact of contacts) {
    const row = el("row", "", avatar(contact),
        el("names", "", el("line", "name", contact.name), el("line", "muted", contact.role)));

    row.data = contact;                     // what the node stands for, for us
    list.appendChild(row);
    rows.push(row);
}

/* ---- What it does: classes, texts and styles change, the tree displays them at the next frame ---- */

function rowClass(row) {
    return [row === selected ? "selected" : "", showFavorites && !row.data.favorite ? "hidden" : ""].join(" ");
}

function fillList() {
    for (const row of rows) {
        row.className = rowClass(row);
    }
    count.text = `${rows.filter((row) => !showFavorites || row.data.favorite).length} people`;
    filter.className = showFavorites ? "on" : "";
}

function select(row) {
    const was = selected, contact = row.data;

    selected = row;
    if (was !== null) {
        was.className = rowClass(was);
    }
    row.className = rowClass(row);

    bigFace.firstChild.text = contact.initials;
    bigFace.styleText = `background: ${contact.color}`;
    name.text = contact.name;
    role.text = contact.role;
    bio.text = contact.bio;
    favorite.firstChild.text = contact.favorite ? "Remove from favorites" : "Add to favorites";
    favorite.className = contact.favorite ? "on" : "";
    days.forEach((fill, day) => {
        fill.styleText = `height: ${contact.activity[day] * 10}%; background: ${contact.color}`;
    });
}

/* ---- The mouse: the canvas gets the events, nodeAt() says what is under it ---- */

const canvas = document.canvas;
let hovered = null, pressed = null;

const clickable = (x, y) => tree.nodeAt(x, y)?.closest("row, button") ?? null;

canvas.addEventListener("mousemove", (e) => {
    const node = clickable(e.x, e.y);

    if (node !== hovered) {
        hovered?.setState("hover", false);
        node?.setState("hover", true);      // :hover is what we say it is
        hovered = node;
        canvas.cursor = node ? "pointer" : "default";
    }
});
canvas.addEventListener("mousedown", (e) => { pressed = e.which === 1 ? clickable(e.x, e.y) : null; });
canvas.addEventListener("mouseup", (e) => {
    const node = clickable(e.x, e.y);

    if (node !== null && node === pressed) {
        if (node === filter) {
            showFavorites = !showFavorites;
            fillList();
        } else if (node === favorite) {
            selected.data.favorite = !selected.data.favorite;
            select(selected);
            fillList();
        } else {
            select(node);
        }
    }
    pressed = null;
});

fillList();
select(rows[0]);
