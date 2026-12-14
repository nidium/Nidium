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
import { StyleEngine } from "./cascade.js";
import { Display } from "./display.js";
import { NativeDisplay } from "./display-native.js";

const profile = globalThis.__nidium__?.profile;

function timed(proto, names, label) {
    for (const name of names) {
        const method = proto[name];

        if (typeof method != "function") {
            throw new Error(`profile: ${label} has no ${name}()`);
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
    /* The styles : the rules an element matches, then the values it has */
    timed(StyleEngine.prototype, ["match"], "dom: styles, the rules that match");
    timed(StyleEngine.prototype, ["compute", "derive", "pseudoStyle"], "dom: styles, computing");
    timed(StyleEngine.prototype, ["attribute", "inserted", "removed", "text", "state", "invalidate"],
          "dom: styles, what a change touches");
    /*
        The nodes of the native engine (NIDIUM_STYLE_MATCH) are kept by what is timed above : they
        aren't timed apart, a scope around each of a million calls made everything else slower (what
        the wrappers allocate is collected in the scopes that run next).
    */
    timed(StyleEngine.prototype, ["flushStylo"], "dom: styles, Stylo styling what changed");

    /* What the display does when it's told of a change, which the engine does first */
    timed(Display.prototype, ["inserted", "removed", "text", "attribute", "control", "frame"],
          "dom: display, told of a change");

    /* The display : once a frame before the layout (flush), and after it (place) */
    timed(Display.prototype, ["flush"], "dom: flush, the rest");
    timed(Display.prototype, ["update", "adjust", "createBox", "layout", "drop", "forget"],
          "dom: boxes (a style given to a canvas)");
    timed(Display.prototype, ["syncChildren", "order", "restructure"], "dom: the order of the canvases");
    timed(Display.prototype, ["collect", "endRun", "build", "settle"], "dom: text (runs and paragraphs)");
    timed(Display.prototype, ["place"], "dom: place (after the layout)");
    timed(Display.prototype, ["clampScroll", "scrollPass", "showBar", "fadeBars"], "dom: scrolling");
    timed(Display.prototype, ["paint", "paintRun", "paintViewport", "paintField"], "dom: paint");
    timed(Display.prototype, ["mouse", "updateCursor"], "dom: mouse events");

    /* NIDIUM_DISPLAY=native : what is left to JS of the display */
    timed(NativeDisplay.prototype, ["inserted", "removed", "text"], "dom: display, told of a change");
    timed(NativeDisplay.prototype, ["flush"], "dom: flush, the rest");
    timed(NativeDisplay.prototype, ["style"], "dom: boxes (a style given to a node)");

}
