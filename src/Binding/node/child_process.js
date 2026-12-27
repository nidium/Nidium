'use strict';

const EventEmitter = require('events');
const { Buffer } = require('buffer');
const { normalizeEncoding, viewOf } = native.buffer;
const {
    codes: { ERR_CHILD_PROCESS_STDIO_MAXBUFFER, ERR_FEATURE_UNAVAILABLE_ON_PLATFORM, ERR_INVALID_ARG_TYPE,
             ERR_INVALID_ARG_VALUE, ERR_OUT_OF_RANGE, ERR_UNKNOWN_SIGNAL },
    AbortError, errnoException, validateAbortSignal, validateBoolean, validateFunction, validateInt32,
    validateInteger, validateObject, validateString
} = require('internal/errors');

const { platform, constants: { signals, errno: { ESRCH } }, handlers, kinds } = native;
const isWindows = platform === 'win32';
const process = native.global;
const kPromisify = Symbol.for('nodejs.util.promisify.custom');
const kMaxBuffer = 1024 * 1024;

const signalNames = {};

for (const [name, number] of Object.entries(signals)) {
    signalNames[number] ??= name;
}

// {{{ Arguments
function toSignal(signal) {
    if (typeof signal == 'number' && (signal === 0 || signalNames[signal] !== undefined)) {
        return signal;
    }

    const name = typeof signal == 'string' ? signal.toUpperCase() : undefined;
    const number = name !== undefined && Object.hasOwn(signals, name) ? signals[name] : undefined;

    if (number === undefined) {
        throw new ERR_UNKNOWN_SIGNAL(signal);
    }
    return number;
}

/* What ends a process : not 0 */
function toKillSignal(signal) {
    if (signal === undefined || signal === null) {
        return signals.SIGTERM;
    }
    if (typeof signal != 'string' && typeof signal != 'number') {
        throw new ERR_INVALID_ARG_TYPE('options.killSignal', ['string', 'number'], signal);
    }
    if (signal === 0) {
        throw new ERR_UNKNOWN_SIGNAL(signal);
    }
    return toSignal(signal);
}

function checkNull(value, name) {
    if (typeof value == 'string' && value.includes('\0')) {
        throw new ERR_INVALID_ARG_VALUE(name, value, 'must be a string without null bytes');
    }
}

/* "pipe", or a value for each descriptor : "pipe", "ignore", "inherit", a descriptor, a stream that has one */
function toStdio(stdio) {
    if (stdio === undefined || stdio === null || typeof stdio == 'string') {
        if (stdio && !['pipe', 'overlapped', 'ignore', 'inherit'].includes(stdio)) {
            throw new ERR_INVALID_ARG_VALUE('stdio', stdio);
        }
        stdio = Array(3).fill(stdio ?? 'pipe');
    } else if (!Array.isArray(stdio)) {
        throw new ERR_INVALID_ARG_VALUE('stdio', stdio);
    }

    const list = stdio.slice();

    while (list.length < 3) {
        list.push(undefined);
    }

    return list.map((item, i) => {
        if (item === undefined || item === null) {
            return i < 3 ? 'pipe' : 'ignore';
        }
        if (item === 'pipe' || item === 'overlapped') {
            return 'pipe';
        }
        if (item === 'ignore') {
            return item;
        }
        if (item === 'inherit') {
            return i;
        }
        if (item === 'ipc') {
            throw new ERR_FEATURE_UNAVAILABLE_ON_PLATFORM('child_process IPC');
        }
        if (typeof item == 'number') {
            validateInt32(item, 'stdio', 0);
            return item;
        }
        if (typeof item?.fd == 'number') {
            return item.fd;
        }
        throw new ERR_INVALID_ARG_VALUE('stdio', item);
    });
}

