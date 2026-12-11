import { defineConfig } from "vite";
import nidium from "vite-plugin-nidium";

/* React with JSX, written in TypeScript: Vite compiles it, nothing more is needed */
export default defineConfig({
    plugins: [nidium({ width: 480, height: 640, resizable: false })]
});
