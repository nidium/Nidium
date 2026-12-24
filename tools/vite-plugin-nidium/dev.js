/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Loaded by the pages of the dev server, in nidium: what Vite can't compile is written over the application until
    it's fixed. Vite has a custom element for that, which nidium doesn't have: this one has its name and its close(),
    which is what the client of Vite looks for (it closes it at the next update, or loads the page again when the
    page never ran).
*/

const NAME = "vite-error-overlay";

function show({ message = "", id, loc, frame = "", plugin }) {
    document.querySelectorAll(NAME).forEach((overlay) => overlay.close());

    const overlay = document.createElement(NAME);
    const where = loc ? `${loc.file ?? id}:${loc.line}:${loc.column}` : id ?? "";

    overlay.close = () => overlay.remove();
    overlay.style.cssText = "position: fixed; left: 0; top: 0; right: 0; bottom: 0; padding: 32px; overflow: auto; "
        + "display: flex; flex-direction: column; gap: 16px; background: rgba(24, 24, 24, 0.96); font-size: 14px";

    /* The colors of a terminal are in what the compilers say */
    const plain = (text) => String(text).replace(/\x1b\[[0-9;]*m/g, "");
    const lines = [[plugin ? `[plugin:${plugin}] ${message}` : message, "#ff5555"], [where, "#6fd3e8"], [frame, "#e2c08d"],
                   ["Fix it and save, or click here to hide this.", "#999999"]];

    for (const [text, color] of lines) {
        if (text) {
            const line = document.createElement("div");

            line.style.cssText = `white-space: pre-wrap; font-family: Menlo, monospace; color: ${color}`;
            line.textContent = plain(text);
            overlay.append(line);
        }
    }

    overlay.addEventListener("click", () => overlay.close());
    document.body.append(overlay);
}

/* A browser has the one of Vite */
if (import.meta.hot && !globalThis.customElements) {
    /* Vite closes the overlays once it told the listeners, before it adds its own */
    import.meta.hot.on("vite:error", ({ err }) => setTimeout(() => show(err), 0));
}