function normalize(file, args, options) {
    validateString(file, 'file');
    checkNull(file, 'file');

    if (file.length === 0) {
        throw new ERR_INVALID_ARG_VALUE('file', file, 'cannot be empty');
    }

    if (Array.isArray(args)) {
        args = args.slice();
    } else if (args === undefined || args === null) {
        args = [];
    } else if (typeof args != 'object') {
        throw new ERR_INVALID_ARG_TYPE('args', 'object', args);
    } else {
        options = args;
        args = [];
    }

    if (options === undefined) {
        options = {};
    } else {
        validateObject(options, 'options');
    }

    args = args.map((arg, i) => {
        arg = `${arg}`;
        checkNull(arg, `args[${i}]`);
        return arg;
    });

    let { cwd, shell, argv0, windowsHide = false, windowsVerbatimArguments = false } = options;

    if (cwd !== undefined && cwd !== null) {
        require('fs');
        cwd = native.fs.toPath(cwd, 'options.cwd');
        cwd = require('path').resolve(cwd);
    }
    for (const name of ['detached', 'windowsHide', 'windowsVerbatimArguments']) {
        if (options[name] !== undefined && options[name] !== null) {
            validateBoolean(options[name], `options.${name}`);
        }
    }
    for (const name of ['uid', 'gid']) {
        if (options[name] !== undefined && options[name] !== null) {
            validateInt32(options[name], `options.${name}`);
        }
    }
    if (shell !== undefined && shell !== null && typeof shell != 'boolean' && typeof shell != 'string') {
        throw new ERR_INVALID_ARG_TYPE('options.shell', ['boolean', 'string'], shell);
    }
    if (argv0 !== undefined && argv0 !== null) {
        validateString(argv0, 'options.argv0');
        checkNull(argv0, 'options.argv0');
    }

    const env = options.env || process.env;

    if (shell) {
        const command = [file, ...args].join(' ');

        if (isWindows) {
            file = typeof shell == 'string' ? shell : env.comspec || env.COMSPEC || 'cmd.exe';

            if (/^(?:.*\\)?cmd(?:\.exe)?$/i.test(file)) {
                args = ['/d', '/s', '/c', `"${command}"`];
                windowsVerbatimArguments = true;
            } else {
                args = ['-c', command];
            }
        } else {
            file = typeof shell == 'string' ? shell : '/bin/sh';
            args = ['-c', command];
        }
    }

    const pairs = [], seen = new Set();

    /* (as Node : the ones of its prototype too) */
    for (const key in env) {
        const upper = isWindows ? key.toUpperCase() : key;

        if (env[key] !== undefined && !seen.has(upper)) {
            checkNull(key, `options.env['${key}']`);
            checkNull(env[key], `options.env['${key}']`);
            seen.add(upper);
            pairs.push(`${key}=${env[key]}`);
        }
    }

    return { ...options, file, args: [argv0 ?? file, ...args], cwd: cwd ?? process.cwd(), env: pairs, windowsHide: !!windowsHide,
             windowsVerbatimArguments: !!windowsVerbatimArguments, detached: !!options.detached };
}

function checkTimeout(timeout) {
    if (timeout !== undefined && timeout !== null) {
        validateInteger(timeout, 'timeout', 0);
    }
}

function checkMaxBuffer(maxBuffer) {
    if (maxBuffer !== undefined && maxBuffer !== null && !(typeof maxBuffer == 'number' && maxBuffer >= 0)) {
        throw typeof maxBuffer == 'number' ? new ERR_OUT_OF_RANGE('options.maxBuffer', 'a positive number', maxBuffer)
            : new ERR_INVALID_ARG_TYPE('options.maxBuffer', 'number', maxBuffer);
    }
}
// }}}

// {{{ ChildProcess
class ChildProcess extends EventEmitter {
    #id = 0;
    #open = 0;
    #ended = false;

    constructor() {
        super();
        this.signalCode = null;
        this.exitCode = null;
        this.killed = false;
        this.spawnfile = null;
        this.connected = false;
        this.stdin = this.stdout = this.stderr = null;
        this.stdio = [];
    }

