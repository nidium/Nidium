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
        import nidium from "vite-plugin-nidium";

        export default defineConfig({
            plugins: [vue(), nidium({ width: 800, height: 600 })]
        });

    `vite build` then writes dist/index.nml: `nidium dist/index.nml`. With
    `run: true`, the build starts nidium itself, and `vite build --watch`
    starts it again after each build.
*/

import { spawn } from "node:child_process";
import { existsSync, statSync } from "node:fs";
import path from "node:path";

import { htmlToNML } from "./html.js";

/* The modules of nidium itself (JSModuleLoader::RegisterNative()): nidium gives them when the application runs */
const NATIVE_MODULES = new Set(["OS", "VM", "DB"]);

/* The executable: the option, $NIDIUM, or "nidium" of the PATH. The bundle of macOS has it inside */
function executable(option) {
    let file = option || process.env.NIDIUM || "nidium";

    if (file.endsWith(".app") && existsSync(file) && statSync(file).isDirectory()) {
        file = path.join(file, "Contents", "MacOS", "nidium");
    }

    return file;
}

export default function nidium(options = {}) {
    /* And the native modules linked into the application (nativeModules: ["greeter"]) */
    const natives = new Set([...NATIVE_MODULES, ...(options.nativeModules || [])]);

    let config = null;
    let running = null;
    const written = [];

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

    function start() {
        const nml = written.find((file) => path.basename(file) === "index.nml") || written[0];

        if (!nml) {
            return;
        }

        stop();
        watchExit();

        const file = executable(options.nidium);

        config.logger.info(`nidium: ${file} ${path.relative(process.cwd(), nml)}`);

        const child = spawn(file, [nml, ...(options.args || [])], { stdio: "inherit" });

        child.on("error", (error) => {
            config.logger.error(`nidium: ${error.message} (set the "nidium" option or $NIDIUM)`);
        });
        child.on("exit", () => {
            if (running === child) {
                running = null;
            }
        });

        running = child;
    }

    return {
        name: "vite-plugin-nidium",
        enforce: "post",
        apply: "build",

        config(user) {
            return {
                /* The files are found next to the NML file, not at the root of a server */
                base: user.base ?? "./",
                build: {
                    /* SpiderMonkey has all of it */
                    target: user.build?.target ?? "esnext",
                    /*
                        The polyfill of <link rel="modulepreload"> and the preloads of the
                        imports: the modules are files of the disk, read when they are imported
                    */
                    modulePreload: user.build?.modulePreload ?? false
                }
            };
        },

        /* import OS from "OS" isn't a package of npm: it stays an import, for nidium (as a linked module does) */
        resolveId: {
            order: "pre",
            handler(source) {
                return natives.has(source) ? { id: source, external: true } : null;
            }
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

            if (options.run) {
                start();
            }
        },

        closeWatcher() {
            stop();
        }
    };
}

export { htmlToNML };
