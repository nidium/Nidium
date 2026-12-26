/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    Element.animate() : the Web Animations API.

    What is here is the time of an animation (when it started, where it's paused, how fast it plays, when it's over), as
    https://drafts.csswg.org/web-animations-1/ has it. The values are nidium's : it's given the keyframes once, as the text of
    an @keyframes, and when they are played. Nothing runs here at each frame, but for the end of what ends.

    Times are in milliseconds, on the clock of performance.now().
*/

import DOMException from "./DOMException.js";
import * as events from "./events.js";
import * as tree from "./tree.js";

const { Event, EventTarget, fire, defineEventHandler, finishInterface } = events;
const { Element } = tree;

const DIRECTIONS = ["normal", "reverse", "alternate", "alternate-reverse"];
/* The bits of the host : 1 (forwards), 2 (backwards), and 4 when what has nothing in between isn't animated */
const FILLS = { none: 0, forwards: 1, backwards: 2, both: 3, auto: 0 };
const SMOOTH = 4;
const COMPOSITES = ["replace", "add", "accumulate"];

/* On an element : its animations, in the order they were made, and the WeakRef that is in |animated| */
const s_Animations = Symbol("animations");
/* For the constructor of an interface no script can make */
const s_Private = Symbol("private");

/* What displays the document (display.js), or nothing in a script without a window */
const hooks = { node: null, now: null, changed: null, settle: null, shown: null };

/* {{{ The clock */
/* From the clock of nidium to performance.now() */
let origin = 0;

function clock() {
    return hooks.now === null ? performance.now() : hooks.now() * 1000 - origin;
}

class DocumentTimeline {
    constructor(key) {
        if (key !== s_Private) {
            throw new TypeError("DocumentTimeline: there is only document.timeline");
        }
    }

    get currentTime() {
        return clock();
    }
}

const timeline = new DocumentTimeline(s_Private);
/* }}} */

/* {{{ What follows them all */
/* The ones to tell nidium about, before it styles */
const changed = new Set();
/* The ones that start, or pause, at the next frame */
const pending = new Set();
/* The ones that will end. One that never does is only kept by its element, or by who has it. */
const playing = new Set();
/* The elements that have some */
const animated = new Set();
/* The ones of them that nidium didn't know yet : they were never in the document */
const unknown = new Set();

let nextEnd = Infinity, timer = 0, timerEnd = Infinity, moved = false, lastId = 0;

/* Something is over at |nextEnd|, in a frame or not : its element may not be displayed */
function wakeUp() {
    if (nextEnd === timerEnd) {
        return;
    }

    clearTimeout(timer);
    timerEnd = nextEnd;

    if (nextEnd !== Infinity) {
        timer = setTimeout(() => {
            timerEnd = Infinity;
            end();
            wakeUp();
        }, Math.min(Math.max(0, Math.ceil(nextEnd - clock())), 0x7fffffff));
    }
}

function end() {
    if (clock() < nextEnd) {
        return false;
    }

    nextEnd = Infinity;

    for (const animation of [...playing]) {
        animation[s_Private].tick();
    }

    for (const animation of playing) {
        nextEnd = Math.min(nextEnd, animation[s_Private].endsAt());
    }

    return true;
}

/* Before the frame is styled : what waited for it starts now. True when there was something. */
function frame() {
    const any = pending.size > 0;

    if (any) {
        const ready = [...pending];

        pending.clear();

        for (const animation of ready) {
            animation[s_Private].ready();
        }
    }

    const ended = end();

    wakeUp();

    return !apply() && !any && !ended;
}

/* Nidium is told what changed. True when there was something. */
function apply() {
    if (moved) {
        moved = false;

        for (const ref of [...unknown]) {
            const element = ref.deref();

            /* (it's in there again if it still isn't known) */
            unknown.delete(ref);

            if (element !== undefined) {
                element[s_Animations].list.forEach((animation) => changed.add(animation));
            }
        }
    }

    if (changed.size === 0) {
        return false;
    }

    const all = [...changed];

    changed.clear();
    /* (the ones an element has are added in their order) */
    all.sort((a, b) => a[s_Private].id - b[s_Private].id);

    for (const animation of all) {
        animation[s_Private].give();
    }

    return true;
}

function listOf(element) {
    let own = element[s_Animations];

    if (own === undefined) {
        own = element[s_Animations] = { list: [], ref: new WeakRef(element) };
    }

    return own;
}
/* }}} */

/* {{{ The keyframes */
const NOT_PROPERTIES = new Set(["offset", "easing", "composite", "computedOffset"]);
const easings = new Map();

