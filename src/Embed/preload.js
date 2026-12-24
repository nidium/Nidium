/*
   Copyright 2017 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The first module of an application (NML::loadDefaultItems()), before the
    scripts of its <assets>.

    The document is the one of the web (src/Embed/dom), filled with the
    <layout> of the NML file once the assets are loaded. <application dom="none">
    gives none: the document of nidium alone, with a canvas that fills the
    window (document.canvas), for what draws its canvases itself.
*/

/* What the window has whatever the document is : events, navigator... */
import "./dom/index.js";
import * as standard from "./dom/standard.js";

import "./additions/animate.js";
import "./additions/Context.js";
import "./additions/HTTP.js";
import "./additions/fetch.js";
import "./additions/WebSocket.js";
import "./additions/console.js";

let standardDocument = null;

/*
    The assets are loaded : the layout is made (NML::onAssetsBlockReady()), then the module scripts of
    <assets> run, as the deferred scripts of HTML do, then the document is loaded
*/
Object.defineProperty(window, "_onready", {
    configurable: false,
    writable: false,
    value: function(lst) {
        if (standardDocument !== null) {
            standardDocument.ready(lst);
        }
    }
});

Object.defineProperty(window, "_onloaded", {
    configurable: false,
    writable: false,
    value: function() {
        if (standardDocument !== null) {
            /* Fires "ready" itself, as an event of the DOM */
            standardDocument.loaded();
            return;
        }

        document.readyState = "complete";

        window.emit("ready", {});
    }
});

/* A canvas of the size of the window, which follows it : what an application without DOM draws in */
function bare() {
    /* No size of its own : its four edges give it the one of the window, whatever it becomes */
    const root = new Canvas();

    root.position = "absolute";
    root.left = 0;
    root.top = 0;
    root.right = 0;
    root.bottom = 0;

    document.addToRootCanvas(root);
    document.readyState = "loading";

    Object.defineProperty(document, "canvas", {
        enumerable: false, configurable: false, writable: false, value: root
    });
}

/* Called by NML.cpp once this module ran, with the attributes of <application> */
Object.defineProperty(globalThis, "__nidiumPreload", {
    configurable: false,
    writable: false,
    enumerable: false,
    value: function(options, lst) {
        if (options.dom == "none") {
            bare();
            return;
        }

        standardDocument = standard;
        standardDocument.install();
    }
});
