'use strict';

// The global |process| (JSProcess.cpp has argv, env, workerId, setOwner(), setSignalHandler()...) gets what the one
// of Node.js has

const EventEmitter = require('events');
const {
    codes: { ERR_INVALID_ARG_TYPE, ERR_UNKNOWN_SIGNAL }, errnoException, uvException, validateFunction, validateInteger,
    validateNumber, validateString, validateObject
} = require('internal/errors');
const { platform, constants: { signals }, handlers, kinds } = native;

const process = native.global;
const isWindows = platform === 'win32';
const started = native.hrtime();

// {{{ An EventEmitter
/* Under its own prototype : what it has stays */
const own = Object.getPrototypeOf(process);

Object.setPrototypeOf(own, Object.create(EventEmitter.prototype, {
    constructor: { value: function process() {}, enumerable: false, writable: true, configurable: true }
}));
EventEmitter.call(process);

for (const name of ['_events', '_eventsCount', '_maxListeners']) {
    Object.defineProperty(process, name, { enumerable: false });
}

/* A signal is only taken from the system while something listens to it */
function signalNumber(name) {
    return typeof name == 'string' && Object.hasOwn(signals, name) ? signals[name] : undefined;
}

process.on('newListener', (name) => {
    const number = signalNumber(name);

    if (number === undefined || handlers[kinds.signal].has(number)) {
        return;
    }

    const error = native.signal(number, true);

    if (error < 0) {
        throw errnoException(error, 'uv_signal_start');
    }

    handlers[kinds.signal].set(number, () => process.emit(name, name, number));
});

process.on('removeListener', (name) => {
    const number = signalNumber(name);

    if (number !== undefined && process.listenerCount(name) === 0) {
        native.signal(number, false);
        handlers[kinds.signal].delete(number);
    }
});

native.uncaught = (error, promise) => {
    if (promise !== null && process.listenerCount('unhandledRejection') > 0) {
        process.emit('unhandledRejection', error, promise);
        return true;
    }

    const origin = promise === null ? 'uncaughtException' : 'unhandledRejection';

    if (process.listenerCount('uncaughtExceptionMonitor') > 0) {
        process.emit('uncaughtExceptionMonitor', error, origin);
    }
    if (captured !== null) {
        captured(error);
        return true;
    }

    return process.listenerCount('uncaughtException') > 0 ? process.emit('uncaughtException', error, origin) : false;
};

let captured = null;
// }}}

// {{{ The environment
/* A copy of the one the process started with : its values are strings. A child gets it (child_process) */
{
    /* The case of a name means nothing on Windows : its name in capitals is there too, not listed */
    const nameOf = (env, name) => (isWindows
        ? Object.keys(env).find((key) => key.toUpperCase() === name.toUpperCase()) ?? name : name);
    const write = (env, name, value) => {
        if (typeof name == 'symbol' || typeof value == 'symbol') {
            throw new TypeError('Cannot convert a Symbol value to a string');
        }
        name = nameOf(env, name);
        value = String(value);
        Object.defineProperty(env, name, { value, writable: true, enumerable: true, configurable: true });

        if (isWindows && name !== name.toUpperCase()) {
            Object.defineProperty(env, name.toUpperCase(), { value, writable: true, enumerable: false, configurable: true });
        }
        return true;
    };

    /* (no trap for what reads it : npm packages look at NODE_ENV all the time) */
    process.env = new Proxy(process.env, {
        set: write,
        defineProperty: (env, name, { value }) => write(env, name, value),
        deleteProperty(env, name) {
            if (typeof name == 'string') {
                name = nameOf(env, name);
                if (isWindows) {
                    delete env[name.toUpperCase()];
                }
            }
            return delete env[name];
        }
    });
}
// }}}

// {{{ Its end
let g_ExitCode, g_Exiting = false;

function checkExitCode(value) {
    if (value !== undefined && value !== null) {
        if (typeof value == 'string' && value !== '' && Number.isInteger(+value)) {
            value = +value;
        }
        validateInteger(value, 'code');
    }

    return value;
}

/* Told once. An application that quits calls it too */
native.exiting = () => {
    if (!g_Exiting) {
        g_Exiting = true;
        process.emit('exit', g_ExitCode || 0);
    }
};

