/*
    Types of the modules of nidium an application imports by their name. In tsconfig.json:

        "compilerOptions": { "types": ["vite/client", "@nidium/vite-plugin/client"] }
*/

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
