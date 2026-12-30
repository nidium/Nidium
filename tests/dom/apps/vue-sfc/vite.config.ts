import { defineConfig } from "vite";
import vue from "@vitejs/plugin-vue";
import nidium from "@nidium/vite-plugin";

export default defineConfig({
    plugins: [vue(), nidium({ width: 480, height: 640, resizable: false })]
});
