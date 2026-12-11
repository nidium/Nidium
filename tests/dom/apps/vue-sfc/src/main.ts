/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/* Single file components of Vue (<template>, <script setup lang="ts">, <style scoped>), built by Vite */
import { createApp, type App as VueApp } from "vue";

import { drive } from "../../drive.js";
import App from "./App.vue";

drive("vue-sfc", async () => {
    let app: VueApp;

    return {
        mount(container) {
            app = createApp(App);
            app.mount(container);
        },
        unmount() {
            app.unmount();
        }
    };
});
