import { createApp } from "vue";
import App from "./App.vue";
import "./style.css";
import data from "./data.json";
import picture from "./picture.png";
/* A module of nidium: the server doesn't have it */
import OS, { platform } from "OS";

createApp(App).mount("#app");

/* What the page is, each time it changes: dev/run.mjs reads it. The number of the load tells whether the page was loaded again */
const load = Math.random();
const image = new Image();
let last = "";
/* The window is resized the first time : it stays so when the page is loaded again */
const width = innerWidth;

if (width === 400) {
    (window as any).setSize(420, 300);
}

image.src = picture;

setInterval(() => {
    const count = document.querySelector("#count");
    const now = JSON.stringify({
        load,
        width,
        title: document.querySelector("#title")?.textContent,
        count: Number(count?.textContent),
        color: count && getComputedStyle(count).color,
        scoped: count && getComputedStyle(count).paddingLeft,
        linked: getComputedStyle(document.body).paddingTop,
        error: document.querySelector("vite-error-overlay")?.textContent ?? null,
        assets: data.name === "json" && image.naturalWidth === 1 && OS.platform === platform
            && (window as any).inlineRan === true
    });

    if (now !== last) {
        last = now;
        console.log("PAGE " + now);
    }
}, 30);
