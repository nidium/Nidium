const tree = new DisplayTree(document.canvas);

tree.addSheet(`
    app { display: flex; flex-direction: column; height: 100%; font: 600 15px "Helvetica Neue"; color: #1d1d1f }
    bar { display: flex; align-items: center; height: 48px; flex-shrink: 0; padding-left: 16px; background: #e5e5ea }
    main { display: flex; flex-grow: 1 }
    sidebar { display: block; width: 160px; padding: 16px; background: #f2f2f7 }
    content { display: block; flex-grow: 1; padding: 16px 24px }
`);

// An element, and what it has: other elements, or strings for texts
function el(name, ...children) {
    const node = tree.createElement(name);

    for (const child of children) {
        node.appendChild(typeof child === "string" ? tree.createText(child) : child);
    }
    return node;
}

tree.root.appendChild(
    el("app",
        el("bar", "My application"),
        el("main",
            el("sidebar", "Sidebar"),
            el("content", "Content"))));
