/**
 * Copyright 2017 Nidium Inc. All rights reserved.
 * Use of this source code is governed by a MIT license
 * that can be found in the LICENSE file.
 */

{
    const Elements = require("Elements");
    const { StyleContainer, ElementStyle } = require("ElementsStyles");

    Elements.canvas = class extends Elements.Element {
        constructor(attributes) {
            super(attributes);

            /* Drawn by the application, whenever it wants : it keeps its pixels */
            this.ownSurface = true;
        }

        onpaint() {}
    }

    ElementStyle.Inherit(Elements.canvas);
}