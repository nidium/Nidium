import { contacts } from "./contacts.js";

let selected = null, hovered = null, showFavorites = false;     // rows (canvases), and the filter

/* ---- Styles: made once, shared by every canvas that looks the same ---- */

const text = {
    title: new TextStyle({ size: 17, weight: 600, color: "#1d1d1f" }),
    muted: new TextStyle({ size: 13, color: "#86868b" }),
    name: new TextStyle({ size: 14, weight: 500, color: "#1d1d1f" }),
    big: new TextStyle({ size: 22, weight: 600, color: "#1d1d1f" }),
    body: new TextStyle({ size: 14, color: "#3a3a3c", lineHeight: 21 }),
    button: new TextStyle({ size: 13, weight: 500, color: "#1d1d1f" })
};

const box = {
    window: new BoxStyle({ background: "#f5f5f7" }),
    bar: new BoxStyle({ background: "#ffffff", borderWidth: [0, 0, 1, 0], borderColor: "#e5e5ea" }),
    list: new BoxStyle({ background: "#ffffff", borderWidth: [0, 1, 0, 0], borderColor: "#e5e5ea" }),
    rowHover: new BoxStyle({ background: "#f2f2f7", radius: 8 }),
    rowSelected: new BoxStyle({ background: "#dbe8ff", radius: 8 }),
    button: new BoxStyle({ background: "#ffffff", radius: 6, borderWidth: 1, borderColor: "#d1d1d6" }),
    buttonOn: new BoxStyle({ background: "#fff4d6", radius: 6, borderWidth: 1, borderColor: "#f3a712" })
};

/* ---- Building blocks ---- */

/* A canvas that shows a text, sized by it: setText() changes the text, setLook() the box behind it */
function label(style, string, options = {}) {
    const canvas = new Canvas(), paragraph = new Paragraph();
    let look = null;

    canvas.setText = (value) => {
        paragraph.begin(style, options);    // a paragraph is made again from its start
        paragraph.text(value);
        canvas.setMeasure(paragraph);       // the size of the canvas is the one of the text
        canvas.setBox(look, paragraph);     // what it paints: a box, and the text in it
    };
    canvas.setLook = (boxStyle) => {
        look = boxStyle;
        canvas.setBox(look, paragraph);
    };
    canvas.setText(string);

    return canvas;
}

