---
title: With the DOM
---

# With the DOM

The application of [One application, three ways](three-ways.md), as a web developer writes it: markup in the
NML file, a CSS file, and a module that fills the list and listens to `click` and `input` events. The DOM of
nidium is made of a [display tree](display-tree.md), and adds what the two other versions had to write: events
of elements, `:hover`, the focus, text fields, scroll bars. It also gets a search field, which the other
versions would have had to make from keys and a paragraph.

The complete application is `examples/contacts/dom`: `index.nml`, `app.css` and `main.js`.

- [The NML file](#the-nml-file)
- [The stylesheet](#the-stylesheet)
- [The script](#the-script)
- [What the DOM did for you](#what-the-dom-did-for-you)
- [What differs from a browser](#what-differs-from-a-browser)
- [Going further](#going-further)

## The NML file

Without `dom="none"`, an application gets the standard DOM: `<layout>` is the content of `<body>`, written as
HTML elements.

```xml
<application>
    <meta>
        <title>Contacts (DOM)</title>
        <viewport>760x520</viewport>
        <resizable>true</resizable>
        <minsize>560x360</minsize>
    </meta>
    <assets>
        <script type="module" src="main.js"></script>
    </assets>
    <layout>
        <link rel="stylesheet" href="app.css"/>
        <header>
            <h1>Contacts</h1>
            <input id="search" type="search" placeholder="Search"/>
            <span id="count" class="muted"></span>
            <button id="favorites-only">Favorites only</button>
        </header>
        <main>
            <ul id="list"></ul>
            <section id="detail">
                <div class="head">
                    <div id="face" class="avatar big"></div>
                    <div>
                        <h2 id="name"></h2>
                        <div id="role" class="muted"></div>
                    </div>
                </div>
                <p id="bio"></p>
                <button id="favorite"></button>
                <div class="muted">Activity this week</div>
                <div id="chart"></div>
            </section>
        </main>
    </layout>
</application>
```

- The markup is **XML**: every element is closed (`<input .../>`, `<link .../>`), attribute values are quoted.
- What doesn't depend on the data is in the markup; the rows and the bars of the chart are made by the script.
- `<link rel="stylesheet">` (or `<style>`) goes in `<layout>`; scripts go in `<assets>`. A module script
  runs once the layout is in the document: it finds its elements at once.

## The stylesheet

`app.css`, the same rules as [the display tree version](display-tree.md#the-tree-and-its-stylesheet) with
HTML names, plus the search field:

```css
* { box-sizing: border-box; }
html, body { height: 100%; margin: 0; }
body { display: flex; flex-direction: column; background: #f5f5f7; color: #1d1d1f; font: 14px system-ui; }

header { display: flex; align-items: center; gap: 12px; height: 52px; flex-shrink: 0; padding: 0 16px;
         background: white; border-bottom: 1px solid #e5e5ea; }
h1 { flex: 1; margin: 0; font-size: 17px; font-weight: 600; }
.muted { color: #86868b; font-size: 13px; }

input { width: 160px; padding: 5px 8px; border: 1px solid #d1d1d6; border-radius: 6px; font-size: 13px; }
input:focus { outline: 2px solid #0a66e4; outline-offset: -1px; }

button { padding: 6px 12px; border: 1px solid #d1d1d6; border-radius: 6px; background: white;
         font: 500 13px system-ui; color: inherit; cursor: pointer; }
button:hover { background: #f2f2f7; }
button.on { background: #fff4d6; border-color: #f3a712; }

main { display: flex; flex: 1; min-height: 0; }

#list { width: 260px; flex-shrink: 0; overflow-y: auto; margin: 0; padding: 8px; list-style: none;
        background: white; border-right: 1px solid #e5e5ea; }
#list li { display: flex; align-items: center; gap: 10px; padding: 6px 8px; border-radius: 8px;
           cursor: pointer; }
#list li:hover { background: #f2f2f7; }
#list li.selected { background: #dbe8ff; }
#list li[hidden] { display: none; }        /* the rule above would show it: [hidden] is only a default */
#list .names { flex: 1; min-width: 0; }
#list .name { font-weight: 500; }
#list .name, #list .muted { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }

.avatar { display: flex; align-items: center; justify-content: center; flex-shrink: 0;
          width: 36px; height: 36px; border-radius: 50%; color: white; }
.avatar.big { width: 72px; height: 72px; font-size: 27px; }

#detail { flex: 1; min-width: 0; padding: 28px; display: flex; flex-direction: column; gap: 16px;
          overflow-y: auto; }
#detail > * { flex-shrink: 0; }            /* Yoga has no min-height: auto, items of a column shrink */
.head { display: flex; align-items: center; gap: 16px; }
h2 { margin: 0 0 4px; font-size: 22px; font-weight: 600; }
#bio { margin: 0; line-height: 21px; color: #3a3a3c; }
#favorite { align-self: flex-start; }

#chart { display: flex; gap: 8px; height: 90px; }
#chart .day { display: flex; flex-direction: column; justify-content: flex-end; flex: 1; gap: 4px;
              text-align: center; font-size: 11px; color: #86868b; }
#chart .fill { border-radius: 4px; }
```

- `html, body { height: 100% }` and a flex column on `body`: the application fills the window, and follows it
  when it's resized.
- **A box that scrolls needs a bounded height**: `#list` is an item of `main`, which has `flex: 1;
  min-height: 0`. Without `min-height: 0`, `main` would grow to the height of the list, and nothing would
  scroll.
- `#list li[hidden]`: the default stylesheet hides `[hidden]` elements, but any rule that gives them a
  `display` wins over it, as in a browser.
- `#detail > * { flex-shrink: 0 }`: the layout is the flexbox of Yoga, which doesn't keep an item at least as
  high as its content. In a column that may be too short, say what must keep its height.

What CSS nidium reads and lays out, and what it doesn't (grids, floats, transitions...): [CSS](../dom/css.md)
and [Layout and text](../dom/layout-and-text.md).

## The script

`main.js` makes the rows once, then only changes classes, texts and styles.

```js
import { contacts } from "./contacts.js";

/* A module script runs once the <layout> is in the document: its elements are there */
const $ = (id) => document.getElementById(id);
const list = $("list"), search = $("search"), filter = $("favorites-only");

let selected = contacts[0], showFavorites = false;

/* ---- The list: an <li> per contact, made once ---- */

const items = new Map();                        // contact -> <li>

for (const contact of contacts) {
    const li = document.createElement("li");

    li.innerHTML = `<div class="avatar"></div>
                    <div class="names"><div class="name"></div><div class="muted"></div></div>`;
    li.querySelector(".avatar").textContent = contact.initials;
    li.querySelector(".avatar").style.background = contact.color;
    li.querySelector(".name").textContent = contact.name;
    li.querySelector(".muted").textContent = contact.role;
    li.addEventListener("click", () => select(contact));
    items.set(contact, li);
    list.append(li);
}
```

`innerHTML` is parsed as XML too. The texts are set with `textContent`, never put in markup: a name with a `<`
or a `&` stays a text.

```js
/* Which rows show: the filter and the search */
function fillList() {
    const query = search.value.trim().toLowerCase();
    let shown = 0;

    for (const [contact, li] of items) {
        const visible = (!showFavorites || contact.favorite) && contact.name.toLowerCase().includes(query);

        li.hidden = !visible;                   // [hidden] is display: none
        shown += visible;
    }
    $("count").textContent = `${shown} people`;
    filter.classList.toggle("on", showFavorites);
    list.scrollTop = 0;
}

/* ---- The detail ---- */

const chart = $("chart");

for (const letter of "MTWTFSS") {
    chart.insertAdjacentHTML("beforeend", `<div class="day"><div class="fill"></div>${letter}</div>`);
}

function select(contact) {
    items.get(selected).classList.remove("selected");
    selected = contact;
    items.get(contact).classList.add("selected");

    $("face").textContent = contact.initials;
    $("face").style.background = contact.color;
    $("name").textContent = contact.name;
    $("role").textContent = contact.role;
    $("bio").textContent = contact.bio;
    $("favorite").textContent = contact.favorite ? "Remove from favorites" : "Add to favorites";
    $("favorite").classList.toggle("on", contact.favorite);

    chart.querySelectorAll(".fill").forEach((fill, day) => {
        fill.style.height = `${contact.activity[day] * 10}%`;
        fill.style.background = contact.color;
    });
}

/* ---- Events ---- */

filter.addEventListener("click", () => {
    showFavorites = !showFavorites;
    fillList();
});
search.addEventListener("input", fillList);
$("favorite").addEventListener("click", () => {
    selected.favorite = !selected.favorite;
    select(selected);
    fillList();
});

fillList();
select(selected);
```

- `list.scrollTop = 0` brings the list back to its top when it's filtered: the DOM can scroll a box from a
  script.
- `input` fires at each change of the text of the field, as in a browser.

## What the DOM did for you

Compared to the two other versions:

- **Events of elements**: `click` on the `<li>` that was pressed and released, whatever is under the mouse
  inside it; no `nodeAt()`, no `pressed` variable.
- **`:hover`** and **`cursor`** from CSS alone.
- **A text field**: caret, selection, keys, undo, copy and paste, input methods, `placeholder`, and the
  `:focus` outline. Tab moves the focus between the field and the buttons ([Forms and
  focus](../dom/forms-and-focus.md)).
- **Scroll bars**, shown while a box scrolls, that can be dragged ([Layout and
  text](../dom/layout-and-text.md#scrolling)).
- **A default stylesheet**: `<h1>`, `<p>`, `<ul>`, `<button>`, `<input>` are blocks, have margins, a font,
  a look, as in a browser; the stylesheet of the application only changes them.

## What differs from a browser

The DOM is **what React and Vue need, not a browser**. The things this application could have tripped on:

- The markup is XML (`<br/>`, quoted attributes), and a `<script>` in `<layout>` doesn't run.
- The layout is the flexbox of Yoga: no grid (a `display: grid` is a block), no float, no table layout, no
  `min-height: auto`.
- No `getBoundingClientRect()` nor `offsetWidth`: `clientWidth`, `clientHeight`, `scrollHeight` give the sizes
  of the last layout.
- No `fetch()`: the network is `HTTP` and `WebSocket` ([Network](../system/network.md)), files are `File` and
  `fs` ([Files](../system/files.md)).

The full list is in [The standard DOM](../dom/overview.md#what-is-there-what-isnt).

## Going further

- The same application with Vue or React: [React and Vue](../dom/react-and-vue.md), and Vite to build
  single file components, JSX or TypeScript into an NML file ([Building with Vite](../getting-started/vite.md)).
- A drawing in the interface (a chart that isn't made of boxes, a game, a 3D view): a `<canvas>` element, with
  the 2D context of [the canvas version](canvases.md#drawing-the-avatar), WebGL or WebGPU
  ([Canvas, video and audio](../dom/canvas-and-media.md)).
- What a change of the DOM costs, and what to animate: [Performance of the DOM](../dom/performance.md).
