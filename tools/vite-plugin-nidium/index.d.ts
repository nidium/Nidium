import type { Plugin } from "vite";

export interface NidiumDocument {
    /** Without its dot: "notes" */
    extension: string;
    /** What the Finder calls these files (default: the name of the application, then "Document") */
    name?: string;
    /** Their icon, a file of public/ (default: macOS makes one from the icon of the application) */
    icon?: string;
    /** The type of the file when it isn't the application's own: "public.png" */
    type?: string;
}

export interface NidiumOptions {
    /** Size of the window, in points (default 1024 x 768) */
    width?: number;
    height?: number;
    /** The user can resize the window (default true) */
    resizable?: boolean;
    /** The smallest size the user can give the window, in points (default 320 x 240): what the layout needs */
    minWidth?: number;
    minHeight?: number;
    /**
     * Where the screen turns (a phone): the only way the window does. Without it, both. On a screen
     * smaller than minWidth x minHeight the window is scaled down to fit.
     */
    orientation?: "landscape" | "portrait";
    /**
     * "hidden": the window has no title bar, the page fills it and the buttons of the system stay over it
     * (macOS). The window is then moved from what has `app-region: drag` in CSS.
     */
    titleBar?: "hidden";
    /** With `titleBar: "hidden"`: the left of the first button of the window and their top, in points */
    windowButtons?: [x: number, y: number];
    /** "square": the corners of the window aren't rounded (macOS) */
    corners?: "square";
    /**
     * The native modules linked into the application (NIDIUM_MODULES of the build of nidium): their names stay
     * imports for nidium (import greeter from "greeter"), as the ones of nidium (VM, DB) do
     */
    nativeModules?: string[];
    /** <identifier> of the NML file */
    identifier?: string;
    /** <icon> of the NML file, a file of public/ (default "icon.png", if it's there) */
    icon?: string;
    /** The files the application opens, one <document> of the NML file each: `nidium build` declares them to macOS */
    documents?: NidiumDocument[];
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
