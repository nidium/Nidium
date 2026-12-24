---
title: With the DOM
---

# With the DOM

nidium's DOM is the web's, limited to what applications use: elements, CSS, events, and the frameworks on top of
them (React, Vue, Solid...). You write the interface as markup in the NML file, and nidium turns it into a display tree.

## 1. A card

A white card with two lines of text, in the middle of the window. Everything is in the NML file:

```xml
<application>
    <meta>
        <title>A card (DOM)</title>
        <viewport>480x320</viewport>
        <resizable>true</resizable>
    </meta>
    <layout>
        <style>
            html, body { height: 100%; margin: 0 }
            body { display: flex; justify-content: center; align-items: center;
                   background: #f2f2f7; font-family: "Helvetica Neue" }
            .card { padding: 16px 24px; border-radius: 12px; background: white; text-align: center }
            h1 { margin: 0; font-size: 20px; font-weight: 600; color: #1d1d1f }
            p { margin: 0; font-size: 14px; color: #6e6e73 }
        </style>
        <div class="card">
            <h1>Hello, nidium</h1>
            <p>A card made of markup and CSS</p>
        </div>
    </layout>
</application>
```

- Without `dom="none"`, an NML file has a document, and the content of `<layout>` is its `<body>`.
- `<style>` is CSS, as in HTML. Elements have HTML's default styles (`<h1>` is bold, `<p>` has margins).
- There is no JavaScript: markup and CSS are enough for a static interface.

## 2. A layout

A bar on top, a sidebar, and a content area that takes the remaining space. Resize the window: the sidebar keeps
its width.

```xml
<application>
    <meta>
        <title>A layout (DOM)</title>
        <viewport>480x320</viewport>
        <resizable>true</resizable>
    </meta>
    <layout>
        <style>
            html, body { height: 100%; margin: 0 }
            body { display: flex; flex-direction: column; font: 600 15px "Helvetica Neue"; color: #1d1d1f }
            header { display: flex; align-items: center; height: 48px; flex-shrink: 0; padding-left: 16px;
                     background: #e5e5ea }
            main { display: flex; flex-grow: 1 }
            aside { width: 160px; padding: 16px; background: #f2f2f7 }
            section { flex-grow: 1; padding: 16px 24px }
        </style>
        <header>My application</header>
        <main>
            <aside>Sidebar</aside>
            <section>Content</section>
        </main>
    </layout>
</application>
```

- `html, body { height: 100% }` makes the document as high as the window, so that `main` can grow to fill it.
- The layout is flexbox, as in a browser. Grids and floats aren't supported: see [Layout and
  text](../dom/layout-and-text.md).

## 3. A list

Fifty rows that scroll. Clicking a row selects it. The NML file contains the list and its CSS:

```xml
<application>
    <meta>
        <title>A list (DOM)</title>
        <viewport>480x320</viewport>
        <resizable>true</resizable>
    </meta>
    <assets>
        <script type="module" src="main.js"></script>
    </assets>
    <layout>
        <style>
            html, body { height: 100%; margin: 0 }
            ul { height: 100%; overflow-y: auto; margin: 0; padding: 0 8px; list-style: none;
                 font: 14px "Helvetica Neue"; color: #1d1d1f }
            li { padding: 10px 12px; border-radius: 8px; cursor: pointer }
            li.selected { background: #dbe8ff }
        </style>
        <ul id="list"></ul>
    </layout>
</application>
```

And `main.js` makes the rows:

```js
const list = document.getElementById("list");
let selected = null;

for (let i = 1; i <= 50; i++) {
    const li = document.createElement("li");

    li.textContent = `Item ${i}`;
    li.addEventListener("click", () => {
        selected?.classList.remove("selected");
        li.classList.add("selected");
        selected = li;
    });
    list.append(li);
}
```

- A module script runs once the markup is in the document, so `getElementById()` finds the list.
- `overflow-y: auto` makes the list scroll, with a scroll bar.
- `click` is the same event as on the web. `classList` changes the classes, and the stylesheet does the rest.
- `cursor: pointer` and `:hover` work as in a browser.

## What you get at this level

Everything a web developer expects: `click`, `:hover`, text fields, the focus, the keyboard, scroll bars,
`querySelector()`. [React and Vue](../dom/react-and-vue.md) run on it too. [The standard DOM](../dom/overview.md)
lists what nidium's DOM supports and what it doesn't.
