/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The images of a document (<img>, background-image) : each URL is loaded
    once, with the Image class of nidium, and kept while something uses it (and
    the last ones a while longer : what leaves a page often comes back).
    One that failed isn't kept : what asks for it again loads it again.
*/

/* The class of nidium : a standard application may define another "Image" */
const NativeImage = typeof Image == "function" ? Image : null;

const LOADING = 0, READY = 1, FAILED = 2;

/* url => { url, state, image, width, height, waiting } while it loads, then a WeakRef to it : its users have it */
const cache = new Map();
const forgotten = new FinalizationRegistry(({ url, ref }) => {
    if (cache.get(url) === ref) {
        cache.delete(url);
    }
});

/* The last ones that were asked, the oldest first */
const RECENT = 100;
const recent = new Set();

function keep(entry) {
    recent.delete(entry);
    recent.add(entry);

    if (recent.size > RECENT) {
        recent.delete(recent.values().next().value);
    }
}

/*
    The image at |url| (absolute) : an entry whose |state| tells where it is.
    |changed| is called, once, when it's loaded or when it failed, unless it
    already is.
*/
function get(url, changed = null) {
    const known = cache.get(url);
    let entry = known instanceof WeakRef ? known.deref() : known;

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

                /*
                    The network may only have been away : the elements that
                    have this entry keep it as failed, the next one that
                    names the URL asks for it again.
                */
                if (state === FAILED && cache.get(url) === entry) {
                    cache.delete(url);
                    recent.delete(entry);
                }

                if (state === READY) {
                    entry.image = image;
                    entry.width = image.width;
                    entry.height = image.height;

                    const ref = new WeakRef(entry);

                    cache.set(url, ref);
                    forgotten.register(entry, { url, ref });
                }

                for (const callback of waiting) {
                    callback(entry);
                }
            };

            image.addEventListener("load", () => done(READY));
            image.addEventListener("error", () => done(FAILED));

            try {
                if (/^data:/i.test(url)) {
                    /* The file is in the URL : the Image of nidium takes its bytes */
                    image.src = dataBytes(url).buffer;
                } else {
                    image.src = url;
                }
            } catch (e) {
                done(FAILED);
            }
        }
    }

    /* What an <svg> draws is a data: URL, which is another one each time it changes */
    if (entry.state !== FAILED && !/^data:/i.test(url)) {
        keep(entry);
    }

    if (changed !== null && entry.state === LOADING) {
        entry.waiting.push(changed);
    }

    return entry;
}

/*
    The bytes of a data: URL (what canvas.toDataURL() gives) : in base64, or as text with what isn't
    ASCII in percents. Throws when it's neither.
*/
function dataBytes(url) {
    const comma = url.indexOf(",");

    if (comma < 0) {
        throw new TypeError("Not a data: URL");
    }

    const body = decodeURIComponent(url.slice(comma + 1));

    if (!/;\s*base64\s*$/i.test(url.slice(5, comma))) {
        return new TextEncoder().encode(body);
    }

    const binary = atob(body), bytes = new Uint8Array(binary.length);

    for (let i = 0; i < binary.length; i++) {
        bytes[i] = binary.charCodeAt(i);
    }

    return bytes;
}

const available = NativeImage !== null;

export { get, available, LOADING, READY, FAILED };