    spawn(options) {
        validateObject(options, 'options');
        validateString(options.file, 'options.file');

        const stdio = toStdio(options.stdio);
        const { readable, writable, duplex } = require('internal/pipes');

        this.spawnfile = options.file;
        this.spawnargs = options.args ?? [];

        const started = native.spawn({ ...options, stdio });

        /* The ones that depend on the file or on the moment are told by an event */
        if (typeof started == 'number' && !['ENOENT', 'EACCES', 'EAGAIN', 'EMFILE', 'ENFILE'].includes(native.errorText(started)[0])) {
            throw errnoException(started, 'spawn');
        }
        if (typeof started == 'number') {
            const error = errnoException(started, `spawn ${options.file}`);

            error.path = options.file;
            error.spawnargs = this.spawnargs.slice(1);
            this.exitCode = started;
            this.#ended = true;

            /* The streams are there all the same, and end */
            const { Readable, Writable } = require('stream');

            this.stdio = stdio.map((kind, i) => (kind !== 'pipe' ? null : i === 0
                ? new Writable({ write: (data, encoding, callback) => callback() })
                : new Readable({ read() { this.push(null); } })));
            [this.stdin, this.stdout, this.stderr] = this.stdio;

            native.nextTick(() => {
                this.emit('error', error);
                this.stdio.forEach((stream) => stream?.destroy());
                this.emit('close', started, null);
            }, []);

            return started;
        }

        const [id, pid, ...pipes] = started;

        this.#id = id;
        this.pid = pid;
        this.stdio = pipes.map(([reader, writer], i) => {
            const stream = reader && writer ? duplex(reader, writer) : reader ? readable(reader) : writer ? writable(writer) : null;

            if (stream !== null && i > 0) {
                this.#open++;
                stream.once('close', () => {
                    this.#open--;
                    this.#maybeClose();
                });
            }
            return stream;
        });
        [this.stdin, this.stdout, this.stderr] = this.stdio;

        handlers[kinds.exit].set(id, (code, signal) => {
            handlers[kinds.exit].delete(id);
            native.forget(id);
            this.#ended = true;

            if (signal !== 0) {
                this.signalCode = signalNames[signal] ?? null;
            } else {
                this.exitCode = code;
            }
            this.stdin?.destroy();
            this.emit('exit', this.exitCode, this.signalCode);

            /* What nobody reads would never end */
            for (const stream of this.stdio) {
                if (stream?.readable && stream.readableFlowing === null && stream.listenerCount('readable') === 0) {
                    stream.resume();
                }
            }
            this.#maybeClose();
        });
        native.nextTick(() => this.emit('spawn'), []);

        return 0;
    }

    #maybeClose() {
        if (this.#ended && this.#open === 0) {
            native.nextTick(() => this.emit('close', this.exitCode, this.signalCode), []);
        }
    }

    kill(signal = 'SIGTERM') {
        const number = toSignal(signal);

        if (this.#id === 0 || this.#ended) {
            return false;
        }

        const error = native.kill(this.#id, number);

        if (error === 0) {
            if (number !== 0) {
                this.killed = true;
            }
            return true;
        }
        if (error !== -ESRCH) {
            this.emit('error', errnoException(error, 'kill'));
        }
        return false;
    }

    ref() {}
    unref() {}

    disconnect() {
        this.emit('error', new Error('IPC channel is already disconnected'));
    }

    [Symbol.dispose]() {
        if (!this.killed) {
            this.kill();
        }
    }
}
// }}}

function abortChild(child, signal, killSignal) {
    try {
        if (child.kill(killSignal)) {
            child.emit('error', new AbortError(undefined, { cause: signal.reason }));
        }
    } catch (error) {
        child.emit('error', error);
    }
}

