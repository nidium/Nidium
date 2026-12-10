/*
 * Copyright 2017 Nidium Inc. All rights reserved.
 * Use of this source code is governed by a MIT license
 * that can be found in the LICENSE file.
 */

/**
 * Defer creation of the layout once all assets are ready
 */
document.readyState = "loading";

/* <application dom="standard"> : the document is the one of src/Embed/dom */
let standardDocument = null;

Object.defineProperty(window, "_onready", {
    configurable: false,
    writable: false,
    value: function(lst) {
        if (standardDocument !== null) {
            /* Fires "ready" itself, as an event of the DOM */
            standardDocument.ready(lst);
            return;
        }

        document.canvas.inject(lst);
        document.readyState = "complete";

        window.emit("ready", {});
    }
});

/*
    What the window has whatever the document is : events, navigator...
*/
require("./dom/index.js");

/*
 * Preload and class extends
 */
function __nidiumPreload(options, lst) {
    if (options.dom == "standard") {
        /* Neither the elements of the framework nor its components : they need its document */
        standardDocument = require("./dom/standard.js");
        standardDocument.install();

        load("embed://additions/Context.js");
        load("embed://additions/HTTP.js");
        load("embed://additions/console.js");

        return;
    }

    /*
        Load document.js first because it create document.canvas object
    */
    load("embed://additions/document.js");

    if (options.html5) load("embed://html5.js");
    if (options.debug) {
        console.log("[Remote Debug] loading");
        const rdebug = require("RemoteDebug");
        rdebug.run();
    }

    /**
     * Additions
     */
    load("embed://additions/Canvas.js");
    load("embed://additions/Context.js");
    load("embed://additions/NML.js");
    load("embed://additions/HTTP.js");
    load("embed://additions/console.js");
    load("embed://additions/window.js");

    /*
     * Native UI Controls and NML tags
     */
    load("embed://framework/index.js");
}