/* A canvas with a 2D context: a circle and initials, drawn again when it's asked to */
function avatar(size) {
    const canvas = new Canvas();

    canvas.setLayout({ width: size, height: size, flexShrink: 0 });
    canvas.ownSurface = false;              // a record, not a texture: it's repainted as a whole

    const ctx = canvas.getContext("2d");

    canvas.contact = null;
    canvas.addEventListener("paint", () => {
        ctx.clearRect(0, 0, size, size);
        if (canvas.contact === null) {
            return;
        }
        ctx.fillStyle = canvas.contact.color;
        ctx.beginPath();
        ctx.arc(size / 2, size / 2, size / 2, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = "#ffffff";
        ctx.fontSize = size * 0.38;
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(canvas.contact.initials, size / 2, size / 2);
    });

    return canvas;
}

/* There is no click event: a press and a release on the same canvas */
let pressed = null;

function onClick(canvas, callback) {
    canvas.cursor = "pointer";
    canvas.addEventListener("mousedown", (e) => {
        if (e.which === 1) {
            pressed = canvas;
        }
    });
    canvas.addEventListener("mouseup", (e) => {
        if (pressed === canvas) {
            callback(e);
        }
    });
}

function button(string, callback, layout = {}) {
    const canvas = label(text.button, string, { align: "center" });

    /* The widths of the borders are in the layout too: the text stays inside them */
    canvas.setLayout({ ...layout, flexShrink: 0,
                       paddingLeft: 12, paddingRight: 12, paddingTop: 6, paddingBottom: 6,
                       borderLeftWidth: 1, borderRightWidth: 1, borderTopWidth: 1, borderBottomWidth: 1 });
    canvas.setLook(box.button);
    onClick(canvas, callback);

    return canvas;
}

/* ---- The window: a bar, then the list and the detail side by side ---- */
/* setLayout() takes the flexbox of CSS, with its names: what is left out gets its initial value */

const app = new Canvas();

app.setLayout({ flexGrow: 1, flexDirection: "column" });
app.setBox(box.window);
document.canvas.add(app);                   // document.canvas fills the window and keeps what it has

const bar = new Canvas();

bar.setLayout({ flexDirection: "row", alignItems: "center", columnGap: 12, height: 52, flexShrink: 0,
                paddingLeft: 16, paddingRight: 16, borderBottomWidth: 1 });
bar.setBox(box.bar);
app.add(bar);

const title = label(text.title, "Contacts");
const spacer = new Canvas();                // no context, no box: it only takes room
const count = label(text.muted, "");
const favoritesOnly = button("Favorites only", () => {
    showFavorites = !showFavorites;
    favoritesOnly.setLook(showFavorites ? box.buttonOn : box.button);
    fillList();
}, { alignSelf: "center" });

spacer.setLayout({ flexGrow: 1 });
bar.add(title);
bar.add(spacer);
bar.add(count);
bar.add(favoritesOnly);

const body = new Canvas();

body.setLayout({ flexGrow: 1, flexDirection: "row", minHeight: 0 });
app.add(body);

/* The list: it scrolls, and clips what is out of it */
const list = new Canvas();

list.setLayout({ width: 260, flexShrink: 0, overflow: "scroll", borderRightWidth: 1,
                 paddingLeft: 8, paddingRight: 8, paddingTop: 8, paddingBottom: 8 });
list.setBox(box.list);
list.scrollableY = true;
body.add(list);

/* A row per contact: an avatar, then the name over the role */
const rows = new Map();                     // canvas -> contact

for (const contact of contacts) {
    const row = new Canvas(), face = avatar(36), names = new Canvas();

    row.setLayout({ flexDirection: "row", alignItems: "center", columnGap: 10, flexShrink: 0,
                    paddingLeft: 8, paddingRight: 8, paddingTop: 6, paddingBottom: 6 });
    face.contact = contact;
    names.setLayout({ flexGrow: 1, flexShrink: 1, minWidth: 0 });
    names.add(label(text.name, contact.name, { maxLines: 1, ellipsis: "…" }));
    names.add(label(text.muted, contact.role, { maxLines: 1, ellipsis: "…" }));
    row.add(face);
    row.add(names);
    onClick(row, () => select(row));
    rows.set(row, contact);
}

function fillList() {
    for (const row of rows.keys()) {
        row.removeFromParent();
    }
    let shown = 0;

    for (const [row, contact] of rows) {
        if (!showFavorites || contact.favorite) {
            list.add(row);
            shown++;
        }
    }
    list.scrollTop = 0;
    count.setText(`${shown} people`);
}

function paintRow(row) {
    row.setBox(row === selected ? box.rowSelected : row === hovered ? box.rowHover : null);
}

/* The mouse moves over a row, or over what a row has: the event goes up to here */
document.canvas.addEventListener("mousemove", (e) => {
    let row = e.target;

    while (row !== null && !rows.has(row)) {
        row = row.getParent();
    }
    if (row !== hovered) {
        const was = hovered;

        hovered = row;
        if (was !== null) paintRow(was);
        if (row !== null) paintRow(row);
    }
});
document.canvas.addEventListener("mouseup", () => { pressed = null; });

/* ---- The detail of the selected contact ---- */

const detail = new Canvas();

detail.setLayout({ flexGrow: 1, flexShrink: 1, minWidth: 0, rowGap: 16, overflow: "scroll",
                   paddingLeft: 28, paddingRight: 28, paddingTop: 28, paddingBottom: 28 });
detail.scrollableY = true;                  // it scrolls too, when the window is short
body.add(detail);

const head = new Canvas(), headText = new Canvas();
const bigFace = avatar(72);
const name = label(text.big, "");
const role = label(text.muted, "");
const bio = label(text.body, "");           // wraps: its height follows the width it's given
const favorite = button("", () => {
    const contact = rows.get(selected);

    contact.favorite = !contact.favorite;
    showContact(contact);
}, { alignSelf: "flex-start" });
const chartTitle = label(text.muted, "Activity this week");
const chart = new Canvas();

head.setLayout({ flexDirection: "row", alignItems: "center", columnGap: 16, flexShrink: 0 });
headText.setLayout({ flexShrink: 1, minWidth: 0, rowGap: 4 });
headText.add(name);
headText.add(role);
head.add(bigFace);
head.add(headText);

/* A bar chart, drawn with the 2D context at the width the layout gives */
chart.setLayout({ height: 90, flexShrink: 0 });
chart.ownSurface = false;

const ctx = chart.getContext("2d");

chart.addEventListener("paint", () => {
    const width = chart.layoutWidth, height = chart.layoutHeight;
    const contact = rows.get(selected), step = width / 7;

    ctx.clearRect(0, 0, width, height);
    for (let day = 0; day < 7; day++) {
        const h = contact.activity[day] / 10 * (height - 18);

        ctx.fillStyle = contact.color;
        ctx.fillRect(day * step + 4, height - 18 - h, step - 8, h, 4, 4);
        ctx.fillStyle = "#86868b";
        ctx.fontSize = 11;
        ctx.textAlign = "center";
        ctx.fillText("MTWTFSS"[day], day * step + step / 2, height - 3);
    }
});

for (const part of [head, bio, favorite, chartTitle, chart]) {
    detail.add(part);
}

function showContact(contact) {
    bigFace.contact = contact;
    bigFace.requestPaint();
    name.setText(contact.name);
    role.setText(contact.role);
    bio.setText(contact.bio);
    favorite.setText(contact.favorite ? "Remove from favorites" : "Add to favorites");
    favorite.setLook(contact.favorite ? box.buttonOn : box.button);
    chart.requestPaint();
}

function select(row) {
    const was = selected;

    selected = row;
    if (was !== null) paintRow(was);
    paintRow(row);
    showContact(rows.get(row));
}

fillList();
select(rows.keys().next().value);