function exit(code) {
    if (arguments.length !== 0) {
        process.exitCode = code;
    }

    native.exiting();

    /* A listener may have changed it */
    process.reallyExit(g_ExitCode || 0);
}
// }}}

// {{{ Time, memory
function hrtime(time) {
    const now = native.hrtime();
    const seconds = Number(now / 1000000000n), rest = Number(now % 1000000000n);

    if (time === undefined) {
        return [seconds, rest];
    }
    if (!Array.isArray(time)) {
        throw new ERR_INVALID_ARG_TYPE('time', 'Array', time);
    }
    if (time.length !== 2) {
        const { codes: { ERR_OUT_OF_RANGE } } = require('internal/errors');

        throw new ERR_OUT_OF_RANGE('time', 2, time.length);
    }

    const s = seconds - time[0], ns = rest - time[1];

    return ns < 0 ? [s - 1, ns + 1e9] : [s, ns];
}

hrtime.bigint = () => native.hrtime();

function memoryUsage() {
    return native.process('memory');
}

memoryUsage.rss = () => native.process('rss');

function cpuUsage(previous) {
    const { userCPUTime: user, systemCPUTime: system } = native.process('usage');

    if (previous) {
        validateObject(previous, 'prevValue');
        validateNumber(previous.user, 'prevValue.user', 0);
        validateNumber(previous.system, 'prevValue.system', 0);

        return { user: user - previous.user, system: system - previous.system };
    }

    return { user, system };
}
// }}}

// {{{ stdin, stdout, stderr
function standard(name, make) {
    let stream;

    Object.defineProperty(process, name, {
        configurable: true, enumerable: true,
        get: () => (stream ??= make())
    });
}

standard('stdin', () => require('internal/stdio').input());
standard('stdout', () => require('internal/stdio').output(1));
standard('stderr', () => require('internal/stdio').output(2));
// }}}

let g_Cwd;

