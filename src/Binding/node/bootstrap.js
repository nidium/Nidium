'use strict';

// Loads the modules of src/Binding/node (JSNode.cpp has the natives), and gives them what comes from the
// other threads

const kinds = { file: 0, exit: 1, data: 2, written: 3, watch: 4, signal: 5 };

const modules = new Map();

// "../b" from "x/a/c" is "x/b"
function relative(name, from) {
    const parts = from.split('/').slice(0, -1);

    for (const part of name.split('/')) {
        if (part === '..') {
            parts.pop();
        } else if (part !== '.' && part !== '') {
            parts.push(part);
        }
    }

    return parts.join('/');
}

function load(name, from) {
    if (name[0] === '.') {
        name = relative(name, from).replace(/\.js$/, '');
    } else if (name.endsWith('/')) {
        // How the packages of npm name the one of npm, not the one of Node.js
        name = name.slice(0, -1);
    }

    let module = modules.get(name);

    if (module !== undefined) {
        return module.exports;
    }

    const run = native.source(name);

    if (run === undefined) {
        throw new Error(`No such built-in module: ${name}`);
    }

    module = { exports: {} };
    modules.set(name, module);

    try {
        run(module.exports, (other) => load(other, name), module, native);
    } catch (error) {
        modules.delete(name);
        throw error;
    }

    return module.exports;
}

// {{{ Events
// What waits for something, by its number
const waiting = new Map();
let g_Next = 0;

native.kinds = kinds;
// An operation that ends once : |callback| gets its result
native.once = (callback) => {
    g_Next = g_Next >= 0x7fffffff ? 1 : g_Next + 1;
    waiting.set(g_Next, callback);

    return g_Next;
};
native.forget_once = (number) => waiting.delete(number);
// The ones that are told several things : |handlers| by the number a native gave
native.handlers = { [kinds.exit]: new Map(), [kinds.data]: new Map(), [kinds.watch]: new Map(),
                    [kinds.signal]: new Map() };

function onEvent(kind, id, a, b, data) {
    if (kind === kinds.file || kind === kinds.written) {
        const callback = waiting.get(id);

        waiting.delete(id);

        if (callback !== undefined) {
            callback(a);
        }
        return;
    }

    native.handlers[kind].get(id)?.(a, b, data);
}
// }}}

// {{{ process.nextTick()
let g_Ticks = [];

const flag = native.hooks(onEvent, () => {
    // One throws : the native reports it and calls again, for the others
    while (g_Ticks.length > 0) {
        const queue = g_Ticks;

        g_Ticks = [];

        for (let i = 0; i < queue.length; i++) {
            const { callback, args } = queue[i];
            let done = false;

            try {
                callback(...args);
                done = true;
            } finally {
                if (!done) {
                    g_Ticks = queue.slice(i + 1).concat(g_Ticks);
                    flag[0] = g_Ticks.length > 0 ? 1 : 0;
                }
            }
        }
    }

    flag[0] = 0;
}, (error, promise) => (native.uncaught === undefined ? false : native.uncaught(error, promise)));

native.nextTick = (callback, args) => {
    g_Ticks.push({ callback, args });
    flag[0] = 1;
};
// }}}

return (name) => load(name, '');