/* "backgroundColor" : "background-color" */
function cssName(name) {
    if (name.startsWith("--") || name.includes("-")) {
        return name;
    }

    if (name === "cssFloat" || name === "cssOffset") {
        return name.slice(3).toLowerCase();
    }

    return name.replace(/[A-Z]/g, (letter) => "-" + letter.toLowerCase());
}

function toEasing(value) {
    const text = `${value}`.trim();
    let known = easings.get(text);

    if (known === undefined) {
        /* (a list of them, or "inherit", isn't one) */
        known = !/,(?![^(]*\))/.test(text) && /^(linear|ease|ease-in|ease-out|ease-in-out|step-start|step-end|[a-z-]+\(.*\))$/i.test(text)
                && !/^(var|env|attr)\(/i.test(text)
                && (typeof DisplayTree != "function" || DisplayTree.supports(`(transition-timing-function: ${text})`));

        if (easings.size > 200) {
            easings.clear();
        }

        easings.set(text, known);
    }

    if (!known) {
        throw new TypeError(`'${text}' is not a valid value for easing`);
    }

    return text;
}

function toComposite(value, name = "composite") {
    const text = `${value}`;

    if (!COMPOSITES.includes(text)) {
        throw new TypeError(`'${text}' is not a valid value for ${name}`);
    }

    return text;
}

function toOffset(value) {
    if (value === null || value === undefined) {
        return null;
    }

    const offset = Number(value);

    if (!(offset >= 0 && offset <= 1)) {
        throw new TypeError("The offset of a keyframe is a number from 0 to 1");
    }

    return offset;
}

function newKeyframe(offset, easing = "linear", composite = "auto") {
    return { offset, computedOffset: offset, easing, composite, values: new Map() };
}

/* [{ opacity: 0 }, { opacity: 1 }] */
function readList(list) {
    const keyframes = [];
    let last = 0;

    for (const given of list) {
        if (given !== null && given !== undefined && typeof given != "object") {
            throw new TypeError("A keyframe is an object");
        }

        const from = given || {};
        const keyframe = newKeyframe(toOffset(from.offset), from.easing === undefined ? "linear" : toEasing(from.easing),
                                     from.composite === undefined || from.composite === "auto" ? "auto" : toComposite(from.composite));

        for (const name of Object.keys(from)) {
            if (!NOT_PROPERTIES.has(name) && from[name] !== undefined && from[name] !== null) {
                keyframe.values.set(name, `${from[name]}`);
            }
        }

        if (keyframe.offset !== null) {
            if (keyframe.offset < last) {
                throw new TypeError("The offsets of the keyframes have to be in order");
            }

            last = keyframe.offset;
        }

        keyframes.push(keyframe);
    }

    return keyframes;
}

/* { opacity: [0, 1], transform: "none" } */
function readProperties(given) {
    const list = (value) => value === undefined ? [] : Array.isArray(value) ? value : [value];
    const at = new Map();

    for (const name of Object.keys(given)) {
        if (NOT_PROPERTIES.has(name) || given[name] === undefined || given[name] === null) {
            continue;
        }

        const values = list(given[name]);

        values.forEach((value, i) => {
            const offset = values.length === 1 ? 1 : i / (values.length - 1);
            let keyframe = at.get(offset);

            if (keyframe === undefined) {
                keyframe = newKeyframe(null);
                keyframe.computedOffset = offset;
                at.set(offset, keyframe);
            }

            keyframe.values.set(name, `${value}`);
        });
    }

    const keyframes = [...at.values()].sort((a, b) => a.computedOffset - b.computedOffset);
    const offsets = list(given.offset).map(toOffset), eases = list(given.easing).map(toEasing);
    const composites = list(given.composite).map((value) => value === "auto" ? "auto" : toComposite(value));
    let last = 0;

    keyframes.forEach((keyframe, i) => {
        if (offsets.length > 0) {
            keyframe.offset = i < offsets.length ? offsets[i] : null;
        }

        if (keyframe.offset !== null) {
            if (keyframe.offset < last) {
                throw new TypeError("The offsets of the keyframes have to be in order");
            }

            last = keyframe.offset;
        }

        if (eases.length > 0) {
            keyframe.easing = eases[i % eases.length];
        }

        if (composites.length > 0) {
            keyframe.composite = composites[i % composites.length];
        }
    });

    return keyframes;
}

function readKeyframes(given) {
    if (given === null || given === undefined) {
        return [];
    }

    if (typeof given != "object") {
        throw new TypeError("The keyframes are an array, or an object");
    }

    const keyframes = typeof given[Symbol.iterator] == "function" ? readList(given) : readProperties(given);

    if (keyframes.length === 0) {
        return keyframes;
    }

    /* The ones that don't say when they are : between the ones that do */
    for (const keyframe of keyframes) {
        keyframe.computedOffset = keyframe.offset;
    }

    const last = keyframes.length - 1;

    keyframes[last].computedOffset ??= 1;
    keyframes[0].computedOffset ??= 0;

    for (let i = 0; i < last;) {
        let next = i + 1;

        while (keyframes[next].computedOffset === null) {
            next++;
        }

        const from = keyframes[i].computedOffset, to = keyframes[next].computedOffset;

        for (let j = i + 1; j < next; j++) {
            keyframes[j].computedOffset = from + (to - from) * (j - i) / (next - i);
        }

        i = next;
    }

    return keyframes;
}

/* What an @keyframes has */
function toCSS(keyframes, composite) {
    let css = "";

    for (const keyframe of keyframes) {
        let block = "";

        for (const [name, value] of keyframe.values) {
            /* (what would end the declaration isn't a value) */
            if (!/[;{}]/.test(value)) {
                block += `${cssName(name)}:${value};`;
            }
        }

        const own = keyframe.composite === "auto" ? composite : keyframe.composite;

        css += `${keyframe.computedOffset * 100}%{${block}animation-timing-function:${keyframe.easing};animation-composition:${own}}`;
    }

    return css;
}
/* }}} */

/* {{{ The effect */
const DEFAULTS = Object.freeze({ delay: 0, endDelay: 0, fill: "auto", iterationStart: 0, iterations: 1, duration: "auto",
                                 direction: "normal", easing: "linear" });

function readTiming(given, before) {
    const timing = { ...before };
    const time = (name) => {
        const value = Number(given[name]);

        if (!Number.isFinite(value)) {
            throw new TypeError(`${name} is a number of milliseconds`);
        }

        timing[name] = value;
    };

    if (given.delay !== undefined) {
        time("delay");
    }

    if (given.endDelay !== undefined) {
        time("endDelay");
    }

    if (given.duration !== undefined) {
        const duration = given.duration === "auto" ? "auto" : Number(given.duration);

        if (duration !== "auto" && !(duration >= 0 && duration < Infinity)) {
            throw new TypeError("duration is a number of milliseconds, that isn't negative");
        }

        timing.duration = duration;
    }

    if (given.iterations !== undefined) {
        timing.iterations = Number(given.iterations);

        if (!(timing.iterations >= 0)) {
            throw new TypeError("iterations is a number that isn't negative, or Infinity");
        }
    }

    if (given.iterationStart !== undefined && Number(given.iterationStart) !== 0) {
        throw new DOMException("iterationStart isn't supported", "NotSupportedError");
    }

    if (given.direction !== undefined) {
        timing.direction = `${given.direction}`;

        if (!DIRECTIONS.includes(timing.direction)) {
            throw new TypeError(`'${timing.direction}' is not a valid value for direction`);
        }
    }

    if (given.fill !== undefined) {
        timing.fill = `${given.fill}`;

        if (!Object.hasOwn(FILLS, timing.fill)) {
            throw new TypeError(`'${timing.fill}' is not a valid value for fill`);
        }
    }

    if (given.easing !== undefined) {
        timing.easing = toEasing(given.easing);
    }

    return timing;
}

class KeyframeEffect {
    #target;
    #keyframes;
    #timing;
    #composite = "replace";
    /* The one that plays it */
    #animation = null;

    constructor(target, keyframes, options = undefined) {
        if (target !== null && !(target instanceof Element)) {
            throw new TypeError("KeyframeEffect: the target isn't an element");
        }

        if (typeof options == "number") {
            options = { duration: options };
        } else if (options === null || typeof options != "object") {
            options = {};
        }

        if (options.pseudoElement !== undefined && options.pseudoElement !== null) {
            throw new DOMException("::before and ::after can't be animated", "NotSupportedError");
        }

        if (options.composite !== undefined) {
            this.#composite = toComposite(options.composite);
        }

        this.#target = target;
        this.#timing = readTiming(options, DEFAULTS);
        this.#keyframes = readKeyframes(keyframes);
    }

    get target() {
        return this.#target;
    }

    get pseudoElement() {
        return null;
    }

    get composite() {
        return this.#composite;
    }

    getKeyframes() {
        return this.#keyframes.map(({ offset, computedOffset, easing, composite, values }) => (
            { offset, computedOffset, easing, composite, ...Object.fromEntries(values) }));
    }

    setKeyframes(keyframes) {
        this.#keyframes = readKeyframes(keyframes);

        if (this.#animation !== null) {
            this.#animation.again();
        }
    }

    getTiming() {
        return { ...this.#timing };
    }

    getComputedTiming() {
        const { duration, active, end } = this[s_Private].times();
        const fill = this.#timing.fill === "auto" ? "none" : this.#timing.fill;

        return { ...this.#timing, duration, fill, activeDuration: active, endTime: end,
                 localTime: this.#animation === null ? null : this.#animation.time() };
    }

    updateTiming(timing = {}) {
        const easing = this.#timing.easing;

        this.#timing = readTiming(timing, this.#timing);

        if (this.#animation !== null) {
            if (easing !== this.#timing.easing) {
                this.#animation.again();
            }

            this.#animation.timed();
        }
    }

    /* For the animation that plays it */
    [s_Private] = {
        timing: () => this.#timing,
        times: () => {
            const { delay, endDelay, iterations } = this.#timing;
            const duration = this.#timing.duration === "auto" ? 0 : this.#timing.duration;
            const active = duration === 0 || iterations === 0 ? 0 : duration * iterations;

            return { duration, active, end: Math.max(0, delay + active + endDelay) };
        },
        css: () => toCSS(this.#keyframes, this.#composite),
        properties: () => new Set(this.#keyframes.flatMap((keyframe) => [...keyframe.values.keys()].map(cssName))),
        smooth: false,
        playedBy: (animation) => { this.#animation = animation; },
        isPlayed: () => this.#animation !== null
    };
}

const NO_TIMES = { duration: 0, active: 0, end: 0 };
/* }}} */

/* {{{ The animation */
class AnimationPlaybackEvent extends Event {
    #currentTime;
    #timelineTime;

    constructor(type, init = undefined) {
        super(type, init);
        this.#currentTime = init?.currentTime ?? null;
        this.#timelineTime = init?.timelineTime ?? null;
    }

    get currentTime() {
        return this.#currentTime;
    }

    get timelineTime() {
        return this.#timelineTime;
    }
}

/* A promise made when it's asked for : few animations are waited for */
class Later {
    #promise = null;
    #settle = null;
    #done = false;
    #value;

    constructor(value) {
        this.#value = value;
    }

    get done() {
        return this.#done;
    }

    get promise() {
        if (this.#promise === null) {
            this.#promise = new Promise((resolve, reject) => { this.#settle = { resolve, reject }; });
            /* Nobody has to look at the one of an animation that is canceled */
            this.#promise.catch(() => {});

            if (this.#done) {
                this.#settle.resolve(this.#value);
            }
        }

        return this.#promise;
    }

    resolve() {
        this.#done = true;

        if (this.#settle !== null) {
            this.#settle.resolve(this.#value);
        }
    }

    reject() {
        if (this.#settle !== null) {
            this.#settle.reject(new DOMException("The animation was canceled", "AbortError"));
        }
    }
}

const invalid = (text) => new DOMException(text, "InvalidStateError");

class Animation extends EventTarget {
    #id = ++lastId;
    #effect;
    #name = "";
    /* When it was at 0, on the timeline, or null : it's then at |#hold| */
    #start = null;
    #hold = null;
    #before = null;
    #rate = 1;
    #nextRate = null;
    /* "play" or "pause", until the next frame */
    #waits = null;
    #ready;
    #finished;
    #replace = "active";
    /* Nidium has it */
    #given = false;
    #telling = false;

    constructor(effect = null, on = timeline) {
        super();

        if (effect !== null && !(effect instanceof KeyframeEffect)) {
            throw new TypeError("Animation: the effect isn't a KeyframeEffect");
        }

        if (on !== timeline) {
            throw new DOMException("The only timeline is document.timeline", "NotSupportedError");
        }

        if (effect !== null && effect[s_Private].isPlayed()) {
            throw new DOMException("The effect has an animation", "NotSupportedError");
        }

        this.#effect = effect;
        this.#ready = new Later(this);
        this.#ready.resolve();
        this.#finished = new Later(this);

        if (effect !== null) {
            effect[s_Private].playedBy(this[s_Private]);
        }
    }

    /* {{{ What it says */
    get id() {
        return this.#name;
    }

    set id(value) {
        this.#name = `${value}`;
    }

    get effect() {
        return this.#effect;
    }

    get timeline() {
        return timeline;
    }

    get ready() {
        return this.#ready.promise;
    }

    get finished() {
        return this.#finished.promise;
    }

    get pending() {
        return this.#waits !== null;
    }

    get replaceState() {
        return this.#replace;
    }

    get playState() {
        const time = this.#time(), rate = this.#nextRate ?? this.#rate;

        if (time === null && this.#waits === null) {
            return "idle";
        }

        if (this.#waits === "pause" || (this.#start === null && this.#waits !== "play")) {
            return "paused";
        }

        if (time !== null && ((rate > 0 && time >= this.#times().end) || (rate < 0 && time <= 0))) {
            return "finished";
        }

        return "running";
    }

    get currentTime() {
        return this.#time();
    }

    set currentTime(value) {
        if (value === null) {
            if (this.#time() !== null) {
                throw new TypeError("currentTime can't be null");
            }

            return;
        }

        value = Number(value);

        if (!Number.isFinite(value)) {
            throw new TypeError("currentTime is a number of milliseconds");
        }

        this.#seek(value);

        if (this.#waits === "pause") {
            this.#hold = value;
            this.#takeRate();
            this.#start = null;
            this.#settled();
        }

        this.#update(true, false);
    }

    get startTime() {
        return this.#start;
    }

    set startTime(value) {
        value = value === null ? null : Number(value);

        if (value !== null && !Number.isFinite(value)) {
            throw new TypeError("startTime is a number of milliseconds");
        }

        this.#takeRate();

        const time = this.#time();

        this.#start = value;

        if (value === null) {
            this.#hold = time;
        } else if (this.#rate !== 0) {
            this.#hold = null;
        }

        this.#settled();
        this.#update(true, false);
    }

    get playbackRate() {
        return this.#rate;
    }

    set playbackRate(value) {
        value = Number(value);

        if (!Number.isFinite(value)) {
            throw new TypeError("playbackRate is a number");
        }

        const time = this.#time();

        this.#nextRate = null;
        this.#rate = value;

        if (time !== null) {
            this.currentTime = time;
        }
    }
    /* }}} */

    /* {{{ What it's asked */
    play() {
        this.#play(true);
    }

    pause() {
        if (this.#waits === "pause" || this.playState === "paused") {
            return;
        }

        if (this.#time() === null) {
            this.#hold = this.#fromEnd();
        }

        this.#wait("pause");
        this.#update(false, false);
    }

    cancel() {
        if (this.playState !== "idle") {
            if (this.#waits !== null) {
                this.#waits = null;
                pending.delete(this);
                this.#nextRate = null;
                this.#ready.reject();
                this.#ready = new Later(this);
                this.#ready.resolve();
            }

            if (!this.#finished.done) {
                this.#finished.reject();
            }

            this.#finished = new Later(this);
            this.#tell("cancel", null);
            this[s_Private].ended?.(false);
        }

        this.#hold = this.#start = this.#before = null;
        this.#changed();
    }

    finish() {
        const { end } = this.#times(), rate = this.#nextRate ?? this.#rate;

        if (rate === 0 || (rate > 0 && end === Infinity)) {
            throw invalid("An animation that never ends can't be finished");
        }

        this.#takeRate();

        const limit = rate > 0 ? end : 0;

        this.#seek(limit);

        if (this.#start === null) {
            this.#start = clock() - limit / rate;
        }

        this.#settled();
        this.#update(true, true);
    }

    reverse() {
        const before = this.#nextRate;

        this.#nextRate = -(before ?? this.#rate);

        try {
            this.#play(true);
        } catch (e) {
            this.#nextRate = before;
            throw e;
        }
    }

    updatePlaybackRate(rate) {
        const state = this.playState;

        rate = Number(rate);

        if (!Number.isFinite(rate)) {
            throw new TypeError("updatePlaybackRate: the rate is a number");
        }

        this.#nextRate = rate;

        if (this.#waits !== null) {
            return;
        }

        if (state === "idle" || state === "paused") {
            this.#takeRate();
            this.#changed();
        } else if (state === "finished") {
            const now = clock(), time = this.#start === null ? this.#hold : (now - this.#start) * this.#rate;

            this.#start = rate === 0 ? null : now - time / rate;
            this.#hold = rate === 0 ? time : null;
            this.#takeRate();
            this.#update(false, false);
        } else {
            this.#play(false);
        }
    }

    /* It's kept when a newer one that is over covers it */
    persist() {
        if (this.#replace === "active") {
            this.#replace = "persisted";
        }
    }

    commitStyles() {
        const target = this.#effect === null ? null : this.#effect.target;

        if (target === null || target.style === undefined) {
            throw new DOMException("The animation has no element with a style", "NoModificationAllowedError");
        }

        if (!target.isConnected) {
            throw invalid("The element isn't displayed");
        }

        if (hooks.changed !== null) {
            hooks.changed();
        }

        const computed = getComputedStyle(target);

        for (const [name, value] of [...this.#effect[s_Private].properties()].map((name) => [name, computed.getPropertyValue(name)])) {
            if (value !== "") {
                target.style.setProperty(name, value);
            }
        }
    }
    /* }}} */

    /* {{{ Its time */
    #times() {
        return this.#effect === null ? NO_TIMES : this.#effect[s_Private].times();
    }

    #time() {
        return this.#hold !== null ? this.#hold : this.#start === null ? null : (clock() - this.#start) * this.#rate;
    }

    /* Where it starts from : its end when it plays backwards */
    #fromEnd() {
        if ((this.#nextRate ?? this.#rate) >= 0) {
            return 0;
        }

        const { end } = this.#times();

        if (end === Infinity) {
            throw invalid("An animation that never ends can't be played from its end");
        }

        return end;
    }

    #seek(time) {
        /* (#limit() makes it go on from there, when it plays) */
        this.#hold = time;
        this.#before = null;
    }

    #takeRate() {
        if (this.#nextRate !== null) {
            this.#rate = this.#nextRate;
            this.#nextRate = null;
        }
    }

    #play(rewind) {
        const time = this.#time(), rate = this.#nextRate ?? this.#rate, { end } = this.#times();
        const paused = this.#waits === "pause";
        let seek = null;

        if (rewind && (time === null || (rate >= 0 ? time < 0 || time >= end : time <= 0 || time > end))) {
            seek = this.#fromEnd();
        } else if (time === null) {
            seek = 0;
        }

        if (seek !== null) {
            this.#hold = seek;
        }

        if (this.#hold !== null) {
            this.#start = null;
        }

        if (this.#hold === null && !paused && this.#nextRate === null) {
            return;
        }

        if (this.#replace === "removed") {
            this.#replace = "active";
        }

        this.#wait("play");
        this.#update(false, false);
    }

    /* It starts, or pauses, with the next frame */
    #wait(what) {
        if (this.#waits === null) {
            this.#ready = new Later(this);
        }

        this.#waits = what;
        pending.add(this);
    }

    #settled() {
        if (this.#waits !== null) {
            this.#waits = null;
            pending.delete(this);
            this.#ready.resolve();
        }
    }

    /* The frame it waited for */
    #begin() {
        const now = clock();

        if (this.#waits === "pause") {
            this.#hold = this.#time();
            this.#takeRate();
            this.#start = null;
        } else {
            if (this.#start !== null && this.#nextRate !== null) {
                this.#hold = this.#time();
            }

            this.#takeRate();

            if (this.#hold !== null) {
                this.#start = this.#rate === 0 ? now : now - this.#hold / this.#rate;

                if (this.#rate !== 0) {
                    this.#hold = null;
                }
            }
        }

        this.#settled();
        this.#update(false, false);
    }

    /* https://drafts.csswg.org/web-animations-1/#update-an-animations-finished-state. |sought| : its time was set. */
    #update(sought, now) {
        this.#limit(sought);

        const over = this.playState === "finished";

        if (over && !this.#finished.done) {
            if (now) {
                this.#over();
            } else if (!this.#telling) {
                this.#telling = true;
                queueMicrotask(() => {
                    this.#telling = false;

                    if (this.playState === "finished" && !this.#finished.done) {
                        this.#over();
                    }
                });
            }
        } else if (!over && this.#finished.done) {
            this.#finished = new Later(this);
        }

        this.#changed();
    }

    /* It stays at its end */
    #limit(sought) {
        const rate = this.#rate, now = clock();
        const time = sought ? this.#time() : this.#start === null ? null : (now - this.#start) * rate;

        if (time !== null && this.#start !== null && this.#waits === null) {
            const { end } = this.#times();

            if (rate > 0 && time >= end) {
                this.#hold = sought ? time : Math.max(this.#before ?? end, end);
            } else if (rate < 0 && time <= 0) {
                this.#hold = sought ? time : Math.min(this.#before ?? 0, 0);
            } else if (rate !== 0) {
                if (sought && this.#hold !== null) {
                    this.#start = now - this.#hold / rate;
                }

                this.#hold = null;
            }
        }

        this.#before = this.#time();
    }

    #over() {
        this.#finished.resolve();
        this[s_Private].ended?.(true);
        this.#tell("finish", this.#time());
        this.#replaceOlder();
    }

    #tell(type, currentTime) {
        const timelineTime = clock();

        queueMicrotask(() => fire(this, new AnimationPlaybackEvent(type, { currentTime, timelineTime })));
    }
    /* }}} */

    /* {{{ What nidium has of it */
    /* Its element has to be looked at before it's styled */
    #changed() {
        const target = this.#effect === null ? null : this.#effect.target;

        if (target !== null) {
            const own = listOf(target), at = own.list.indexOf(this);

            if (!this.#isRelevant()) {
                if (at >= 0) {
                    own.list.splice(at, 1);
                }

                if (own.list.length === 0) {
                    animated.delete(own.ref);
                }
            } else if (at < 0) {
                own.list.push(this);
                own.list.sort((a, b) => a.#id - b.#id);
                animated.add(own.ref);
            }

            changed.add(this);

            if (hooks.changed !== null) {
                hooks.changed();
            }
        }

        const endsAt = this.#endsAt();

        if (endsAt === Infinity) {
            playing.delete(this);
        } else {
            playing.add(this);

            if (endsAt < nextEnd) {
                nextEnd = endsAt;
                wakeUp();
            }
        }
    }

    #endsAt() {
        if (this.#start === null || this.#hold !== null || this.#waits !== null || this.#rate === 0) {
            return Infinity;
        }

        return this.#start + (this.#rate > 0 ? this.#times().end / this.#rate : 0);
    }

    /* Is it still to come, played, or kept at its end ? */
    #isRelevant() {
        const time = this.#time();

        if (time === null || this.#replace === "removed") {
            return false;
        }

        if (this.#waits !== null || this.#start === null && this.#hold === null) {
            return true;
        }

        const timing = this.#effect[s_Private].timing(), { active } = this.#times(), rate = this.#rate;

        if (time < timing.delay) {
            return rate > 0 || (FILLS[timing.fill] & 2) !== 0;
        }

        return time < timing.delay + active || rate < 0 || (FILLS[timing.fill] & 1) !== 0;
    }

    /* Tells nidium when it's played, or that it isn't */
    #give() {
        const target = this.#effect === null ? null : this.#effect.target;
        const node = target === null || hooks.node === null ? undefined : hooks.node(target);

        if (node === undefined) {
            if (target !== null) {
                unknown.add(listOf(target).ref);
            }

            return;
        }

        const at = this.#isRelevant() ? this.#played() : null;

        if (at === null) {
            if (this.#given) {
                this.#given = false;
                node.stopAnimation(this.#id);
            }

            return;
        }

        if (!this.#given || !node.timeAnimation(this.#id, ...at)) {
            if (this.#effect[s_Private].smooth) {
                at[5] |= SMOOTH;
            }

            this.#given = node.animate(this.#id, this.#effect[s_Private].css(), this.#effect[s_Private].timing().easing, ...at);
        }
    }

    /*
        [the end of its delay on the clock of nidium in seconds, the seconds of an iteration, their number, the ones it's stopped at
        or NaN, its direction, its fill], null when it does nothing
    */
    #played() {
        const { delay, iterations, direction, fill } = this.#effect[s_Private].timing();
        const { duration, active, end } = this.#times();
        const way = DIRECTIONS.indexOf(direction), fills = FILLS[fill], rate = this.#rate, time = this.#time();
        const seconds = (value) => (value + origin) / 1000;

        if (this.#start !== null && this.#hold === null && this.#waits === null && rate !== 0 && active !== 0
            && end >= delay + active) {
            if (rate > 0) {
                return [seconds(this.#start + delay / rate), duration / rate / 1000, iterations, NaN, way, fills];
            }

            /* Backwards : the last iteration comes first, the other way round */
            const count = iterations === Infinity ? Math.max(1, Math.floor((time - delay) / duration) + 1) : Math.ceil(iterations);
            const odd = count % 2 === 1;
            const back = way < 2 ? 1 - way : (way === 2) === odd ? 3 : 2;

            return [seconds(this.#start + (delay + count * duration) / rate), -duration / rate / 1000, count, NaN, back,
                    (fills & 1) << 1 | fills >> 1];
        }

        /* It stays somewhere */
        const first = Math.max(0, Math.min(delay, end)), last = Math.max(0, Math.min(delay + active, end));

        if (time < first || (rate < 0 && time === first)) {
            return fills & 2 ? [0, 1, 1, 0, way, 3] : null;
        }

        if ((time > last || (rate >= 0 && time === last)) && !(fills & 1)) {
            return null;
        }

        const done = duration === 0 ? (iterations === Infinity ? 1 : iterations) : Math.min(time - delay, active) / duration;

        /* (something that ended needs an iteration to be at the end of) */
        return [0, 1, iterations === 0 ? 1 : iterations, Math.max(0, done), way, 3];
    }

    /* The ones before it that are over too, and that it covers, are of no use anymore */
    #replaceOlder() {
        const target = this.#effect === null ? null : this.#effect.target;

        if (target === null || target[s_Animations] === undefined) {
            return;
        }

        const covered = new Set();
        const list = [...target[s_Animations].list].reverse();

        for (const animation of list) {
            if (animation.playState !== "finished" || animation.#replace === "removed") {
                continue;
            }

            const own = [...animation.#effect[s_Private].properties()];

            if (animation.#replace === "active" && own.every((name) => covered.has(name))) {
                animation.#replace = "removed";
                animation.#changed();
                animation.#tell("remove", animation.#time());
                continue;
            }

            own.forEach((name) => covered.add(name));
        }
    }

    /* For what is above */
    [s_Private] = {
        id: this.#id,
        /* Called once it's finished, or canceled : for who plays it (playSmooth()) */
        ended: null,
        ready: () => this.#begin(),
        give: () => this.#give(),
        endsAt: () => this.#endsAt(),
        time: () => this.#time(),
        tick: () => {
            if (clock() >= this.#endsAt()) {
                this.#update(false, false);
            }
        },
        timed: () => this.#update(false, false),
        again: () => {
            const target = this.#effect.target, node = target === null || hooks.node === null ? undefined : hooks.node(target);

            if (this.#given && node !== undefined) {
                node.stopAnimation(this.#id);
            }

            this.#given = false;
            this.#changed();
        }
    };
    /* }}} */
}
/* }}} */

/* {{{ What the elements and the document have */
/* The animations of |root|, and of what it has */
function inside(root) {
    const found = [];

    for (const ref of animated) {
        const element = ref.deref();

        if (element !== undefined && (root === null ? element.isConnected : root.contains(element))) {
            found.push(...element[s_Animations].list);
        }
    }

    return found.sort((a, b) => a[s_Private].id - b[s_Private].id);
}

function define(proto, name, value) {
    Object.defineProperty(proto, name, { value, writable: true, enumerable: true, configurable: true });
}

define(Element.prototype, "animate", function animate(keyframes, options = undefined) {
    const animation = new Animation(new KeyframeEffect(this, keyframes, options));

    if (options !== null && typeof options == "object" && options.id !== undefined) {
        animation.id = options.id;
    }

    animation.play();

    return animation;
});

define(Element.prototype, "getAnimations", function getAnimations(options = undefined) {
    if (options && options.subtree) {
        return inside(this);
    }

    return this[s_Animations] === undefined ? [] : [...this[s_Animations].list];
});

/* What the document of the window has */
function install(doc) {
    define(doc, "getAnimations", function getAnimations() {
        return inside(null);
    });
    Object.defineProperty(doc, "timeline", { value: timeline, enumerable: true, configurable: true });
}

/* For Animate() (blocks.js) : as a transition does, only what has something in between is animated */
function playSmooth(element, keyframes, timing, rate, ended) {
    const effect = new KeyframeEffect(element, keyframes, timing);

    effect[s_Private].smooth = true;

    const animation = new Animation(effect);

    animation[s_Private].ended = ended;
    animation.playbackRate = rate;
    animation.play();

    return animation;
}

/*
    |node| gives the display node of an element, |now| the seconds of nidium, |touch| says that something changed, |settle| styles
    what did, |shown| gives a value of an element as it was last styled
*/
function display(node, now, touch, settle, shown) {
    origin = now() * 1000 - performance.now();
    hooks.node = node;
    hooks.now = now;
    hooks.changed = touch;
    hooks.settle = settle;
    hooks.shown = shown;
}

/* A node came in the document */
function inserted() {
    moved = moved || unknown.size > 0;
}

/* Whether apply() has something to tell */
function waits() {
    return moved || changed.size > 0;
}
/* }}} */

for (const type of ["finish", "cancel", "remove"]) {
    defineEventHandler(Animation.prototype, type);
}

const interfaces = { Animation, KeyframeEffect, AnimationPlaybackEvent, DocumentTimeline };

for (const name of Object.keys(interfaces)) {
    finishInterface(interfaces[name], name);
}

export { interfaces, hooks, install, display, inserted, frame, apply, waits, playSmooth };
