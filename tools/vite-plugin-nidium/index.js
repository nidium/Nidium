/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Builds a Vite application into an application of nidium: each HTML page
    becomes an NML file (html.js), next to the ES modules, the stylesheets
    and the files Vite made of the sources (TypeScript, the single file
    components of Vue, JSX...).

        import { defineConfig } from "vite";
        import vue from "@vitejs/plugin-vue";
        import nidium from "@nidium/vite-plugin";

        export default defineConfig({
            plugins: [vue(), nidium({ width: 800, height: 600 })]
        });

    `vite build` then writes dist/index.nml: `nidium dist/index.nml`. With
    `run: true`, the build starts nidium itself, and `vite build --watch`
    starts it again after each build.

    `vite` (the dev server) gives the same NML files, made when they are asked:
    `nidium http://localhost:5173/index.nml`. The modules come from the server,
    and the client of Vite replaces the ones that change (dev.js).
*/

import { spawn } from "node:child_process";
import { existsSync, statSync } from "node:fs";
import { readFile } from "node:fs/promises";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { htmlToNML } from "./html.js";

/* The modules of Node.js nidium has (JSNode::Resolve()), with "node:" or without */
const NODE_MODULES = ["os", "process", "path", "path/posix", "path/win32", "child_process", "events", "fs", "fs/promises",
    "buffer", "string_decoder", "stream", "stream/promises", "zlib"];

const NODE_NAMES = new Set([...NODE_MODULES, ...NODE_MODULES.map((name) => `node:${name}`)]);

/* The modules of nidium itself (JSModuleLoader::RegisterNative()): nidium gives them when the application runs */
const NATIVE_MODULES = new Set(["VM", "DB", ...NODE_NAMES]);

/* What a CommonJS package gets for require("stream"), in a build: an import, as nidium has no require() */
const REQUIRED = "\0nidium-required:";

/* The executable: the option, $NIDIUM, or "nidium" of the PATH. The bundle of macOS has it inside */
function executable(option) {
    let file = option || process.env.NIDIUM || "nidium";

    if (file.endsWith(".app") && existsSync(file) && statSync(file).isDirectory()) {
        file = path.join(file, "Contents", "MacOS", "nidium");
    }

    return file;
}

/* What the dev server adds to the page: the errors of Vite, over the application */
const DEV_CLIENT = "/@nidium/dev.js";
const DEV_CLIENT_FILE = fileURLToPath(new URL("./dev.js", import.meta.url));

/*
    The nidium that was started, and what it runs. Not of the plugin: Vite makes another one when it starts its server
    again (its configuration changed), and the application, which waits for the server, goes on.
*/
let running = null;
let started = null;
let ending = null;

function stop() {
    if (running !== null) {
        running.kill();
        running = null;
    }
}

/* nidium goes with Vite, whatever ends it (^C gives it the signal too, a kill doesn't) */
let watching = false;

function watchExit() {
    if (watching) {
        return;
    }

    watching = true;
    process.on("exit", stop);

    for (const signal of ["SIGINT", "SIGTERM", "SIGHUP"]) {
        process.once(signal, () => {
            stop();
            process.kill(process.pid, signal);
        });
    }
}

