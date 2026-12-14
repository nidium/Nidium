/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What a canvas weighs : WEIGHT_COUNT canvases are made and added to the window, the time of
    each is printed, and the application waits 2.5 s (the time to read what memory it has) before
    it ends. WEIGHT_MODE : none (no context), record (a 2D context that records what is drawn),
    painted (and something drawn), surface (a 2D context with its surface), box (a box of CSS with
    a background, setBox()), listener (the same drawn by a "paint" listener on a 2D context that
    records).
*/

window.addEventListener("ready", () => {
    const mode = process.env.WEIGHT_MODE || "none", count = Number(process.env.WEIGHT_COUNT || 0);
    const root = document.canvas, kept = [];
    const style = new BoxStyle({ background: "#336699" });
    const start = performance.now();

    for (let i = 0; i < count; i++) {
        const canvas = new Canvas(20, 10);

        if (mode === "box") {
            canvas.setBox(style);
            root.add(canvas);
            kept.push(canvas);
            continue;
        }

        if (mode === "record" || mode === "painted" || mode === "listener") {
            canvas.ownSurface = false;
        }

        root.add(canvas);

        if (mode === "listener") {
            canvas.addEventListener("paint", () => {
                const ctx = canvas.getContext("2d");

                canvas.clear();
                ctx.fillStyle = "#336699";
                ctx.fillRect(0, 0, 20, 10);
            });
        } else if (mode !== "none") {
            const ctx = canvas.getContext("2d");

            if (mode === "painted" || mode === "surface") {
                ctx.fillStyle = "#336699";
                ctx.fillRect(0, 0, 20, 10);
            }
        }

        kept.push(canvas);
    }

    const made = performance.now() - start;

    window.kept = kept;
    requestAnimationFrame(() => requestAnimationFrame(() => {
        console.log(`WEIGHT ${mode} ${count}: ${(made * 1000 / Math.max(count, 1)).toFixed(2)} us each to make, first frames after ${(performance.now() - start - made).toFixed(0)} ms`);
        setTimeout(() => process.exit(0), 2500);
    }));
});
