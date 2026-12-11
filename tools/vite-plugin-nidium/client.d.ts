/*
    Types of the modules of nidium an application imports by their name. In tsconfig.json:

        "compilerOptions": { "types": ["vite/client", "vite-plugin-nidium/client"] }
*/

declare module "OS" {
    /** "mac", "linux"... */
    export const platform: string;
    /** The language of the user, a tag of BCP 47 ("fr-FR"). Not in the server */
    export const language: string;

    const OS: { readonly platform: string; readonly language: string };
    export default OS;
}

declare module "DB" {
    /** A LevelDB database: "private://name" is in the cache of the application */
    export default class DB {
        constructor(path: string);
        /** The value is copied as structured clone does */
        set(key: string, value: unknown): void;
        get(key: string): unknown;
        delete(key: string): void;
        close(): void;
        drop(): void;
    }
}

declare module "VM" {
    export interface RunOptions {
        scope?: object;
        sandbox?: object;
        filename?: string;
        lineOffset?: number;
        debugger?: boolean;
    }

    /** Runs code, in a sandbox when one is given: the completion value */
    export function run(source: string | ArrayBuffer, options?: RunOptions): unknown;

    const VM: { run: typeof run };
    export default VM;
}