function spawn(file, args, options) {
    options = normalize(file, args, options);
    checkTimeout(options.timeout);
    validateAbortSignal(options.signal, 'options.signal');

    const killSignal = toKillSignal(options.killSignal);
    const child = new ChildProcess();

    child.spawn(options);

    if (options.timeout > 0) {
        const timer = setTimeout(() => {
            try {
                child.kill(killSignal);
            } catch (error) {
                child.emit('error', error);
            }
        }, options.timeout);

        child.once('exit', () => clearTimeout(timer));
    }

    const { signal } = options;

    if (signal) {
        const abort = () => abortChild(child, signal, killSignal);

        if (signal.aborted) {
            native.nextTick(abort, []);
        } else {
            signal.addEventListener('abort', abort, { once: true });
            child.once('exit', () => signal.removeEventListener('abort', abort));
        }
    }

    return child;
}

// {{{ exec(), execFile()
function execFile(file, args, options, callback) {
    if (typeof args == 'function') {
        [args, options, callback] = [undefined, undefined, args];
    } else if (args !== null && typeof args == 'object' && !Array.isArray(args)) {
        [args, options, callback] = [undefined, args, options];
    }
    if (typeof options == 'function') {
        [options, callback] = [undefined, options];
    }
    if (callback !== undefined && callback !== null) {
        validateFunction(callback, 'callback');
    }

    if (options !== undefined && options !== null) {
        validateObject(options, 'options');
    }

    options = { encoding: 'utf8', timeout: 0, maxBuffer: kMaxBuffer, killSignal: 'SIGTERM', cwd: null, env: null, shell: false,
                ...options };
    checkTimeout(options.timeout);
    checkMaxBuffer(options.maxBuffer);
    options.killSignal = toKillSignal(options.killSignal);

    const child = spawn(file, args, { ...options, timeout: undefined, stdio: undefined });
    const encoding = options.encoding && options.encoding !== 'buffer' ? normalizeEncoding(options.encoding) : undefined;
    const output = { stdout: [], stderr: [] };
    let failure = null, killed = false, finished = false, timer;

    const kill = () => {
        child.stdout?.destroy();
        child.stderr?.destroy();
        killed = true;

        try {
            child.kill(options.killSignal);
        } catch (error) {
            failure ??= error;
            end();
        }
    };
    const end = (code, signal) => {
        if (finished) {
            return;
        }
        finished = true;
        clearTimeout(timer);

        if (!callback) {
            return;
        }

        /* (an encoding may have been given to a stream) */
        const [stdout, stderr] = ['stdout', 'stderr'].map((name) => (encoding || child[name]?.readableEncoding
            ? output[name].join('') : Buffer.concat(output[name])));

        if (!failure && code === 0 && signal === null) {
            callback(null, stdout, stderr);
            return;
        }

        const cmd = [file, ...child.spawnargs.slice(1)].join(' ');

        if (!failure) {
            failure = new Error(`Command failed: ${options.shell ? file : cmd}\n${stderr}`);
            failure.code = code < 0 ? native.errorText(code)[0] : code;
            failure.killed = child.killed || killed;
            failure.signal = signal;
        }
        failure.cmd = options.shell ? file : cmd;
        callback(failure, stdout, stderr);
    };

    if (options.timeout > 0) {
        timer = setTimeout(kill, options.timeout);
    }

    for (const name of ['stdout', 'stderr']) {
        const stream = child[name];
        let size = 0;

        if (encoding) {
            stream.setEncoding(encoding);
        }
        stream.on('data', (chunk) => {
            const length = typeof chunk == 'string' ? Buffer.byteLength(chunk, stream.readableEncoding) : chunk.length;

            if (size + length > options.maxBuffer) {
                const rest = options.maxBuffer - size;

                output[name].push(chunk.slice(0, rest));
                failure = new ERR_CHILD_PROCESS_STDIO_MAXBUFFER(name);
                size = Infinity;
                kill();
                return;
            }
            size += length;
            output[name].push(chunk);
        });
    }

    child.on('close', end);
    child.on('error', (error) => {
        failure = error;
        child.stdout?.destroy();
        child.stderr?.destroy();
        end();
    });

    return child;
}

