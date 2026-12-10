/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The images of a document (<img>, background-image) : each URL is loaded
    once, with the Image class of nidium, and kept while something uses it.
*/

/* The class of nidium : a standard application may define another "Image" */
const NativeImage = typeof Image == "function" ? Image : null;

const LOADING = 0, READY = 1, FAILED = 2;

/* url => { url, state, image, width, height, waiting } */
const cache = new Map();

/*
    The image at |url| (absolute) : an entry whose |state| tells where it is.
    |changed| is called, once, when it's loaded or when it failed, unless it
    already is.
*/
function get(url, changed = null) {
    let entry = cache.get(url);

    if (entry === undefined) {
        entry = { url, state: LOADING, image: null, width: 0, height: 0, waiting: [] };
        cache.set(url, entry);

        if (NativeImage === null) {
            entry.state = FAILED;
        } else {
            const image = new NativeImage();
            const done = (state) => {
                const waiting = entry.waiting;

                entry.state = state;
                entry.waiting = [];

                if (state === READY) {
                    entry.image = image;
                    entry.width = image.width;
                    entry.height = image.height;
                }

                for (const callback of waiting) {
                    callback(entry);
                }
            };

            image.addEventListener("load", () => done(READY));
            image.addEventListener("error", () => done(FAILED));

            try {
                image.src = url;
            } catch (e) {
                done(FAILED);
            }
        }
    }

    if (changed !== null && entry.state === LOADING) {
        entry.waiting.push(changed);
    }

    return entry;
}

/* Forgets the images : the ones that changed on disk are read again */
function clear() {
    cache.clear();
}

module.exports = { get, clear, available: NativeImage !== null, LOADING, READY, FAILED };
