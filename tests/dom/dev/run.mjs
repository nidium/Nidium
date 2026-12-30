/*
    The dev server of Vite with @nidium/vite-plugin: an application is changed while nidium runs it, as somebody who
    writes it does. Run by tests/dom/run.sh dev ($NIDIUM is the executable).
*/

import { spawn } from "node:child_process";
import { cpSync, mkdtempSync, readFileSync, realpathSync, rmSync, symlinkSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const modules = path.join(here, "../apps/node_modules");
const dir = realpathSync(mkdtempSync(path.join(tmpdir(), "nidium-dev-")));

cpSync(path.join(here, "app"), dir, { recursive: true });
symlinkSync(modules, path.join(dir, "node_modules"));
/* Not the one of another run */
writeFileSync(path.join(dir, "vite.config.ts"), readFileSync(path.join(dir, "vite.config.ts"), "utf8")
    .replace("defineConfig({", `defineConfig({\n    cacheDir: ${JSON.stringify(path.join(dir, "cache"))},`));

let vite = null, output = "", page = null, passed = 0, count = 0;

function start(port) {
    const child = spawn(process.execPath, [path.join(modules, "vite/bin/vite.js"), "--port", String(port), "--strictPort"],
                        { cwd: dir, stdio: ["ignore", "pipe", "pipe"], env: { ...process.env, NIDIUM: path.resolve(process.env.NIDIUM) } });
    let rest = "";

    const read = (data) => {
        output += data;
        rest += data;

        const lines = rest.split("\n");

        rest = lines.pop();

        for (const line of lines) {
            if (line.startsWith("PAGE ")) {
                page = JSON.parse(line.slice(5));
            }
        }
    };

    child.stdout.on("data", read);
    child.stderr.on("data", read);

    return child;
}

const change = (file, from, to) => {
    const name = path.join(dir, "src", file), before = readFileSync(name, "utf8");

    if (!before.includes(from)) {
        throw new Error(`${file} has no ${from}`);
    }

    writeFileSync(name, before.replace(from, to));
};

/* Waits for a page that is |expected| */
async function check(name, expected, seconds = 10) {
    const matches = () => page !== null && Object.entries(expected).every(([key, value]) =>
        typeof value == "function" ? value(page[key]) : page[key] === value);

    for (let i = 0; i < seconds * 50 && !matches(); i++) {
        await new Promise((resolve) => setTimeout(resolve, 20));
    }

    count++;

    if (matches()) {
        passed++;
    } else {
        console.log(`  FAIL ${name}: ${JSON.stringify(page)}`);
    }
}

try {
    const port = 20000 + process.pid % 20000;

    vite = start(port);

    /* The first time, Vite bundles the packages it finds and may load the page again */
    await check("the application runs", { title: "first", count: 7, color: "rgb(1, 1, 1)", scoped: "10px", linked: "1px",
                                          error: null, assets: true }, 20);
    await new Promise((resolve) => setTimeout(resolve, 500));

    if (page === null) {
        throw new Error("The page says nothing");
    }

    let { load } = page;
    const same = (value) => value === load, other = (value) => value !== load;

    change("App.vue", ">first<", ">second<");
    await check("a template, the state is kept", { title: "second", count: 7, load: same });

    change("style.css", "rgb(1, 1, 1)", "rgb(2, 2, 2)");
    await check("a stylesheet a module imports", { color: "rgb(2, 2, 2)", load: same });

    change("App.vue", "10px", "20px");
    await check("the style of a component", { scoped: "20px", count: 7, load: same });

    change("linked.css", "1px", "3px");
    await check("a stylesheet of the page", { linked: "3px", load: same });

    change("App.vue", "</h1>", "</h2>");
    await check("an error is displayed", { error: (text) => text !== null && text.includes("App.vue"), title: "second", load: same });

    change("App.vue", "</h2>", "</h1>");
    await check("and goes once it's fixed", { error: null, load: same });

    change("App.vue", "ref(0)", "ref(1)");
    await check("the script of a component: only it starts again", { count: 1, load: same });

    change("data.json", '"json"', '"json" ');
    await check("what no module accepts loads the page again", { load: other, width: 420, title: "second", assets: true });

    /* An error from the start: nothing ran, the page is loaded again once it's fixed */
    change("main.ts", 'import App from', 'import App fro');
    await new Promise((resolve) => setTimeout(resolve, 1500));
    change("main.ts", 'import App fro', 'import App from');
    await check("an error in the entry, then fixed", { load: other, title: "second", error: null });
    ({ load } = page);

    /* The server is started again (its configuration changed): the page waits for it */
    const ended = new Promise((resolve) => vite.once("exit", resolve));

    writeFileSync(path.join(dir, "vite.config.ts"), readFileSync(path.join(dir, "vite.config.ts"), "utf8") + "\n");
    await check("the server starts again", { load: other, title: "second" });
    /* In the same window: one nidium was started */
    count++;
    if (output.split("\nnidium: ").length === 2) {
        passed++;
    } else {
        console.log("  FAIL nidium was started again");
    }

    vite.kill();
    await ended;
    vite = null;
} catch (error) {
    console.log(`  FAIL ${error.stack}`);
    count++;
} finally {
    vite?.kill();
    rmSync(dir, { recursive: true, force: true });
}

if (passed < count) {
    console.log(output);
}

console.log(`DEV ${passed}/${count}`);
process.exit(passed === count ? 0 : 1);
