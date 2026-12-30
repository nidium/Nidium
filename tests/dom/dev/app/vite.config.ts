import { defineConfig } from "vite";
import vue from "@vitejs/plugin-vue";
import nidium from "@nidium/vite-plugin";

export default defineConfig({
    plugins: [vue(), nidium({ width: 400, height: 300, run: true, args: ["-ApplePersistenceIgnoreState", "YES"] })]
});
