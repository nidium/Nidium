/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What the DOM costs, by what it does : with NIDIUM_NATIVE_PROFILE in the environment, the
    functions below are rows of the table nidium prints (Binding/NativeProfile.h), next to the
    natives they call and to the frame they run in. Each row has its self time : what the
    function did without what it called that has a row too.

    Nothing is wrapped without the variable : the DOM runs as it is written.
*/
import { Display } from "./display.js";

const profile = globalThis.__nidium__?.profile;

function timed(proto, names, label) {
    for (const name of names) {
        const method = proto[name];

        if (typeof method != "function") {
            /* The application goes on : it runs as without a profile */
            console.log(`profile: ${label} has no ${name}(), see profile.js`);
            continue;
        }

        proto[name] = function() {
            profile.begin(label);

            try {
                return method.apply(this, arguments);
            } finally {
                profile.end();
            }
        };
    }
}

if (profile?.enabled) {
    /* What the display does when it's told of a change : what nidium is told */
    timed(Display.prototype, ["inserted", "removed", "text", "attribute", "state", "control", "frame"],
          "dom: display, told of a change");

    /* The display : once a frame before the layout (flush), and after it (place) */
    timed(Display.prototype, ["flush", "place"], "dom: flush and place");
    timed(Display.prototype, ["settleStyles", "stylesChanged"], "dom: styles that changed");
    timed(Display.prototype, ["loadPicture", "showImage", "showVector"], "dom: pictures");
    timed(Display.prototype, ["scriptBox", "createBox", "refresh"], "dom: the boxes that are drawn by a script");
    timed(Display.prototype, ["scrollPass"], "dom: scrolling");
    timed(Display.prototype, ["paint", "paintViewport", "paintField"], "dom: paint");
    timed(Display.prototype, ["mouse", "updateCursor"], "dom: mouse events");
}