function exec(command, options, callback) {
    if (typeof options == 'function') {
        [options, callback] = [undefined, options];
    }
    validateString(command, 'command');

    return execFile(command, { ...options, shell: typeof options?.shell == 'string' ? options.shell : true }, callback);
}

/* What util.promisify() of the npm packages gives : a promise of { stdout, stderr }, that has the process */
for (const start of [exec, execFile]) {
    Object.defineProperty(start, kPromisify, { enumerable: false, value(...args) {
        const { promise, resolve, reject } = Promise.withResolvers();

        promise.child = start(...args, (error, stdout, stderr) => {
            if (error) {
                reject(Object.assign(error, { stdout, stderr }));
            } else {
                resolve({ stdout, stderr });
            }
        });

        return promise;
    } });
}
// }}}

// {{{ The ones that wait
function toInput(input, name) {
    if (input === undefined || input === null) {
        return undefined;
    }
    if (ArrayBuffer.isView(input)) {
        return input;
    }
    if (typeof input == 'string') {
        return Buffer.from(input);
    }
    throw new ERR_INVALID_ARG_TYPE(name, ['Buffer', 'TypedArray', 'DataView', 'string'], input);
}

function spawnSync(file, args, options) {
    options = { maxBuffer: kMaxBuffer, ...normalize(file, args, options) };
    checkTimeout(options.timeout);
    checkMaxBuffer(options.maxBuffer);

    const killSignal = toKillSignal(options.killSignal);
    const stdio = toStdio(options.stdio);
    const given = toInput(options.input, 'options.input');
    const result = native.spawnSync({ ...options, stdio, killSignal, timeout: options.timeout ?? 0,
                                      maxBuffer: options.maxBuffer === Infinity ? 0 : options.maxBuffer,
                                      input: given === undefined ? [] : [given] });

    if (result.pid === 0) {
        const error = errnoException(result.error, `spawnSync ${options.file}`);

        error.path = options.file;
        error.spawnargs = options.args.slice(1);

        return { error, status: null, signal: null, output: null, pid: 0, stdout: undefined, stderr: undefined };
    }

    const encoding = options.encoding && options.encoding !== 'buffer' ? options.encoding : undefined;
    const output = result.output.map((bytes) => (bytes === null ? null : encoding ? viewOf(bytes).toString(encoding) : viewOf(bytes)));
    const all = { pid: result.pid, output, stdout: output[1], stderr: output[2],
                  status: result.signal ? null : result.status, signal: result.signal ? signalNames[result.signal] : null };

    if (result.error < 0) {
        all.error = errnoException(result.error, `spawnSync ${options.file}`);
        all.error.path = options.file;
        all.error.spawnargs = options.args.slice(1);
    }

    return all;
}

function checkResult(result, command, inheritStderr) {
    if (inheritStderr && result.stderr?.length > 0) {
        process.stderr.write(result.stderr);
    }

    let { error } = result;

    if (!error && result.status !== 0) {
        error = new Error(`Command failed: ${command}${result.stderr?.length > 0 ? `\n${result.stderr.toString()}` : ''}`);
    }
    if (error) {
        const { error: _, ...rest } = result;

        throw Object.assign(error, rest);
    }

    return result.stdout;
}

function execFileSync(file, args, options) {
    if (args !== null && typeof args == 'object' && !Array.isArray(args)) {
        [args, options] = [undefined, args];
    }

    return checkResult(spawnSync(file, args, options), [file, ...(args ?? [])].join(' '), !options?.stdio);
}

function execSync(command, options) {
    validateString(command, 'command');

    return checkResult(spawnSync(command, undefined, { ...options, shell: typeof options?.shell == 'string' ? options.shell : true }),
                       command, !options?.stdio);
}
// }}}

/* It would start nidium again, which isn't a runtime of scripts */
function fork() {
    throw new ERR_FEATURE_UNAVAILABLE_ON_PLATFORM('child_process.fork()');
}

module.exports = { ChildProcess, exec, execFile, execFileSync, execSync, fork, spawn, spawnSync };
