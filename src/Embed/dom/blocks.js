/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The styles of the elements in a block of Animate() :

        Animate(300, () => { element.style.left = "200px"; });

    The style is set at once, so that it says where the element goes, and an animation as the ones of Element.animate()
    goes from what was displayed to what the new style gives. Nothing runs here at each frame.

    What moves is known by longhand : a property is only animated by the last block that set it, and setting it out of
    a block takes it back.
*/

import * as animations from "./animations.js";
import * as styles from "./style.js";

const { hooks: display, playSmooth } = animations;

/* The block that runs */
let current = null;
/* The moves that aren't over, of all the elements, and of each */
let playing = 0;
const movesOf = new WeakMap();

/* {{{ Names and values */
const longhands = new Map();

/* The properties that a property sets */
function longhandsOf(name) {
    let names = longhands.get(name);

    if (names === undefined) {
        /* (a custom property has nothing in between) */
        names = name.startsWith("--") || typeof DisplayTree != "function" ? [] : DisplayTree.longhands(name);
        longhands.set(name, names);
    }

    return names;
}

const NUMBERS = /[-+]?(?:\d+\.?\d*|\.\d+)(?:e[-+]?\d+)?/gi;

/* The distance from a value to another, number by number : null when they aren't written the same way */
function distance(from, to) {
    if (from.replace(NUMBERS, "#") !== to.replace(NUMBERS, "#")) {
        return null;
    }

    const a = from.match(NUMBERS) ?? [], b = to.match(NUMBERS) ?? [];

    return a.map((value, i) => b[i] - value);
}

/* How fast it already goes there, in the distance it has to go, per second */
function towards(speed, way) {
    if (speed === null || way === null || speed.length !== way.length) {
        return 0;
    }

    const length = way.reduce((sum, value) => sum + value * value, 0);

    /* Rounded to what can't be seen : the elements that move together have one curve, not one each */
    return length === 0 ? 0 : Math.round(way.reduce((sum, value, i) => sum + value * speed[i], 0) / length * 10) / 10;
}
/* }}} */

/* What a block changes of an element */
class Move {
    constructor(element, from, easing, timing) {
        this.element = element;
        this.from = from;
        this.easing = easing;
        this.timing = timing;
        this.over = null;
        this.animation = null;
    }

    play(to) {
        const { delay, loops, reverse, speed } = this.timing;
        const from = { offset: 0, ...Object.fromEntries(this.from) };

        this.animation = playSmooth(this.element, to === null ? [from] : [from, { offset: 1, ...to }], {
            delay, duration: this.easing.duration, easing: this.easing.css, fill: "backwards",
            iterations: (loops < 0 ? Infinity : loops) * (reverse ? 2 : 1), direction: reverse ? "alternate" : "normal"
        }, speed, (finished) => this.end(finished));
        this.to = to;

        let moves = movesOf.get(this.element);

        if (moves === undefined) {
            movesOf.set(this.element, moves = new Set());
        }

        moves.add(this);
        playing++;
        watch();
    }

    /* |finished| : it went to its end */
    end(finished) {
        if (!movesOf.get(this.element)?.delete(this)) {
            return;
        }

        playing--;
        watch();

        if (this.over !== null) {
            this.over(finished);
        }
    }

    cancel(finished) {
        this.end(finished);
        this.animation.cancel();
    }

    /* Something else has this property */
    release(name) {
        if (!this.from.delete(name)) {
            return;
        }

        if (this.from.size === 0) {
            this.cancel(false);
            return;
        }

        const from = { offset: 0, ...Object.fromEntries(this.from) };

        if (this.to !== null) {
            delete this.to[name];
        }

        this.animation.effect.setKeyframes(this.to === null ? [from] : [from, { offset: 1, ...this.to }]);
    }

    /* From 0 to 1, |time| milliseconds after its start */
    progress(time) {
        const duration = this.easing.duration, { reverse } = this.timing;
        let at = duration === 0 ? 1 : (time - this.timing.delay) / duration;

        if (at < 0) {
            return 0;
        }

        at %= reverse ? 2 : 1;

        return this.easing.at(at > 1 ? 2 - at : at);
    }

    /* The speed of each number of |name|, that is |shown| now : per second */
    speed(name, shown) {
        const time = this.animation.currentTime;

        if (this.animation.playState !== "running" || !(time >= 1)) {
            return null;
        }

        const now = this.progress(time), way = distance(this.from.get(name), shown);

        /* (it just started : where it goes can't be told from where it is) */
        if (way === null || Math.abs(now) < 1e-4) {
            return null;
        }

        const speed = (now - this.progress(time - 1)) * 1000 * this.timing.speed / now;

        return way.map((value) => value * speed);
    }
}

