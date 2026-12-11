/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    <video> and <audio> : the media elements of HTML over the player of nidium.

    A <video> has a Video of nidium, which draws its frames on a canvas the
    element owns (a bitmap that has the size of the video : what displays the
    document draws it in the box, and it's what drawImage() is given). An
    <audio> has a source node of the audio graph of nidium. The sound of both
    goes to the output through a gain node, which is the volume of the element.

    What isn't there : controls, playbackRate, <source> and <track>, and the
    data comes as nidium reads it (no "progress", nothing about the network).
*/

import DOMException from "./DOMException.js";
import * as events from "./events.js";
import * as tree from "./tree.js";
import * as images from "./images.js";

const { finishInterface } = events;
const { s_Doc, s_AttrChanged, s_Removed, s_Observer } = tree.symbols;
const { getAttr, isConnected } = tree.internals;

/* The classes of nidium : a standard application has another "Audio" */
const NativeVideo = typeof Video == "function" ? Video : null;
const NativeCanvas = typeof Canvas == "function" ? Canvas : null;
const NativeAudio = typeof Audio != "undefined" && Audio !== null && typeof Audio.getContext == "function" ? Audio : null;

const HAVE_NOTHING = 0, HAVE_METADATA = 1, HAVE_CURRENT_DATA = 2, HAVE_FUTURE_DATA = 3, HAVE_ENOUGH_DATA = 4;
const NETWORK_EMPTY = 0, NETWORK_IDLE = 1, NETWORK_LOADING = 2, NETWORK_NO_SOURCE = 3;
const MEDIA_ERR_DECODE = 3, MEDIA_ERR_SRC_NOT_SUPPORTED = 4;

/* The error of nidium that only says a seek failed (AV::ERR_SEEKING) */
const ERR_SEEKING = 12;

/* What an element is, behind it */
const s_Media = Symbol("media");

/* {{{ MediaError, TimeRanges */
const s_Code = Symbol("code");
const s_Message = Symbol("message");
const s_Ranges = Symbol("ranges");

class MediaError {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get code() {
        return this[s_Code];
    }

    get message() {
        return this[s_Message];
    }
}

function createError(code, message) {
    const error = Object.create(MediaError.prototype);

    error[s_Code] = code;
    error[s_Message] = message;

    return error;
}

class TimeRanges {
    constructor() {
        throw new TypeError("Illegal constructor");
    }

    get length() {
        return this[s_Ranges].length;
    }

    start(index) {
        return rangeOf(this, index)[0];
    }

    end(index) {
        return rangeOf(this, index)[1];
    }
}

function rangeOf(ranges, index) {
    const list = ranges[s_Ranges];

    index = Number(index) >>> 0;

    if (index >= list.length) {
        throw new DOMException("There is no such range", "IndexSizeError");
    }

    return list[index];
}

function createRanges(list) {
    const ranges = Object.create(TimeRanges.prototype);

    ranges[s_Ranges] = list;

    return ranges;
}

function constants(cls, values) {
    for (const name of Object.keys(values)) {
        const descriptor = { value: values[name], enumerable: true };

        Object.defineProperty(cls, name, descriptor);
        Object.defineProperty(cls.prototype, name, descriptor);
    }
}

constants(MediaError, { MEDIA_ERR_ABORTED: 1, MEDIA_ERR_NETWORK: 2, MEDIA_ERR_DECODE, MEDIA_ERR_SRC_NOT_SUPPORTED });
finishInterface(MediaError, "MediaError");
finishInterface(TimeRanges, "TimeRanges");
/* }}} */

/* {{{ The sound */
/* The graph of nidium and its output, once an element needs them : null when there is no output */
let graph;

function graphOf() {
    if (graph === undefined) {
        graph = null;

        if (NativeAudio !== null) {
            try {
                const dsp = NativeAudio.getContext();

                if (dsp) {
                    graph = { dsp, target: dsp.createNode("target", 2, 0) };
                }
            } catch (e) {
                graph = null;
            }
        }
    }

    return graph;
}

/* What is heard of an element : its volume, nothing when it's muted */
function level(media) {
    if (media.gain !== null) {
        media.gain.set("gain", media.muted ? 0 : media.volume);
    }
}

/* The sound of the player goes to the output, through a gain node */
function wire(media) {
    const output = graphOf();

    if (output === null || media.player === null) {
        return;
    }

    try {
        const node = media.video ? media.player.getAudioNode() : media.player;

        if (!node || !node.output || node.output.length === 0) {
            /* A video without sound */
            return;
        }

        const gain = output.dsp.createNode("gain", 2, 2);

        media.node = node;
        media.gain = gain;
        level(media);

        for (let i = 0; i < 2; i++) {
            /* A single channel is heard on both sides */
            output.dsp.connect(node.output[Math.min(i, node.output.length - 1)], gain.input[i]);
            output.dsp.connect(gain.output[i], output.target.input[i]);
        }
    } catch (e) {
        /* It plays without sound */
    }
}

function unwire(media) {
    const output = graphOf();

    if (output !== null && media.gain !== null) {
        try {
            for (let i = 0; i < 2; i++) {
                output.dsp.disconnect(media.node.output[Math.min(i, media.node.output.length - 1)], media.gain.input[i]);
                output.dsp.disconnect(media.gain.output[i], output.target.input[i]);
            }
        } catch (e) {
            /* The nodes go with the player anyway */
        }
    }

    media.node = null;
    media.gain = null;
}
/* }}} */

/* {{{ Events */
/*
    The events of an element are fired later, in the order they were asked,
    as the tasks of HTML are : what a script does after play() or after it
    sets "src" comes before them. A task is the name of an event or a function.
*/
function later(media, task) {
    media.tasks.push(task);

    if (media.tasks.length === 1) {
        queueMicrotask(() => {
            const tasks = media.tasks;

            media.tasks = [];

            for (const task of tasks) {
                if (typeof task == "string") {
                    events.fire(media.element, new events.Event(task));
                } else {
                    task();
                }
            }
        });
    }
}

/* What displays the document is told : the size of the picture may have changed */
function changed(media) {
    const observer = media.element[s_Doc][s_Observer];

    if (observer !== null && observer !== undefined && observer.control !== undefined) {
        observer.control(media.element);
    }
}

/* Another picture, of the same size */
function repaint(media) {
    const observer = media.element[s_Doc][s_Observer];

    if (observer !== null && observer !== undefined && observer.frame !== undefined) {
        observer.frame(media.element);
    }
}

/* The promises of play() : fulfilled once it plays, rejected when it won't */
function settle(media) {
    const waiting = media.waiting;

    if (waiting.length > 0) {
        media.waiting = [];
        later(media, () => {
            for (const promise of waiting) {
                promise.resolve();
            }
        });
    }
}

function rejectAll(media, name, message) {
    const waiting = media.waiting;

    if (waiting.length > 0) {
        media.waiting = [];
        later(media, () => {
            for (const promise of waiting) {
                promise.reject(new DOMException(message, name));
            }
        });
    }
}
/* }}} */

/* {{{ The player */
/*
    The elements that play (or will, once they are loaded) : they are heard
    whether a script still refers to them or not, as new Audio(url).play().
    The others go with what they have of nidium when nothing refers to them.
*/
const active = new Set();

function hold(media) {
    if (!media.paused && media.network !== NETWORK_EMPTY && media.error === null) {
        active.add(media.element);
    } else {
        active.delete(media.element);
    }
}

function startTimer(media) {
    if (media.timer === null) {
        media.timer = setInterval(() => later(media, "timeupdate"), 250);
    }
}

function stopTimer(media) {
    if (media.timer !== null) {
        clearInterval(media.timer);
        media.timer = null;
    }
}

/* Closes what is played : the element is as it was before anything was loaded */
function release(media) {
    const player = media.player;

    media.generation++;
    stopTimer(media);

    if (player !== null) {
        unwire(media);
        media.player = null;

        if (media.video) {
            /* What getVideoPlaybackQuality() counts is the element's */
            media.shownBefore += player.shownFrames;
            media.droppedBefore += player.droppedFrames;
        }

        try {
            player.close();
        } catch (e) {
            /* Already closed */
        }
    }

    media.surface = null;
    media.shown = false;
    media.width = media.height = 0;
    media.duration = NaN;
    media.ready = HAVE_NOTHING;
    media.seeking = false;
    media.seekBusy = false;
    media.seekNext = null;
    media.ended = false;
    media.startTime = 0;
    media.at = media.video ? null : 0;
    media.showPoster = true;
}

/* The source can't be played */
function failed(media) {
    release(media);
    media.error = createError(MEDIA_ERR_SRC_NOT_SUPPORTED, "The source can't be played");
    media.network = NETWORK_NO_SOURCE;
    later(media, "error");
    rejectAll(media, "NotSupportedError", "The source can't be played");
    hold(media);
    changed(media);
}

/* The load algorithm of HTML : what was played is dropped, then what "src" names is opened */
function load(media) {
    const element = media.element;
    const had = media.network !== NETWORK_EMPTY;

    rejectAll(media, "AbortError", "Another source is loaded");

    if (media.network === NETWORK_LOADING || media.network === NETWORK_IDLE) {
        later(media, "abort");
    }

    release(media);

    if (had) {
        media.network = NETWORK_EMPTY;
        media.paused = true;
        later(media, "emptied");
    }

    media.error = null;
    media.autoplaying = true;
    media.url = "";
    hold(media);
    changed(media);

    const src = getAttr(element, "src");

    if (src === null) {
        /* Nothing to play */
        return;
    }

    const generation = media.generation;

    media.network = NETWORK_LOADING;
    later(media, "loadstart");

    /* Once the script that asked is done : "src" may be set again */
    queueMicrotask(() => {
        if (generation !== media.generation) {
            return;
        }

        const url = src === "" ? null : URL.parse(src, element.baseURI);

        if (url === null) {
            failed(media);
        } else {
            media.url = url.href;
            /* The files are opened by their path : the player of nidium doesn't take their URL */
            open(media, url.protocol === "file:" ? decodeURIComponent(url.pathname) : url.href);
        }
    });
}

function open(media, url) {
    let player = null;

    try {
        if (media.video) {
            if (NativeVideo !== null && NativeCanvas !== null) {
                /* What the video draws on : it gets the size of the video once it's known */
                const surface = new NativeCanvas(2, 2);

                surface.setSurfaceSize(2, 2);
                surface.getContext("2d");
                player = new NativeVideo(surface);
                media.surface = surface;
            }
        } else {
            const output = graphOf();

            if (output !== null) {
                player = output.dsp.createNode("source", 0, 2);
            }
        }
    } catch (e) {
        player = null;
    }

    if (player === null) {
        failed(media);
        return;
    }

    /* The events of a player that was replaced since aren't the ones of the element anymore */
    const on = (name, callback) => player.addEventListener(name, (event) => {
        if (media.player === player) {
            callback(media, event);
        }
    });

    media.player = player;

    on("ready", ready);
    on("error", failure);
    on("end", finished);
    on("seek", sought);

    if (media.video) {
        on("frame", frame);
    }

    try {
        player.open(url);
    } catch (e) {
        failed(media);
    }
}

/* It should be playing : it does once it's loaded */
function wanted(media) {
    return !media.paused || (media.autoplaying && getAttr(media.element, "autoplay") !== null);
}

/* The file is opened : its duration and its size are known */
function ready(media) {
    const player = media.player;
    const duration = Number(player.duration);

    if (media.ready !== HAVE_NOTHING) {
        return;
    }

    media.duration = duration > 0 ? duration : Infinity;

    if (media.video) {
        const width = Number(player.width), height = Number(player.height);

        if (width > 0 && height > 0) {
            media.width = width;
            media.height = height;
            media.surface.setSurfaceSize(width, height);
            player.setSize(width, height);
        }
    }

    wire(media);

    media.ready = HAVE_METADATA;
    later(media, "durationchange");

    if (media.video) {
        later(media, "resize");
    }

    later(media, "loadedmetadata");
    changed(media);

    if (media.startTime > 0) {
        /* A time that was set before there was something to seek in */
        const time = media.startTime;

        media.startTime = 0;
        seek(media, time);
    }

    if (!media.video) {
        enough(media);
    } else if (wanted(media)) {
        /* enough() is for its first picture */
        player.play();
    } else {
        /* Its first picture, without playing */
        player.nextFrame();
    }
}

/* There is something to play from where it is */
function enough(media) {
    if (media.ready >= HAVE_ENOUGH_DATA) {
        return;
    }

    media.ready = HAVE_ENOUGH_DATA;
    media.network = NETWORK_IDLE;
    later(media, "loadeddata");
    later(media, "canplay");
    later(media, "canplaythrough");

    if (media.paused && wanted(media)) {
        media.paused = false;
        media.showPoster = false;
        later(media, "play");
    }

    if (!media.paused) {
        playing(media);
    }
}

/* It plays from now on */
function playing(media) {
    later(media, "playing");
    settle(media);
    hold(media);
    startTimer(media);

    try {
        media.player.play();
    } catch (e) {
        /* Closed */
    }
}

/* A picture of the video was drawn on its canvas */
function frame(media) {
    if (!media.shown) {
        media.shown = true;

        if (media.ready >= HAVE_METADATA) {
            enough(media);
        }
    }

    repaint(media);
}

/* The end of the file */
function finished(media) {
    if (!media.video) {
        /* nidium stopped the source, which goes back to its start : nothing can be asked until it's there */
        media.seekBusy = true;
    }

    if (media.ready < HAVE_METADATA || media.paused) {
        return;
    }

    if (getAttr(media.element, "loop") !== null) {
        /* Again from the start */
        seek(media, 0);

        if (!media.video) {
            media.player.play();
        }

        return;
    }

    if (media.video) {
        /* The video of nidium still plays, with nothing to show */
        media.player.pause();
    }

    media.ended = true;
    media.paused = true;
    stopTimer(media);
    hold(media);
    later(media, "timeupdate");
    later(media, "pause");
    later(media, "ended");
}

function failure(media, event) {
    const code = event !== null && typeof event == "object" ? event.errorCode : undefined;

    if (media.ready === HAVE_NOTHING) {
        failed(media);
        return;
    }

    if (code === ERR_SEEKING) {
        /* The seek event that follows ends it */
        return;
    }

    media.error = createError(MEDIA_ERR_DECODE, event && event.error ? String(event.error) : "The media can't be decoded");
    media.paused = true;
    stopTimer(media);
    later(media, "error");
    rejectAll(media, "AbortError", "The media can't be decoded");
    hold(media);

    try {
        media.player.pause();
    } catch (e) {
        /* Closed */
    }
}

/* Where it is, in seconds */
function position(media) {
    if (media.player === null || media.ready < HAVE_METADATA) {
        return media.startTime;
    }

    if (media.seeking) {
        return media.seekTo;
    }

    if (media.ended && Number.isFinite(media.duration)) {
        return media.duration;
    }

    if (media.paused && media.at !== null) {
        /*
            Where it was paused, or the time it was sent to : the clock of a source of nidium is an
            estimate that moves a little even when nothing plays, and its video shows a picture that
            is a few of them before the time asked (none in the last ones of a file).
        */
        return media.at;
    }

    const at = Number(media.player.position);

    return Number.isFinite(at) ? Math.max(Math.min(at, media.duration), 0) : 0;
}

/*
    nidium takes one seek at a time and tells when it's done (its "seek"
    event) : the ones asked meanwhile are replaced by the last one.
*/
function seek(media, time) {
    if (media.ready < HAVE_METADATA) {
        media.startTime = time;
        return;
    }

    time = Math.max(Number.isFinite(media.duration) ? Math.min(time, media.duration) : time, 0);

    media.seeking = true;
    media.seekTo = time;
    media.ended = false;
    media.showPoster = false;
    later(media, "seeking");

    if (media.seekBusy) {
        media.seekNext = time;
    } else {
        media.seekBusy = true;
        media.seekNext = null;
        media.player.position = time;
    }
}

function sought(media) {
    if (!media.seekBusy) {
        return;
    }

    if (media.seekNext !== null) {
        const time = media.seekNext;

        media.seekNext = null;
        media.player.position = time;

        return;
    }

    media.seekBusy = false;

    if (media.seeking) {
        media.seeking = false;
        media.at = media.seekTo;
        later(media, "timeupdate");
        later(media, "seeked");
    }
}

function pause(media) {
    media.autoplaying = false;

    if (media.paused) {
        return;
    }

    /* Where it stays */
    media.at = position(media);
    media.paused = true;
    stopTimer(media);
    hold(media);
    later(media, "timeupdate");
    later(media, "pause");
    rejectAll(media, "AbortError", "It was paused");

    if (media.player !== null) {
        try {
            media.player.pause();
        } catch (e) {
            /* Closed */
        }
    }
}
/* }}} */

/* {{{ The poster of a <video> */
function loadPoster(media) {
    const src = getAttr(media.element, "poster");
    const url = src === null || src === "" ? null : URL.parse(src, media.element.baseURI);

    if (url === null || !images.available) {
        if (media.poster !== null) {
            media.poster = null;
            changed(media);
        }

        return;
    }

    const done = (entry) => {
        if (media.poster === entry) {
            changed(media);
        }
    };

    media.poster = images.get(url.href, done);

    if (media.poster.state !== images.LOADING) {
        changed(media);
    }
}

/*
    What a <video> shows : { image, width, height }, or null when it has
    nothing. Its poster until it's played or sought, the picture where it is
    after, on the canvas the video of nidium draws on.
*/
function pictureOf(element) {
    const media = element[s_Media];

    if (media === undefined || !media.video) {
        return null;
    }

    const poster = media.poster !== null && media.poster.state === images.READY ? media.poster : null;

    if (media.shown && (!media.showPoster || poster === null)) {
        return { image: media.surface, width: media.width, height: media.height };
    }

    return poster;
}

/* The size a <video> has by itself : the one of the video, of its poster before it's known, null without any */
function sizeOf(element) {
    const media = element[s_Media];

    if (media === undefined || !media.video) {
        return null;
    }

    if (media.ready >= HAVE_METADATA && media.width > 0) {
        return [media.width, media.height];
    }

    if (media.poster !== null && media.poster.state === images.READY) {
        return [media.poster.width, media.poster.height];
    }

    return null;
}

/* What a context of nidium draws for a <video> : its canvas, undefined before it has a picture */
function sourceOf(element) {
    const media = element[s_Media];

    return media !== undefined && media.shown ? media.surface : undefined;
}
/* }}} */

/* {{{ The elements */
/* What nidium decodes (FFmpeg) : the containers a type names, not their codecs */
const playable = new Set([
    "video/mp4", "video/webm", "video/ogg", "video/quicktime", "video/x-matroska", "video/x-m4v",
    "audio/mpeg", "audio/mp3", "audio/mp4", "audio/ogg", "audio/wav", "audio/x-wav", "audio/wave", "audio/flac",
    "audio/x-flac", "audio/aac", "audio/webm", "audio/x-m4a"
]);

function create(HTMLElement) {
    class HTMLMediaElement extends HTMLElement {
        constructor() {
            super();

            this[s_Media] = {
                element: this, video: false,
                /* The Video or the source node of nidium, the canvas a video draws on, the nodes of its sound */
                player: null, surface: null, node: null, gain: null,
                /* Changes each time something else is loaded */
                generation: 0,
                url: "", network: NETWORK_EMPTY, ready: HAVE_NOTHING, error: null,
                paused: true, ended: false, autoplaying: true,
                /* The time set before something was loaded, and where it is while it's paused (null : ask nidium) */
                startTime: 0, at: 0,
                seeking: false, seekTo: 0, seekBusy: false, seekNext: null,
                volume: 1, muted: false,
                waiting: [], tasks: [], timer: null,
                width: 0, height: 0, duration: NaN,
                /* A picture was drawn; the poster is shown instead of it */
                shown: false, showPoster: true, poster: null
            };
        }

        get error() {
            return this[s_Media].error;
        }

        get currentSrc() {
            return this[s_Media].url;
        }

        get networkState() {
            return this[s_Media].network;
        }

        get readyState() {
            return this[s_Media].ready;
        }

        get seeking() {
            return this[s_Media].seeking;
        }

        get paused() {
            return this[s_Media].paused;
        }

        get ended() {
            return this[s_Media].ended;
        }

        get duration() {
            return this[s_Media].duration;
        }

        get currentTime() {
            return position(this[s_Media]);
        }

        set currentTime(value) {
            value = Number(value);

            if (!Number.isFinite(value)) {
                throw new TypeError("The time isn't a finite number");
            }

            seek(this[s_Media], value);
        }

        get volume() {
            return this[s_Media].volume;
        }

        set volume(value) {
            const media = this[s_Media];

            value = Number(value);

            if (!(value >= 0 && value <= 1)) {
                throw new DOMException("The volume is between 0 and 1", "IndexSizeError");
            }

            if (value !== media.volume) {
                media.volume = value;
                level(media);
                later(media, "volumechange");
            }
        }

        get muted() {
            return this[s_Media].muted;
        }

        set muted(value) {
            const media = this[s_Media];

            value = Boolean(value);

            if (value !== media.muted) {
                media.muted = value;
                level(media);
                later(media, "volumechange");
            }
        }

        /* Only the speed of the file */
        get playbackRate() {
            return 1;
        }

        set playbackRate(value) {
            if (Number(value) !== 1) {
                throw new DOMException("The speed can't be changed", "NotSupportedError");
            }
        }

        get defaultPlaybackRate() {
            return 1;
        }

        set defaultPlaybackRate(value) {
            if (Number(value) !== 1) {
                throw new DOMException("The speed can't be changed", "NotSupportedError");
            }
        }

        /* A file : everything is there */
        get buffered() {
            const media = this[s_Media];

            return createRanges(media.ready >= HAVE_METADATA && Number.isFinite(media.duration) ? [[0, media.duration]] : []);
        }

        get seekable() {
            const media = this[s_Media];

            return createRanges(media.ready >= HAVE_METADATA && Number.isFinite(media.duration) ? [[0, media.duration]] : []);
        }

        get played() {
            const media = this[s_Media];
            const at = position(media);

            return createRanges(at > 0 ? [[0, at]] : []);
        }

        load() {
            load(this[s_Media]);
        }

        canPlayType(type) {
            const name = String(type).split(";")[0].trim().toLowerCase();

            return playable.has(name) ? "maybe" : "";
        }

        play() {
            const media = this[s_Media];

            return new Promise((resolve, reject) => {
                if (media.error !== null && media.error.code === MEDIA_ERR_SRC_NOT_SUPPORTED) {
                    reject(new DOMException("The source can't be played", "NotSupportedError"));
                    return;
                }

                media.waiting.push({ resolve, reject });

                if (media.network === NETWORK_EMPTY) {
                    load(media);
                }

                if (media.ended) {
                    seek(media, 0);
                }

                media.autoplaying = false;
                media.showPoster = false;

                if (media.paused) {
                    media.paused = false;
                    later(media, "play");

                    if (media.ready >= HAVE_FUTURE_DATA) {
                        playing(media);
                    } else {
                        later(media, "waiting");

                        if (media.video && media.player !== null && media.ready >= HAVE_METADATA) {
                            /* Its pictures come once it plays */
                            media.player.play();
                        }
                    }
                } else if (media.ready >= HAVE_FUTURE_DATA) {
                    settle(media);
                }

                hold(media);
                repaint(media);
            });
        }

        pause() {
            const media = this[s_Media];

            if (media.network === NETWORK_EMPTY) {
                load(media);
            }

            pause(media);
        }

        [s_AttrChanged](name, oldValue, value) {
            super[s_AttrChanged](name, oldValue, value);

            const media = this[s_Media];

            if (name === "src" && value !== null) {
                load(media);
            } else if (name === "muted" && media.network === NETWORK_EMPTY) {
                /* What it starts with */
                media.muted = value !== null;
                level(media);
            } else if (name === "poster" && media.video) {
                loadPoster(media);
            } else if ((name === "width" || name === "height") && media.video) {
                changed(media);
            }
        }

        /* An element that isn't in a document anymore stops playing */
        [s_Removed](parent) {
            super[s_Removed](parent);

            const media = this[s_Media];

            if (!media.paused) {
                queueMicrotask(() => {
                    if (!isConnected(this)) {
                        pause(media);
                    }
                });
            }
        }
    }

    constants(HTMLMediaElement, {
        NETWORK_EMPTY, NETWORK_IDLE, NETWORK_LOADING, NETWORK_NO_SOURCE,
        HAVE_NOTHING, HAVE_METADATA, HAVE_CURRENT_DATA, HAVE_FUTURE_DATA, HAVE_ENOUGH_DATA
    });

    class HTMLVideoElement extends HTMLMediaElement {
        constructor() {
            super();
            this[s_Media].video = true;
            this[s_Media].at = null;
            this[s_Media].shownBefore = 0;
            this[s_Media].droppedBefore = 0;
        }

        get videoWidth() {
            const media = this[s_Media];

            return media.ready >= HAVE_METADATA ? media.width : 0;
        }

        get videoHeight() {
            const media = this[s_Media];

            return media.ready >= HAVE_METADATA ? media.height : 0;
        }

        /* The pictures shown and dropped by the players this element had */
        getVideoPlaybackQuality() {
            const media = this[s_Media];
            const player = media.player;
            const dropped = media.droppedBefore + (player ? player.droppedFrames : 0);

            return {
                creationTime: performance.now(),
                droppedVideoFrames: dropped,
                totalVideoFrames: media.shownBefore + (player ? player.shownFrames : 0) + dropped
            };
        }
    }

    class HTMLAudioElement extends HTMLMediaElement {}

    return { HTMLMediaElement, HTMLVideoElement, HTMLAudioElement };
}
/* }}} */

const interfaces = { MediaError, TimeRanges };

export { create, pictureOf, sizeOf, sourceOf, interfaces, NativeAudio as native };