export default function nidium(options = {}) {
    /* And the native modules linked into the application (nativeModules: ["greeter"]) */
    const natives = new Set([...NATIVE_MODULES, ...(options.nativeModules || [])]);

    let config = null;
    const written = [];

    /* |nml|: a file, or its URL on the dev server */
    function start(nml) {
        stop();
        watchExit();

        const file = executable(options.nidium);

        config.logger.info(`nidium: ${file} ${/^https?:/.test(nml) ? nml : path.relative(process.cwd(), nml)}`);

        const child = spawn(file, [nml, ...(options.args || [])], { stdio: "inherit" });

        child.on("error", (error) => {
            config.logger.error(`nidium: ${error.message} (set the "nidium" option or $NIDIUM)`);
        });
        child.on("exit", (code, signal) => {
            if (running === child) {
                running = null;

                if (code !== 0) {
                    config.logger.error(`nidium ended: ${signal ?? `code ${code}`}`);
                }
            }
        });

        running = child;
        started = nml;
    }

    return {
        name: "@nidium/vite-plugin",
        enforce: "post",

        config(user, { command }) {
            if (command === "serve") {
                return {
                    /* A module of nidium isn't a package to bundle */
                    optimizeDeps: { exclude: [...natives] },
                    /* "localhost" can be ::1 alone, and nidium only has IPv4 */
                    server: { host: user.server?.host ?? "127.0.0.1" }
                };
            }

            return {
                /* The files are found next to the NML file, not at the root of a server */
                base: user.base ?? "./",
                build: {
                    /* V8 has all of it */
                    target: user.build?.target ?? "esnext",
                    /*
                        The polyfill of <link rel="modulepreload"> and the preloads of the
                        imports: the modules are files of the disk, read when they are imported
                    */
                    modulePreload: user.build?.modulePreload ?? false
                }
            };
        },

        /* import DB from "DB" isn't a package of npm: it stays an import, for nidium (as a linked module does) */
        resolveId: {
            order: "pre",
            handler(source, importer, resolving) {
                if (source === DEV_CLIENT) {
                    return DEV_CLIENT;
                }

                if (!natives.has(source)) {
                    return null;
                }

                /*
                    Rolldown leaves the require() of an external module as it is, and it throws when the application
                    runs. Not for the dev server: Vite does the same as here when it bundles the packages. (Rollup, before
                    Vite 8, gives no kind: its CommonJS plugin makes imports of them)
                */
                if (config?.command === "build" && resolving?.kind === "require-call") {
                    return REQUIRED + source;
                }

                return { id: source, external: true };
            }
        },

        /* Read here: the server only gives the files of the project */
        load(id) {
            if (id === DEV_CLIENT) {
                return readFile(DEV_CLIENT_FILE, "utf8");
            }

            if (id.startsWith(REQUIRED)) {
                const name = id.slice(REQUIRED.length);

                /* As Vite does for the dev server: what Node.js gives is the default export (require("events") is a class) */
                return `import * as all from ${JSON.stringify(name)};\n`
                    + `module.exports = ${NODE_NAMES.has(name) ? "all.default" : "{ ...all }"};\n`;
            }

            /* The server reads what is imported before it's asked: a module of nidium is given below */
            return config.command === "serve" && natives.has(id) ? "" : null;
        },

        configResolved(resolved) {
            config = resolved;

            /*
                The compiler of Vue writes the static parts of a template as HTML
                given to innerHTML (<br>, <input disabled>): nidium reads markup as
                XML. Without hoistStatic, every node is created one by one.
            */
            const vue = resolved.plugins.find((plugin) => plugin.name === "vite:vue");

            if (vue && vue.api && vue.api.options) {
                const current = vue.api.options;
                const compilerOptions = { ...(current.template?.compilerOptions || {}) };

                if (compilerOptions.hoistStatic === undefined) {
                    compilerOptions.hoistStatic = false;
                }

                vue.api.options = { ...current, template: { ...(current.template || {}), compilerOptions } };
            }
        },

        configureServer(server) {
            server.middlewares.use(async (request, response, next) => {
                const url = new URL(request.url, "http://vite");
                const pathname = decodeURIComponent(url.pathname);

                /* An import of a module of nidium, as Vite writes it: the module itself, which only nidium has */
                const native = pathname.startsWith(`${config.base}@id/`) ? pathname.slice(config.base.length + 4) : "";

                if (natives.has(native)) {
                    response.setHeader("Content-Type", "text/javascript");
                    response.end(`export * from "${native}";\nexport { default } from "${native}";\n`);
                    return;
                }

                if (!pathname.endsWith(".nml") || !pathname.startsWith(config.base)) {
                    return next();
                }

                const page = `/${pathname.slice(config.base.length).replace(/\.nml$/, ".html")}`;
                const file = path.join(config.root, page);

                if (!existsSync(file)) {
                    return next();
                }

                try {
                    const html = await server.transformIndexHtml(page, await readFile(file, "utf8"));
                    const nml = htmlToNML(html, options, (message) => config.logger.warn(`${page}: ${message}`));

                    response.setHeader("Content-Type", "application/xml; charset=utf-8");
                    response.setHeader("Cache-Control", "no-cache");
                    response.end(nml);
                } catch (error) {
                    next(error);
                }
            });

            server.httpServer?.once("listening", () => {
                /* Once Vite wrote its own addresses */
                setTimeout(() => {
                    const base = server.resolvedUrls?.local[0] ?? server.resolvedUrls?.network[0];

                    if (base === undefined) {
                        return;
                    }

                    const nml = new URL("index.nml", base).href;

                    clearTimeout(ending);

                    if (options.run) {
                        if (running === null || started !== nml) {
                            start(nml);
                        }
                    } else {
                        config.logger.info(`  nidium: ${nml}`);
                    }
                }, 0);
            });
            server.httpServer?.once("close", () => {
                ending = setTimeout(stop, 1000);
            });
        },

        /* Only for the pages of the dev server: a browser that opens them has the overlay of Vite */
        transformIndexHtml: {
            order: "post",
            handler(html, { server }) {
                return server ? [{ tag: "script", attrs: { type: "module", src: config.base + DEV_CLIENT.slice(1) },
                                   injectTo: "head-prepend" }] : undefined;
            }
        },

        generateBundle: {
            order: "post",
            handler(outputOptions, bundle) {
                for (const fileName of Object.keys(bundle)) {
                    const asset = bundle[fileName];

                    if (asset.type !== "asset" || !fileName.endsWith(".html")) {
                        continue;
                    }

                    const html = typeof asset.source == "string" ? asset.source
                                                                 : new TextDecoder().decode(asset.source);
                    const nml = htmlToNML(html, options, (message) => this.warn(`${fileName}: ${message}`));

                    this.emitFile({ type: "asset", fileName: fileName.replace(/\.html$/, ".nml"), source: nml });

                    if (!options.keepHtml) {
                        delete bundle[fileName];
                    }
                }
            }
        },

        writeBundle(outputOptions, bundle) {
            const dir = outputOptions.dir || path.dirname(outputOptions.file || "");

            written.length = 0;

            for (const fileName of Object.keys(bundle)) {
                if (fileName.endsWith(".nml")) {
                    written.push(path.resolve(dir, fileName));
                }
            }

            const nml = written.find((file) => path.basename(file) === "index.nml") || written[0];

            if (options.run && nml) {
                start(nml);
            }
        },

        closeWatcher() {
            stop();
        }
    };
}

export { htmlToNML };
