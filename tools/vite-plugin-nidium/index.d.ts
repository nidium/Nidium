import type { Plugin } from "vite";

export interface NidiumOptions {
    /** Size of the window, in points (default 1024 x 768) */
    width?: number;
    height?: number;
    /** The user can resize the window (default true) */
    resizable?: boolean;
    /** The smallest size the user can give the window, in points (default 320 x 240): what the layout needs */
    minWidth?: number;
    minHeight?: number;
    /** <identifier> of the NML file */
    identifier?: string;
    /** Title of the window, instead of the <title> of the page */
    title?: string;
    /** Keep the HTML pages next to the NML files (default false) */
    keepHtml?: boolean;
    /** Start nidium on dist/index.nml after each build (again after each one of `vite build --watch`) */
    run?: boolean;
    /** The executable of nidium for `run`: a path, or nidium.app on macOS. Default: $NIDIUM, then "nidium" */
    nidium?: string;
    /** More arguments for nidium */
    args?: string[];
}

export default function nidium(options?: NidiumOptions): Plugin;

/** The NML file of an HTML page */
export function htmlToNML(html: string, options?: NidiumOptions, warn?: (message: string) => void): string;