/* What was written in the style of an element while a block runs, or while something moves */
function write(element, name, differs) {
    if (current !== null) {
        current.write(element, name);
    } else if (differs) {
        const moves = movesOf.get(element);

        if (moves !== undefined && moves.size > 0) {
            for (const own of longhandsOf(name)) {
                [...moves].forEach((move) => move.release(own));
            }
        }
    }
}

function watch() {
    styles.hooks.write = current !== null || playing > 0 ? write : null;
}

/* Changes styles without looking at what is written */
function quietly(run) {
    styles.hooks.write = null;

    try {
        run();
    } finally {
        watch();
    }
}

/* The styles a block writes */
class StyleBlock {
    #outer = null;
    #settled = false;
    /* By element : the style it had, the values displayed, by longhand, and how fast they changed */
    #written = new Map();

    begin() {
        this.#outer = current;
        current = this;
        watch();
    }

    end() {
        current = this.#outer;
        this.#outer = null;
        watch();
    }

    write(element, name) {
        const names = longhandsOf(name);

        if (names.length === 0 || display.shown === null || !element.isConnected) {
            return;
        }

        if (!this.#settled) {
            /* What was set before the block is where it starts from. Nothing is styled after, for as long as it writes */
            this.#settled = true;
            display.settle();
        }

        let entry = this.#written.get(element);

        if (entry === undefined) {
            entry = { text: element.style.cssText, from: new Map(), speeds: new Map() };
            this.#written.set(element, entry);
        }

        for (const own of names) {
            if (entry.from.has(own)) {
                continue;
            }

            const shown = display.shown(element, own);

            /* It wasn't displayed */
            if (shown === "") {
                continue;
            }

            entry.from.set(own, shown);

            for (const move of [...movesOf.get(element) ?? []]) {
                if (move.from.has(own)) {
                    const speed = move.speed(own, shown);

                    if (speed !== null) {
                        entry.speeds.set(own, speed);
                    }

                    move.release(own);
                }
            }
        }
    }

    /*
        Returns the moves. |easingOf| gives the easing (its duration, its text, the function) of what already goes at a
        speed; |spring| : it changes something.
    */
    start(timing, easingOf, spring) {
        const moves = [];

        for (const [element, { text, from, speeds }] of this.#written) {
            /* What is where it goes already doesn't move */
            for (const [name, value] of from) {
                if (element.style.getPropertyValue(name) === value) {
                    from.delete(name);
                }
            }

            if (from.size === 0) {
                if (timing.reverse) {
                    quietly(() => { element.style.cssText = text; });
                }

                continue;
            }

            /* What it goes to, when the style doesn't stay there */
            const target = (name) => element.style.getPropertyValue(name) || getComputedStyle(element).getPropertyValue(name);
            const to = timing.reverse ? Object.fromEntries([...from.keys()].map((name) => [name, target(name)])) : null;
            /* The ones that go at the same speed are one animation */
            const bySpeed = new Map();

            for (const [name, value] of from) {
                let velocity = 0;

                if (spring && speeds.has(name)) {
                    const wanted = target(name);
                    let way = distance(value, wanted);

                    /* ("50%" from "10px") */
                    if (way === null) {
                        way = distance(value, getComputedStyle(element).getPropertyValue(name));
                    }

                    velocity = towards(speeds.get(name), way);
                }

                if (!bySpeed.has(velocity)) {
                    bySpeed.set(velocity, new Map());
                }

                bySpeed.get(velocity).set(name, value);
            }

            if (to !== null) {
                quietly(() => { element.style.cssText = text; });
            }

            for (const [velocity, own] of bySpeed) {
                const move = new Move(element, own, easingOf(velocity), timing);

                move.play(to === null ? null : Object.fromEntries([...own.keys()].map((name) => [name, to[name]])));
                moves.push(move);
            }
        }

        this.#written.clear();

        return moves;
    }
}

/* They stay where they are */
function hold(moves) {
    display.settle();

    const shown = moves.map((move) => [...move.from.keys()].map((name) => [name, display.shown(move.element, name)]));

    moves.forEach((move, i) => {
        quietly(() => shown[i].forEach(([name, value]) => move.element.style.setProperty(name, value)));
        move.cancel(false);
    });
}

export { StyleBlock, hold };
