import { defineConfig } from "vite";
import nidium from "@nidium/vite-plugin";

/* React with JSX, written in TypeScript: Vite compiles it, nothing more is needed */
export default defineConfig({
    plugins: [nidium({ width: 480, height: 640, resizable: false })]
});