/* Where the relative paths of "fs" start, and the processes : the directory of the application */
function cwd() {
    if (g_Cwd === undefined) {
        const path = native.process('cwd');

        g_Cwd = path.length > 1 && path.endsWith('/') && !path.endsWith(':/') ? path.slice(0, -1) : path;

        if (isWindows) {
            g_Cwd = g_Cwd.replace(/\//g, '\\');
        }
    }

    return g_Cwd;
}

/* A file of its own for each of the names that change : the ones of the warnings that were shown */
const deprecated = new Set();

function emitWarning(warning, type, code, ctor) {
    let detail;

    if (type !== null && typeof type == 'object' && !Array.isArray(type)) {
        ({ detail, code, ctor } = type);
        type = type.type;
    } else if (typeof type == 'function') {
        ctor = type;
        type = code = undefined;
    }

    type ??= 'Warning';
    validateString(type, 'type');

    if (typeof code == 'function') {
        ctor = code;
        code = undefined;
    } else if (code !== undefined) {
        validateString(code, 'code');
    }

    if (typeof warning == 'string') {
        const error = new Error(warning);

        error.name = type;
        if (code !== undefined) {
            error.code = code;
        }
        if (typeof detail == 'string') {
            error.detail = detail;
        }
        Error.captureStackTrace(error, ctor || emitWarning);
        warning = error;
    } else if (!(warning instanceof Error)) {
        throw new ERR_INVALID_ARG_TYPE('warning', ['Error', 'string'], warning);
    }

    if (warning.name === 'DeprecationWarning') {
        if (process.noDeprecation || (warning.code && deprecated.has(warning.code))) {
            return;
        }
        if (warning.code) {
            deprecated.add(warning.code);
        }
    }

    process.nextTick(() => {
        if (!process.emit('warning', warning)) {
            console.warn(`${warning.code ? `[${warning.code}] ` : ''}${warning.name}: ${warning.message}`);
        }
    });
}

const members = {
    version: `v${native.version}`,
    /* No "node" : what looks for it expects all of Node.js */
    versions: Object.freeze({ nidium: native.version, v8: native.v8 }),
    release: Object.freeze({ name: 'nidium' }),
    platform,
    arch: native.arch,
    execPath: native.process('executable'),
    execArgv: [],
    title: 'nidium',
    features: Object.freeze({}),
    config: Object.freeze({ variables: {}, target_defaults: {} }),
    debugPort: 9229,

    nextTick(callback, ...args) {
        validateFunction(callback, 'callback');
        if (!g_Exiting) {
            native.nextTick(callback, args);
        }
    },
    exit,
    reallyExit: (code) => native.exit(code),
    abort: () => native.exit(134, true),
    cwd,
    chdir(directory) {
        validateString(directory, 'directory');

        const path = require('path').resolve(directory);
        const stats = native.files(native.ops.stat, 0, path);
        /* S_IFDIR */
        const error = typeof stats == 'number' ? stats : (stats[1] & 0o170000) === 0o040000 ? 0
            : -native.constants.errno.ENOTDIR;

        if (error < 0) {
            throw uvException({ errno: error, syscall: 'chdir', path: cwd(), dest: directory });
        }
        g_Cwd = path;
    },
    umask(mask) {
        if (mask === undefined) {
            return native.ids('umask') ?? 0;
        }
        if (typeof mask == 'string') {
            const { codes: { ERR_INVALID_ARG_VALUE } } = require('internal/errors');

            if (!/^[0-7]+$/.test(mask)) {
                throw new ERR_INVALID_ARG_VALUE('mask', mask, 'must be a 32-bit unsigned integer or an octal string');
            }
            mask = parseInt(mask, 8);
        }
        validateInteger(mask, 'mask', 0, 0xffffffff);

        return native.ids('umask', mask) ?? 0;
    },
    kill(pid, signal) {
        /* (as Node : "5" is a number too) */
        if (pid != (pid | 0)) {
            throw new ERR_INVALID_ARG_TYPE('pid', 'number', pid);
        }

        const number = typeof signal == 'number' ? signal : signals[signal || 'SIGTERM'];

        if (number === undefined) {
            throw new ERR_UNKNOWN_SIGNAL(signal);
        }

        const error = native.kill(0, number, pid | 0);

        if (error < 0) {
            throw errnoException(error, 'kill');
        }
        return true;
    },
    uptime: () => Number(native.hrtime() - started) / 1e9,
    hrtime,
    memoryUsage,
    constrainedMemory: () => native.system('limit'),
    availableMemory: () => native.system('free'),
    cpuUsage,
    resourceUsage: () => native.process('usage'),
    emitWarning,
    setUncaughtExceptionCaptureCallback(callback) {
        if (callback !== null) {
            validateFunction(callback, 'fn');
        }
        captured = callback;
    },
    hasUncaughtExceptionCaptureCallback: () => captured !== null,
    getActiveResourcesInfo: () => [],
    getBuiltinModule(id) {
        validateString(id, 'id');

        const name = id.replace(/^node:/, '');

        return ['buffer', 'child_process', 'events', 'fs', 'fs/promises', 'os', 'path', 'path/posix', 'path/win32', 'process',
                'stream', 'stream/promises', 'string_decoder', 'zlib'].includes(name) ? require(name) : undefined;
    }
};

Object.assign(process, members);

if (!process.argv0) {
    process.argv0 = native.argv[0] ?? '';
}

if (!isWindows) {
    for (const [name, what] of [['getuid', 'uid'], ['geteuid', 'euid'], ['getgid', 'gid'], ['getegid', 'egid'],
                                ['getgroups', 'groups']]) {
        process[name] = { [name]: () => native.ids(what) }[name];
    }
    for (const [name, what] of [['setuid', 'uid'], ['seteuid', 'euid'], ['setgid', 'gid'], ['setegid', 'egid']]) {
        process[name] = { [name](id) {
            validateInteger(id, 'id', 0, 0xffffffff);

            const error = native.ids(what, id);

            if (error < 0) {
                throw errnoException(error, name);
            }
        } }[name];
    }
}

Object.defineProperties(process, {
    exitCode: {
        configurable: true, enumerable: true,
        get: () => g_ExitCode,
        set(value) {
            g_ExitCode = checkExitCode(value) ?? undefined;
        }
    },
    /* The base of a relative URL (fetch.js) */
    _location: { get: () => native.process('location') },
    pid: { configurable: true, enumerable: true, value: native.pid },
    ppid: { configurable: true, enumerable: true, get: () => native.process('parent') }
});

module.exports = process;
