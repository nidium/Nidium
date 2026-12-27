'use strict';

/*
    The "fs" of Node.js. Each function is written once : it checks its arguments and gives what there is to do, a
    call of the system (call()) or a generator of them, that the three forms of the function run (runSync(),
    run(), and the one of fs.promises)
*/

const { Buffer } = require('buffer');
const { viewOf, normalizeEncoding } = native.buffer;
const pathModule = require('path');
const EventEmitter = require('events');
const {
    codes: { ERR_DIR_CLOSED, ERR_FS_CP_DIR_TO_NON_DIR, ERR_FS_CP_EEXIST, ERR_FS_CP_EINVAL, ERR_FS_CP_NON_DIR_TO_DIR,
             ERR_FS_EISDIR, ERR_INVALID_ARG_TYPE, ERR_INVALID_ARG_VALUE, ERR_INVALID_FILE_URL_HOST,
             ERR_INVALID_FILE_URL_PATH, ERR_INVALID_URL_SCHEME, ERR_METHOD_NOT_IMPLEMENTED, ERR_MISSING_ARGS, ERR_OUT_OF_RANGE },
    AbortError, uvException, validateAbortSignal, validateBoolean, validateFunction, validateInt32,
    validateInteger, validateObject, validateUint32
} = require('internal/errors');

const { ops, files, platform, constants: { fs: allConstants, errno: { EISDIR, ENOENT, ENOTDIR, ENOSYS } } } = native;
const constants = Object.freeze({ __proto__: null, ...allConstants });
const isWindows = platform === 'win32';
const process = native.global;
const kPromisify = Symbol.for('nodejs.util.promisify.custom');

// {{{ Running
function call(op, target, syscall, more) {
    return { op: ops[op], target, syscall, path: undefined, dest: undefined, target2: undefined, buffers: undefined,
             n0: 0, n1: 0, n2: 0, map: undefined, optional: false, ...more };
}

function finish(work, result) {
    if (typeof result == 'number' && result < 0) {
        if (work.optional && (result === -ENOENT || result === -ENOTDIR)) {
            return undefined;
        }
        throw uvException({ errno: result, syscall: work.syscall, path: work.path, dest: work.dest });
    }
    // The ones that are several calls say which one failed
    if (Array.isArray(result) && typeof result[0] == 'number') {
        const opened = result[1] === 'open';

        throw uvException({ errno: result[0], syscall: result[1], path: opened ? work.path : undefined });
    }

    return work.map === undefined ? undefined : work.map(result);
}

const isCall = (work) => typeof work?.op == 'number';
const isGenerator = (work) => typeof work?.next == 'function';

function runSync(work) {
    if (isCall(work)) {
        return finish(work, files(work.op, 0, work.target, work.target2, work.buffers, work.n0, work.n1, work.n2));
    }
    if (!isGenerator(work)) {
        return work;
    }

    let step = work.next();

    while (!step.done) {
        let value;

        try {
            value = runSync(step.value);
        } catch (error) {
            step = work.throw(error);
            continue;
        }
        step = work.next(value);
    }

    return step.value;
}

function run(work, callback) {
    if (isCall(work)) {
        files(work.op, native.once((result) => {
            let value;

            try {
                value = finish(work, result);
            } catch (error) {
                callback(error);
                return;
            }
            callback(null, value);
        }), work.target, work.target2, work.buffers, work.n0, work.n1, work.n2);
        return;
    }
    if (typeof work?.then == 'function') {
        work.then((value) => callback(null, value), (error) => callback(error));
        return;
    }
    if (!isGenerator(work)) {
        native.nextTick(callback, [null, work]);
        return;
    }

    const advance = (error, value) => {
        let step;

        try {
            step = error ? work.throw(error) : work.next(value);
        } catch (failure) {
            native.nextTick(callback, [failure]);
            return;
        }

        if (step.done) {
            native.nextTick(callback, [null, step.value]);
        } else {
            run(step.value, advance);
        }
    };

    advance(null, undefined);
}

const promised = (work) => new Promise((resolve, reject) => {
    run(work, (error, value) => (error ? reject(error) : resolve(value)));
});
// }}}

// {{{ Arguments
/* The directories of the application : they are places of the disk too */
const kOurSchemes = /^(?:private|user|system):\/\//;

function fromURL(url) {
    if (url.protocol !== 'file:') {
        throw new ERR_INVALID_URL_SCHEME('file');
    }

    let { pathname } = url;

    if (isWindows) {
        if (/%2f|%5c/i.test(pathname)) {
            throw new ERR_INVALID_FILE_URL_PATH('must not include encoded \\ or / characters');
        }
        pathname = decodeURIComponent(pathname.replace(/\//g, '\\'));

        if (url.hostname !== '') {
            return `\\\\${url.hostname}${pathname}`;
        }
        if (!/^\\[a-zA-Z]:/.test(pathname)) {
            throw new ERR_INVALID_FILE_URL_PATH('must be absolute');
        }
        return pathname.slice(1);
    }

    if (url.hostname !== '') {
        throw new ERR_INVALID_FILE_URL_HOST(platform);
    }
    if (/%2f/i.test(pathname)) {
        throw new ERR_INVALID_FILE_URL_PATH('must not include encoded / characters');
    }

    return decodeURIComponent(pathname);
}

/* A path as it was given, for the errors */
function toPath(path, name = 'path') {
    if (path instanceof URL) {
        path = fromURL(path);
    } else if (path instanceof Uint8Array) {
        path = viewOf(path).toString();
    } else if (typeof path != 'string') {
        throw new ERR_INVALID_ARG_TYPE(name, ['string', 'Buffer', 'URL'], path);
    }

    if (path.includes('\0')) {
        throw new ERR_INVALID_ARG_VALUE(name, path, 'must be a string, Uint8Array, or URL without null bytes');
    }

    return path;
}

/* The one the system gets : it doesn't know process.cwd() */
function real(path) {
    if (path === '') {
        return path;
    }
    if (kOurSchemes.test(path)) {
        return native.location(path) ?? path;
    }
    if (isWindows) {
        return pathModule.resolve(path) + (/[\\/]$/.test(path) && !/[\\/]$/.test(pathModule.resolve(path)) ? '\\' : '');
    }

    return path[0] === '/' ? path : `${process.cwd()}/${path}`;
}

function toFd(fd, name = 'fd') {
    validateInt32(fd, name, 0, 2147483647);

    return fd;
}

/* One with a path : what each has */
function onPath(op, path, syscall, more) {
    path = toPath(path);

    return call(op, real(path), syscall, { path, ...more });
}

function toMode(mode, name = 'mode', otherwise = undefined) {
    mode ??= otherwise;

    if (typeof mode == 'string') {
        if (!/^[0-7]+$/.test(mode)) {
            throw new ERR_INVALID_ARG_VALUE(name, mode, 'must be a 32-bit unsigned integer or an octal string');
        }
        mode = parseInt(mode, 8);
    }
    validateUint32(mode, name);

    return mode;
}

const { O_APPEND, O_CREAT, O_EXCL, O_RDONLY, O_RDWR, O_SYNC = 0, O_TRUNC, O_WRONLY } = constants;
const kFlags = {
    __proto__: null,
    'r': O_RDONLY, 'rs': O_RDONLY | O_SYNC, 'sr': O_RDONLY | O_SYNC, 'r+': O_RDWR, 'rs+': O_RDWR | O_SYNC,
    'sr+': O_RDWR | O_SYNC, 'w': O_TRUNC | O_CREAT | O_WRONLY, 'wx': O_TRUNC | O_CREAT | O_WRONLY | O_EXCL,
    'xw': O_TRUNC | O_CREAT | O_WRONLY | O_EXCL, 'w+': O_TRUNC | O_CREAT | O_RDWR,
    'wx+': O_TRUNC | O_CREAT | O_RDWR | O_EXCL, 'xw+': O_TRUNC | O_CREAT | O_RDWR | O_EXCL,
    'a': O_APPEND | O_CREAT | O_WRONLY, 'ax': O_APPEND | O_CREAT | O_WRONLY | O_EXCL,
    'xa': O_APPEND | O_CREAT | O_WRONLY | O_EXCL, 'as': O_APPEND | O_CREAT | O_WRONLY | O_SYNC,
    'sa': O_APPEND | O_CREAT | O_WRONLY | O_SYNC, 'a+': O_APPEND | O_CREAT | O_RDWR,
    'ax+': O_APPEND | O_CREAT | O_RDWR | O_EXCL, 'xa+': O_APPEND | O_CREAT | O_RDWR | O_EXCL,
    'as+': O_APPEND | O_CREAT | O_RDWR | O_SYNC, 'sa+': O_APPEND | O_CREAT | O_RDWR | O_SYNC
};

function toFlags(flags, name = 'flags') {
    if (typeof flags == 'number') {
        validateInt32(flags, name);
        return flags;
    }
    if (flags === undefined || flags === null) {
        return O_RDONLY;
    }

    const value = kFlags[flags];

    if (value === undefined) {
        throw new ERR_INVALID_ARG_VALUE(name, flags);
    }

    return value;
}

/* "utf8" is { encoding: "utf8" } */
function toOptions(options, defaults = {}) {
    if (options === undefined || options === null || typeof options == 'function') {
        return defaults;
    }
    if (typeof options == 'string') {
        options = { encoding: options };
    } else if (typeof options != 'object') {
        throw new ERR_INVALID_ARG_TYPE('options', ['string', 'Object'], options);
    }

    const all = { ...defaults };

    /* (as Node : the ones of its prototype too) */
    for (const name in options) {
        all[name] = options[name];
    }
    options = all;

    if (options.encoding && options.encoding !== 'buffer' && normalizeEncoding(options.encoding) === undefined) {
        throw new ERR_INVALID_ARG_VALUE('encoding', options.encoding, 'is invalid encoding');
    }
    validateAbortSignal(options.signal, 'options.signal');

    return options;
}

function toTime(time, name = 'time') {
    if (typeof time == 'string' && +time == time) {
        return +time;
    }
    if (typeof time == 'number' && Number.isFinite(time)) {
        return time;
    }
    if (time instanceof Date) {
        return time.getTime() / 1000;
    }

    throw new ERR_INVALID_ARG_TYPE(name, ['Date', 'Time in seconds'], time);
}

/* A name or a path that is given, in the encoding that is asked */
const encoded = (options) => {
    const { encoding } = options;

    return !encoding || encoding === 'utf8' || encoding === 'utf-8' ? (value) => value
        : encoding === 'buffer' ? (value) => Buffer.from(value) : (value) => Buffer.from(value).toString(encoding);
};

function toBytes(data, encoding, name = 'data') {
    if (typeof data == 'string') {
        return Buffer.from(data, encoding || 'utf8');
    }
    if (!ArrayBuffer.isView(data)) {
        throw new ERR_INVALID_ARG_TYPE(name, ['string', 'Buffer', 'TypedArray', 'DataView'], data);
    }

    return data;
}

const bytesOf = (view) => new Uint8Array(view.buffer, view.byteOffset, view.byteLength);

function checkSignal(signal) {
    if (signal?.aborted) {
        throw new AbortError(undefined, { cause: signal.reason });
    }
}
// }}}

// {{{ Stats, Dirent
const kTypes = { isDirectory: constants.S_IFDIR, isFile: constants.S_IFREG, isBlockDevice: constants.S_IFBLK,
                 isCharacterDevice: constants.S_IFCHR, isSymbolicLink: constants.S_IFLNK, isFIFO: constants.S_IFIFO,
                 isSocket: constants.S_IFSOCK };
const kFields = ['dev', 'mode', 'nlink', 'uid', 'gid', 'rdev', 'blksize', 'ino', 'size', 'blocks'];
const kTimes = ['atime', 'mtime', 'ctime', 'birthtime'];

function StatsBase(values) {
    kFields.forEach((name, i) => { this[name] = values[i]; });
}

for (const [name, type] of Object.entries(kTypes)) {
    StatsBase.prototype[name] = function() {
        return type !== undefined && (Number(this.mode) & constants.S_IFMT) === type;
    };
}

/* Made when they're asked for : most of the time nobody does */
for (const name of kTimes) {
    Object.defineProperty(StatsBase.prototype, name, {
        enumerable: true, configurable: true,
        get() {
            const value = new Date(Math.round(Number(this[`${name}Ms`])));

            Object.defineProperty(this, name, { value, enumerable: true, writable: true, configurable: true });

            return value;
        },
        set(value) {
            Object.defineProperty(this, name, { value, enumerable: true, writable: true, configurable: true });
        }
    });
}

function Stats(...values) {
    if (values.length === 1) {
        [values] = values;
    }
    StatsBase.call(this, values);
    kTimes.forEach((name, i) => { this[`${name}Ms`] = values[10 + i * 2] * 1000 + values[11 + i * 2] / 1e6; });
}

Object.setPrototypeOf(Stats.prototype, StatsBase.prototype);

function BigIntStats(values) {
    StatsBase.call(this, values);
    kTimes.forEach((name, i) => {
        const ns = values[10 + i * 2] * 1000000000n + values[11 + i * 2];

        this[`${name}Ms`] = ns / 1000000n;
        this[`${name}Ns`] = ns;
    });
}

Object.setPrototypeOf(BigIntStats.prototype, StatsBase.prototype);

const kKinds = { isFile: constants.UV_DIRENT_FILE, isDirectory: constants.UV_DIRENT_DIR,
                 isSymbolicLink: constants.UV_DIRENT_LINK, isFIFO: constants.UV_DIRENT_FIFO,
                 isSocket: constants.UV_DIRENT_SOCKET, isCharacterDevice: constants.UV_DIRENT_CHAR,
                 isBlockDevice: constants.UV_DIRENT_BLOCK };

let isKind;

class Dirent {
    #type;

    static {
        isKind = (entry, type) => entry.#type === type;
    }

    constructor(name, parentPath, type) {
        this.name = name;
        this.parentPath = parentPath;
        this.#type = type;
    }
}

for (const [name, type] of Object.entries(kKinds)) {
    Dirent.prototype[name] = { [name]() {
        return isKind(this, type);
    } }[name];
}

const typeOfStats = (stats) => {
    for (const name of Object.keys(kKinds)) {
        if (stats[name]()) {
            return kKinds[name];
        }
    }
    return constants.UV_DIRENT_UNKNOWN;
};

const kindOf = { dir: constants.UV_DIRENT_DIR, link: constants.UV_DIRENT_LINK };
// }}}

// {{{ What there is to do
const identity = (value) => value;

function statCall(op, path, options) {
    const bigint = options?.bigint === true, signal = options?.signal;
    const map = (values) => {
        checkSignal(signal);
        return bigint ? new BigIntStats(values) : new Stats(values);
    };

    validateAbortSignal(signal, 'options.signal');
    checkSignal(signal);

    return op === 'fstat' ? call(op, toFd(path), op, { n2: bigint ? 1 : 0, map })
        : onPath(op, path, op, { n2: bigint ? 1 : 0, map, optional: options?.throwIfNoEntry === false });
}

/* The links are followed */
function* leadsToDir(path) {
    try {
        return (yield statCall('stat', path)).isDirectory();
    } catch {
        return false;
    }
}

function* readTree(path, options, name) {
    /* The path of an entry is a Buffer when the one that is given is */
    const inside = Buffer.isBuffer(path) ? Buffer.from : name;
    const root = Buffer.isBuffer(path) ? path.toString() : path;
    const found = [];
    const pending = [''];

    while (pending.length > 0) {
        const dir = pending.shift();
        const at = dir === '' ? root : pathModule.join(root, dir);
        const parent = dir === '' ? path : inside(at);

        for (const entry of yield listCall(at, 'scandir')) {
            const relative = dir === '' ? entry.name : pathModule.join(dir, entry.name);

            if (entry.type === kindOf.dir || (entry.type === kindOf.link && (yield* leadsToDir(pathModule.join(at, entry.name))))) {
                pending.push(relative);
            }
            found.push(options.withFileTypes ? new Dirent(name(entry.name), parent, entry.type) : name(relative));
        }
    }

    return found;
}

/* With the types : asked for the ones the file system doesn't give */
function* listCall(path, syscall, shown = path) {
    const [names, types] = yield call('list', real(path), syscall, { path: shown, map: identity });
    const entries = [];

    for (let i = 0; i < names.length; i++) {
        entries.push({ name: names[i], type: types[i] === constants.UV_DIRENT_UNKNOWN
            ? typeOfStats(yield statCall('lstat', pathModule.join(path, names[i]))) : types[i] });
    }

    return entries;
}

function* removeTree(path, options) {
    let stats;

    try {
        stats = yield statCall('lstat', path);
    } catch (error) {
        if (options.force && error.code === 'ENOENT') {
            return;
        }
        throw error;
    }

    if (stats.isDirectory() && !options.recursive) {
        const code = 'EISDIR';
        const error = new ERR_FS_EISDIR(`Path is a directory: rm returned ${code} (is a directory) ${path}`);

        error.name = 'SystemError';
        error.info = { code, message: 'is a directory', path, syscall: 'rm', errno: EISDIR };
        error.errno = EISDIR;
        error.syscall = 'rm';
        error.path = path;
        throw error;
    }

    for (let retries = options.maxRetries; ; retries--) {
        try {
            yield call('rmTree', real(path), 'rm', { path });
            return;
        } catch (error) {
            if (options.force && error.code === 'ENOENT') {
                return;
            }
            if (retries <= 0 || !['EBUSY', 'EMFILE', 'ENFILE', 'ENOTEMPTY', 'EPERM'].includes(error.code)) {
                throw error;
            }
        }
    }
}

function* copyTree(from, to, options, isRoot = true) {
    const { filter, errorOnExist, force, dereference, recursive, preserveTimestamps, verbatimSymlinks, mode } = options;

    if (filter !== undefined && !(yield filter(from, to))) {
        return;
    }

    const source = yield statCall(dereference ? 'stat' : 'lstat', from, { bigint: true });
    let target;

    try {
        target = yield statCall(dereference ? 'stat' : 'lstat', to, { bigint: true });
    } catch (error) {
        if (error.code !== 'ENOENT') {
            throw error;
        }
    }

    if (target !== undefined) {
        if (source.ino === target.ino && source.dev === target.dev) {
            throw new ERR_FS_CP_EINVAL('Invalid src or dest: src and dest cannot be the same');
        }
        if (source.isDirectory() && !target.isDirectory()) {
            throw new ERR_FS_CP_DIR_TO_NON_DIR(`Cannot overwrite non-directory ${to} with directory ${from}`);
        }
        if (!source.isDirectory() && target.isDirectory()) {
            throw new ERR_FS_CP_NON_DIR_TO_DIR(`Cannot overwrite directory ${to} with non-directory ${from}`);
        }
    }

    if (source.isDirectory()) {
        if (!recursive) {
            throw new ERR_FS_EISDIR(`Recursive option not enabled, cannot copy a directory: ${from}`);
        }

        const inside = pathModule.relative(pathModule.resolve(from), pathModule.resolve(to));

        if (isRoot && inside !== '' && !inside.startsWith('..') && !pathModule.isAbsolute(inside)) {
            throw new ERR_FS_CP_EINVAL(`Cannot copy ${from} to a subdirectory of self ${to}`);
        }
        if (target === undefined) {
            yield call('mkdirs', real(to), 'mkdir', { path: to, n0: 0o777 });
        }
        for (const { name } of yield listCall(from, 'opendir')) {
            yield copyTree(pathModule.join(from, name), pathModule.join(to, name), options, false);
        }
        // Last : it may be one nothing can be written in
        yield onPath('chmod', to, 'chmod', { n0: Number(source.mode) & 0o7777 });
        return;
    }

    if (isRoot) {
        yield call('mkdirs', real(pathModule.dirname(to)), 'mkdir', { path: to, n0: 0o777 });
    }

    if (target !== undefined) {
        if (!force) {
            if (errorOnExist) {
                throw new ERR_FS_CP_EEXIST(`Target already exists: cp returned EEXIST (${to} already exists) ${to}`);
            }
            return;
        }
        yield onPath('unlink', to, 'unlink');
    }

    if (source.isSymbolicLink()) {
        let link = yield onPath('readlink', from, 'readlink', { map: identity });

        if (!verbatimSymlinks && !pathModule.isAbsolute(link)) {
            link = pathModule.resolve(pathModule.dirname(from), link);
        }
        yield call('symlink', link, 'symlink', { target2: real(to), path: link, dest: to });
        return;
    }

    yield call('copyFile', real(from), 'cp', { target2: real(to), path: from, dest: to, n0: mode });

    if (preserveTimestamps) {
        yield onPath('utimes', to, 'utime', { n0: Number(source.atimeNs) / 1e9, n1: Number(source.mtimeNs) / 1e9 });
    }
}

function closing(fd) {
    return call('close', fd, 'close');
}

function* onFile(path, flags, mode, work) {
    const fd = yield onPath('open', path, 'open', { n0: flags, n1: mode, map: identity });

    try {
        return yield work(fd);
    } finally {
        yield closing(fd);
    }
}

/* A number, a FileHandle, or a path */
const fdOf = (target) => (typeof target == 'number' ? toFd(target) : target instanceof FileHandle ? target.fd : undefined);

function writeWhole(path, data, options, defaults) {
    options = toOptions(options, defaults);
    const { flush = false } = options;

    validateBoolean(flush, 'options.flush');
    data = toBytes(data, options.encoding);
    checkSignal(options.signal);

    const flags = toFlags(options.flag, 'options.flag'), mode = toMode(options.mode, 'mode', 0o666), fd = fdOf(path);
    const more = { buffers: data, n0: flags, n1: mode, n2: flush ? 1 : 0, map: () => checkSignal(options.signal) };

    return fd !== undefined ? call('writeFile', fd, 'write', more) : onPath('writeFile', path, 'open', more);
}

/* read(fd, buffer, offset, length, position), or an object of them */
function readCall(fd, buffer, offset, length, position) {
    fd = toFd(fd);

    if (arguments.length < 3 && !ArrayBuffer.isView(buffer)) {
        buffer ??= {};
        validateObject(buffer, 'options');
        ({ buffer = Buffer.alloc(16384), offset = 0, length, position = null } = buffer);
    } else if (arguments.length < 4 && offset !== null && offset !== undefined) {
        validateObject(offset, 'options');
        ({ offset = 0, length, position = null } = offset);
    } else if (offset !== null && typeof offset == 'object') {
        ({ offset = 0, length, position = null } = offset);
    }

    if (!ArrayBuffer.isView(buffer)) {
        throw new ERR_INVALID_ARG_TYPE('buffer', ['Buffer', 'TypedArray', 'DataView'], buffer);
    }

    offset ??= 0;
    validateInteger(offset, 'offset', 0);
    length ??= buffer.byteLength - offset;
    length |= 0;

    const result = (bytesRead) => ({ bytesRead, buffer });

    if (length === 0) {
        return result(0);
    }
    if (buffer.byteLength === 0) {
        throw new ERR_INVALID_ARG_VALUE('buffer', buffer, 'is empty and cannot be written');
    }
    if (offset > buffer.byteLength) {
        throw new ERR_OUT_OF_RANGE('offset', `<= ${buffer.byteLength}`, offset);
    }
    if (length < 0 || length > buffer.byteLength - offset) {
        throw new ERR_OUT_OF_RANGE('length', length < 0 ? '>= 0' : `<= ${buffer.byteLength - offset}`, length);
    }

    return call('read', fd, 'read', { buffers: bytesOf(buffer).subarray(offset, offset + length),
                                      n0: toPosition(position), map: result });
}

function toPosition(position) {
    if (position === undefined || position === null) {
        return -1;
    }
    if (typeof position == 'bigint') {
        position = Number(position);
    }
    validateInteger(position, 'position', -1);

    return position;
}

/* write(fd, buffer, offset, length, position), write(fd, string, position, encoding) */
function writeCall(fd, data, offset, length, position) {
    fd = toFd(fd);

    const result = (bytesWritten) => ({ bytesWritten, buffer: data });

    if (typeof data == 'string') {
        const bytes = toBytes(data, normalizeEncoding(length));

        return bytes.length === 0 ? result(0)
            : call('write', fd, 'write', { buffers: bytes, n0: typeof offset == 'number' ? offset : -1, map: result });
    }
    if (!ArrayBuffer.isView(data)) {
        throw new ERR_INVALID_ARG_TYPE('buffer', ['string', 'Buffer', 'TypedArray', 'DataView'], data);
    }
    if (offset !== null && typeof offset == 'object') {
        ({ offset = 0, length, position = null } = offset);
    }

    offset ??= 0;
    validateInteger(offset, 'offset', 0);

    if (offset > data.byteLength) {
        throw new ERR_OUT_OF_RANGE('offset', `<= ${data.byteLength}`, offset);
    }
    if (typeof length != 'number') {
        length = data.byteLength - offset;
    }
    if (length < 0 || length > data.byteLength - offset) {
        throw new ERR_OUT_OF_RANGE('length', length < 0 ? '>= 0' : `<= ${data.byteLength - offset}`, length);
    }

    return length === 0 ? result(0) : call('write', fd, 'write', {
        buffers: bytesOf(data).subarray(offset, offset + length), n0: typeof position == 'number' ? position : -1, map: result
    });
}

function vectorCall(op, fd, buffers, position, name) {
    fd = toFd(fd);

    if (!Array.isArray(buffers) || !buffers.every(ArrayBuffer.isView)) {
        throw new ERR_INVALID_ARG_TYPE('buffers', 'ArrayBufferView[]', buffers);
    }

    const result = (count) => ({ [name]: count, buffers });

    return buffers.length === 0 ? result(0)
        : call(op, fd, op, { buffers, n0: typeof position == 'number' ? position : -1, map: result });
}

/* The name its result has : what was relative stays so */
const asGiven = (path) => (result) => {
    const prefix = real(path).slice(0, real(path).length - path.length);

    return prefix !== '' && result?.startsWith(prefix) ? result.slice(prefix.length) : result;
};

function chownCall(op, target, uid, gid, syscall) {
    validateInteger(uid, 'uid', -1, 4294967295);
    validateInteger(gid, 'gid', -1, 4294967295);

    const more = { n0: uid, n1: gid };

    return op === 'fchown' ? call(op, toFd(target), syscall, more) : onPath(op, target, syscall, more);
}

function timesCall(op, target, atime, mtime, syscall) {
    const more = { n0: toTime(atime, 'atime'), n1: toTime(mtime, 'mtime') };

    return op === 'futimes' ? call(op, toFd(target), syscall, more) : onPath(op, target, syscall, more);
}

const work = {
    access(path, mode = constants.F_OK) {
        validateInteger(mode, 'mode', 0, 7);
        return onPath('access', path, 'access', { n0: mode });
    },
    appendFile: (path, data, options) => writeWhole(path, data, options, { encoding: 'utf8', mode: 0o666, flag: 'a' }),
    chmod: (path, mode) => onPath('chmod', path, 'chmod', { n0: toMode(mode) }),
    chown: (path, uid, gid) => chownCall('chown', path, uid, gid, 'chown'),
    close: (fd) => closing(toFd(fd)),
    copyFile(from, to, mode = 0) {
        from = toPath(from, 'src');
        to = toPath(to, 'dest');
        validateInteger(mode, 'mode', 0, 7);

        return call('copyFile', real(from), 'copyfile', { target2: real(to), path: from, dest: to, n0: mode });
    },
    cp(from, to, options = {}) {
        validateObject(options, 'options');
        options = { dereference: false, errorOnExist: false, filter: undefined, force: true, preserveTimestamps: false,
                    recursive: false, verbatimSymlinks: false, mode: 0, ...options };

        for (const name of ['dereference', 'errorOnExist', 'force', 'preserveTimestamps', 'recursive', 'verbatimSymlinks']) {
            validateBoolean(options[name], `options.${name}`);
        }
        if (options.filter !== undefined) {
            validateFunction(options.filter, 'options.filter');
        }
        return copyTree(toPath(from, 'src'), toPath(to, 'dest'), options);
    },
    fchmod: (fd, mode) => call('fchmod', toFd(fd), 'fchmod', { n0: toMode(mode) }),
    fchown: (fd, uid, gid) => chownCall('fchown', fd, uid, gid, 'fchown'),
    fdatasync: (fd) => call('fsync', toFd(fd), 'fdatasync', { n0: 1 }),
    fstat: (fd, options) => statCall('fstat', fd, options),
    fsync: (fd) => call('fsync', toFd(fd), 'fsync', { n0: 0 }),
    ftruncate(fd, length = 0) {
        validateInteger(length, 'len');
        return call('ftruncate', toFd(fd), 'ftruncate', { n0: Math.max(0, length) });
    },
    futimes: (fd, atime, mtime) => timesCall('futimes', fd, atime, mtime, 'futime'),
    lchown: (path, uid, gid) => chownCall('lchown', path, uid, gid, 'lchown'),
    link(from, to) {
        from = toPath(from, 'existingPath');
        to = toPath(to, 'newPath');

        return call('link', real(from), 'link', { target2: real(to), path: from, dest: to });
    },
    lstat: (path, options) => statCall('lstat', path, options),
    lutimes: (path, atime, mtime) => timesCall('lutimes', path, atime, mtime, 'lutime'),
    mkdir(path, options) {
        const { recursive = false, mode } = options !== null && typeof options == 'object' ? options : { mode: options };

        validateBoolean(recursive, 'options.recursive');
        path = toPath(path);

        return onPath(recursive ? 'mkdirs' : 'mkdir', path, 'mkdir', {
            n0: toMode(mode, 'mode', 0o777), map: recursive ? asGiven(path) : undefined
        });
    },
    mkdtemp(prefix, options) {
        const name = encoded(toOptions(options));

        prefix = toPath(prefix, 'prefix');

        return call('mkdtemp', real(`${prefix}XXXXXX`), 'mkdtemp', {
            path: `${prefix}XXXXXX`, map: (path) => name(prefix + path.slice(-6))
        });
    },
    open(path, flags = 'r', mode = 0o666) {
        return onPath('open', path, 'open', { n0: toFlags(flags), n1: toMode(mode, 'mode', 0o666), map: identity });
    },
    opendir(path, options) {
        options = toOptions(options, { encoding: 'utf8' });
        path = toPath(path);

        if (options.bufferSize !== undefined) {
            validateUint32(options.bufferSize, 'options.bufferSize', true);
        }

        const entries = options.recursive ? readTree(path, { withFileTypes: true }, encoded(options)) : listCall(path, 'opendir');

        return (function*() {
            const found = yield entries;

            return new Dir(path, options.recursive ? found
                : found.map(({ name, type }) => new Dirent(encoded(options)(name), path, type)));
        })();
    },
    readFile(path, options) {
        options = toOptions(options, { flag: 'r' });

        const { encoding, signal } = options;
        const fd = fdOf(path), n0 = toFlags(options.flag, 'options.flag');
        const map = (bytes) => {
            checkSignal(signal);
            return encoding && encoding !== 'buffer' ? viewOf(bytes).toString(encoding) : viewOf(bytes);
        };

        checkSignal(signal);

        return fd !== undefined ? call('readFile', fd, 'read', { n0, map }) : onPath('readFile', path, 'open', { n0, map });
    },
    read: readCall,
    readdir(path, options) {
        options = toOptions(options, { encoding: 'utf8' });

        /* What the entries say they are in */
        const given = Buffer.isBuffer(path) ? path : toPath(path);
        const name = encoded(options);

        path = toPath(path);

        if (options.recursive !== undefined && options.recursive !== null) {
            validateBoolean(options.recursive, 'options.recursive');
        }
        if (options.recursive) {
            return readTree(given, options, name);
        }
        if (options.withFileTypes) {
            return (function*() {
                return (yield listCall(path, 'scandir')).map((entry) => new Dirent(name(entry.name), given, entry.type));
            })();
        }

        return onPath('list', path, 'scandir', { map: ([names]) => (name('a') === 'a' ? names : names.map(name)) });
    },
    readlink: (path, options) => onPath('readlink', path, 'readlink', { map: encoded(toOptions(options)) }),
    readv: (fd, buffers, position) => vectorCall('read', fd, buffers, position, 'bytesRead'),
    realpath(path, options) {
        const map = encoded(toOptions(options));

        path = toPath(path);

        // As the one of Node.js, that walks the path : it's what the errors say
        return call('realpath', real(path) || process.cwd(), 'lstat', { path: pathModule.resolve(path), map });
    },
    rename(from, to) {
        from = toPath(from, 'oldPath');
        to = toPath(to, 'newPath');

        return call('rename', real(from), 'rename', { target2: real(to), path: from, dest: to });
    },
    rm(path, options = {}) {
        validateObject(options, 'options');
        options = { force: false, recursive: false, maxRetries: 0, retryDelay: 100, ...options };
        validateBoolean(options.force, 'options.force');
        validateBoolean(options.recursive, 'options.recursive');
        validateInt32(options.retryDelay, 'options.retryDelay', 0);
        validateUint32(options.maxRetries, 'options.maxRetries');

        return removeTree(toPath(path), options);
    },
    rmdir(path, options) {
        if (options?.recursive !== undefined) {
            throw new ERR_INVALID_ARG_VALUE('options.recursive', options.recursive, 'is no longer supported');
        }
        return onPath('rmdir', path, 'rmdir');
    },
    stat: (path, options) => statCall('stat', path, options),
    statfs(path, options) {
        const bigint = options?.bigint === true;

        return onPath('statfs', path, 'statfs', { map(values) {
            const [type, bsize, blocks, bfree, bavail, all, ffree, frsize] = bigint ? values : Array.from(values, Number);

            return Object.assign(new StatFs(), { type, bsize, frsize, blocks, bfree, bavail, files: all, ffree });
        } });
    },
    symlink(target, path, type) {
        target = toPath(target, 'target');
        path = toPath(path);

        if (type !== undefined && type !== null && !['dir', 'file', 'junction'].includes(type)) {
            throw new ERR_INVALID_ARG_VALUE('type', type, "must be one of: 'dir', 'file', 'junction', null, undefined");
        }

        const make = (kind) => call('symlink', kind === 2 ? pathModule.resolve(pathModule.dirname(path), target) : target,
                                    'symlink', { target2: real(path), path: target, dest: path, n0: kind });

        if (!isWindows || type) {
            return make(!isWindows ? 0 : type === 'dir' ? 1 : type === 'junction' ? 2 : 0);
        }

        // There a link says what it leads to
        return (function*() {
            let isDir = false;

            try {
                isDir = (yield statCall('stat', pathModule.resolve(pathModule.dirname(path), target))).isDirectory();
            } catch {}

            yield make(isDir ? 1 : 0);
        })();
    },
    truncate(path, length = 0) {
        validateInteger(length, 'len');
        return onFile(toPath(path), O_RDWR, 0o666, (fd) => work.ftruncate(fd, length));
    },
    unlink: (path) => onPath('unlink', path, 'unlink'),
    utimes: (path, atime, mtime) => timesCall('utimes', path, atime, mtime, 'utime'),
    write: writeCall,
    writeFile: (path, data, options) => writeWhole(path, data, options, { encoding: 'utf8', mode: 0o666, flag: 'w' }),
    writev: (fd, buffers, position) => vectorCall('write', fd, buffers, position, 'bytesWritten')
};

/* macOS only : a mode of a link */
if (constants.O_SYMLINK !== undefined) {
    work.lchmod = (path, mode) => {
        mode = toMode(mode);
        return onFile(toPath(path), O_WRONLY | constants.O_SYMLINK, 0, (fd) => work.fchmod(fd, mode));
    };
}

class StatFs {}
// }}}

// {{{ The three forms
const fs = {}, promises = {};

/* What the callback of these gets */
const kSpread = {
    read: ({ bytesRead, buffer }) => [bytesRead, buffer],
    readv: ({ bytesRead, buffers }) => [bytesRead, buffers],
    write: ({ bytesWritten, buffer }) => [bytesWritten, buffer],
    writev: ({ bytesWritten, buffers }) => [bytesWritten, buffers]
};
/* The ones whose result has a meaning */
const kVoid = new Set(['access', 'appendFile', 'chmod', 'chown', 'close', 'copyFile', 'cp', 'fchmod', 'fchown', 'fdatasync',
                       'fsync', 'ftruncate', 'futimes', 'lchmod', 'lchown', 'link', 'lutimes', 'rename', 'rm', 'rmdir',
                       'symlink', 'truncate', 'unlink', 'utimes', 'writeFile']);

/* |make| : without one, a wrong argument is said first */
function takeCallback(args, make) {
    const callback = args.at(-1);

    if (typeof callback != 'function') {
        make(...args);
        throw new ERR_INVALID_ARG_TYPE('cb', 'function', callback);
    }
    args.pop();

    return callback;
}

for (const name of Object.keys(work)) {
    const make = work[name], spread = kSpread[name], isVoid = kVoid.has(name);

    fs[name] = { [name](...args) {
        const callback = takeCallback(args, make);
        let task;

        try {
            task = make(...args);
        } catch (error) {
            /* What is wrong is thrown, what was stopped before it started is told */
            if (error.name !== 'AbortError') {
                throw error;
            }
            native.nextTick(callback, [error]);
            return;
        }

        run(task, (error, value) => {
            if (error) {
                callback(error);
            } else if (isVoid) {
                callback(null);
            } else if (spread !== undefined) {
                callback(null, ...spread(value));
            } else {
                callback(null, value);
            }
        });
    } }[name];

    fs[`${name}Sync`] = { [`${name}Sync`]: (...args) => runSync(make(...args)) }[`${name}Sync`];

    if (spread !== undefined) {
        const all = (...args) => promised(make(...args));

        Object.defineProperty(fs[name], kPromisify, { value: all });
        fs[`${name}Sync`] = { [`${name}Sync`]: (...args) => spread(runSync(make(...args)))[0] }[`${name}Sync`];
    }
}

/* The ones that have no file there */
for (const name of ['access', 'appendFile', 'chmod', 'chown', 'copyFile', 'cp', 'lchmod', 'lchown', 'link', 'lstat',
                    'lutimes', 'mkdir', 'mkdtemp', 'opendir', 'readFile', 'readdir', 'readlink', 'realpath', 'rename', 'rm',
                    'rmdir', 'stat', 'statfs', 'symlink', 'truncate', 'unlink', 'utimes', 'writeFile']) {
    const make = work[name];

    promises[name] = { async [name](...args) {
        if (make === undefined) {
            throw new ERR_METHOD_NOT_IMPLEMENTED(`${name}()`);
        }
        return promised(make(...args));
    } }[name];
}

const nativeRealpath = (path, options) => onPath('realpath', path, 'realpath', { map: encoded(toOptions(options)) });

fs.realpath.native = (...args) => {
    const callback = takeCallback(args, nativeRealpath);

    run(nativeRealpath(...args), callback);
};
fs.realpathSync.native = (...args) => runSync(nativeRealpath(...args));

fs.exists = function exists(path, callback) {
    validateFunction(callback, 'cb');

    let task;

    try {
        task = work.access(path);
    } catch {
        callback(false);
        return;
    }
    run(task, (error) => callback(!error));
};
Object.defineProperty(fs.exists, kPromisify, { value: (path) => new Promise((resolve) => fs.exists(path, resolve)) });

fs.existsSync = function existsSync(path) {
    try {
        runSync(work.access(path));
        return true;
    } catch {
        return false;
    }
};

// }}}

// {{{ Data that comes in pieces, for fs.promises.writeFile()
const isPieces = (data) => data !== null && typeof data == 'object' && !ArrayBuffer.isView(data)
    && (typeof data[Symbol.asyncIterator] == 'function' || typeof data[Symbol.iterator] == 'function');

async function writePieces(handle, data, options) {
    for await (const piece of data) {
        checkSignal(options.signal);

        for (let bytes = bytesOf(toBytes(piece, options.encoding)); bytes.length > 0;) {
            const { bytesWritten } = await promised(writeCall(handle.fd, bytes));

            bytes = bytes.subarray(bytesWritten);
        }
    }
    checkSignal(options.signal);
}

function withPieces(name, flag) {
    const whole = promises[name];

    promises[name] = { async [name](path, data, options) {
        if (!isPieces(data)) {
            return whole(path, data, options);
        }

        options = toOptions(options, { encoding: 'utf8', mode: 0o666, flag });
        checkSignal(options.signal);

        if (path instanceof FileHandle) {
            return writePieces(path, data, options);
        }

        const handle = await promises.open(path, options.flag, options.mode);

        try {
            await writePieces(handle, data, options);
        } finally {
            await handle.close();
        }
    } }[name];
}

withPieces('writeFile', 'w');
withPieces('appendFile', 'a');
// }}}

// {{{ FileHandle
/* A stream uses it : it's closed once none does */
const kRef = Symbol('ref'), kUnref = Symbol('unref');

class FileHandle extends EventEmitter {
    #fd;
    #closing;
    #refs = 1;
    #closed;

    constructor(fd) {
        super();
        this.#fd = fd;
    }

    get fd() {
        return this.#fd;
    }

    #run(name, ...args) {
        if (this.#fd === -1) {
            const error = new Error('file closed');

            error.code = 'EBADF';
            error.syscall = name;
            return Promise.reject(error);
        }

        try {
            return promised(work[name](this.#fd, ...args));
        } catch (error) {
            return Promise.reject(error);
        }
    }

    read(...args) {
        return this.#run('read', ...(args.length === 0 ? [{}] : args));
    }
    readv(...args) { return this.#run('readv', ...args); }
    write(...args) { return this.#run('write', ...args); }
    writev(...args) { return this.#run('writev', ...args); }
    readFile(options) { return this.#run('readFile', options); }
    stat(options) { return this.#run('fstat', options); }
    truncate(length) { return this.#run('ftruncate', length); }
    utimes(atime, mtime) { return this.#run('futimes', atime, mtime); }
    chmod(mode) { return this.#run('fchmod', mode); }
    chown(uid, gid) { return this.#run('fchown', uid, gid); }
    sync() { return this.#run('fsync'); }
    datasync() { return this.#run('fdatasync'); }

    writeFile(data, options) {
        return isPieces(data) ? promises.writeFile(this, data, options) : this.#run('writeFile', data, options);
    }
    appendFile(data, options) {
        return isPieces(data) ? promises.appendFile(this, data, options) : this.#run('appendFile', data, options);
    }

    async *readLines(options) {
        const { StringDecoder } = require('string_decoder');
        const decoder = new StringDecoder(options?.encoding ?? 'utf8');
        let rest = '';

        for await (const chunk of this.createReadStream({ ...options, encoding: undefined })) {
            const lines = (rest + decoder.write(chunk)).split(/\r\n|\n|\r(?!$)/);

            rest = lines.pop();
            yield* lines;
        }
        rest += decoder.end();

        if (rest !== '') {
            yield rest.replace(/\r$/, '');
        }
    }

    createReadStream(options) {
        return new (streams().ReadStream)(undefined, { ...options, fd: this });
    }
    createWriteStream(options) {
        return new (streams().WriteStream)(undefined, { ...options, fd: this });
    }

    close() {
        if (this.#closing !== undefined) {
            return this.#closing;
        }
        if (this.#fd === -1) {
            return Promise.resolve();
        }

        this.#closed = Promise.withResolvers();
        this.#closing = this.#closed.promise.finally(() => { this.#closing = undefined; });
        this[kUnref]();
        this.emit('close');

        return this.#closing;
    }

    [kRef]() {
        this.#refs++;
    }

    [kUnref]() {
        if (--this.#refs === 0) {
            const fd = this.#fd;

            this.#fd = -1;
            promised(closing(fd)).then(this.#closed?.resolve, this.#closed?.reject);
        }
    }

    [Symbol.asyncDispose]() {
        return this.close();
    }
}

promises.open = async function open(path, flags, mode) {
    return new FileHandle(await promised(work.open(path, flags, mode)));
};
// }}}

// {{{ Dir
class Dir {
    #path;
    #entries;
    #closed = false;

    constructor(path, entries) {
        if (entries === undefined) {
            throw new ERR_MISSING_ARGS('handle');
        }
        this.#path = path;
        this.#entries = entries;
    }

    get path() {
        return this.#path;
    }

    #check() {
        if (this.#closed) {
            throw new ERR_DIR_CLOSED();
        }
    }

    readSync() {
        this.#check();
        return this.#entries.shift() ?? null;
    }

    read(callback) {
        if (callback === undefined) {
            return this.#closed ? Promise.reject(new ERR_DIR_CLOSED()) : Promise.resolve(this.readSync());
        }
        validateFunction(callback, 'cb');
        this.#check();
        native.nextTick(callback, [null, this.readSync()]);
    }

    closeSync() {
        this.#check();
        this.#closed = true;
        this.#entries = [];
    }

    close(callback) {
        if (callback === undefined) {
            try {
                this.closeSync();
                return Promise.resolve();
            } catch (error) {
                return Promise.reject(error);
            }
        }
        validateFunction(callback, 'cb');

        try {
            this.closeSync();
            native.nextTick(callback, [null]);
        } catch (error) {
            native.nextTick(callback, [error]);
        }
    }

    async *entries() {
        try {
            for (let entry; (entry = await this.read()) !== null;) {
                yield entry;
            }
        } finally {
            if (!this.#closed) {
                this.closeSync();
            }
        }
    }

    [Symbol.dispose]() {
        if (!this.#closed) {
            this.closeSync();
        }
    }

    async [Symbol.asyncDispose]() {
        this[Symbol.dispose]();
    }
}

Dir.prototype[Symbol.asyncIterator] = Dir.prototype.entries;
// }}}

// {{{ Watching
class FSWatcher extends EventEmitter {
    #ids = new Map();
    #closed = false;
    #name;

    start(path, options) {
        this.#name = encoded(options);

        const id = this.#watch(real(path), options.recursive);

        if (id === -ENOSYS && options.recursive) {
            /* Linux : each directory by itself */
            this.#watchTree(real(path), '');
            return;
        }
        if (id < 0) {
            const error = uvException({ errno: id, syscall: 'watch', path });

            error.filename = path;
            throw error;
        }
        this.#listen(id, '');
    }

    #watch(path, recursive) {
        return native.watch(path, recursive === true);
    }

    #listen(id, prefix, added) {
        this.#ids.set(prefix, id);
        native.handlers[native.kinds.watch].set(id, (failed, renamed, name) => {
            if (failed < 0) {
                this.emit('error', uvException({ errno: failed, syscall: 'watch' }));
                return;
            }

            const path = name === '' ? prefix : prefix === '' ? name : pathModule.join(prefix, name);

            if (renamed && added !== undefined) {
                added(path);
            }
            this.emit('change', renamed ? 'rename' : 'change', path === '' ? null : this.#name(path));
        });
    }

    #watchTree(root, prefix) {
        const path = prefix === '' ? root : pathModule.join(root, prefix);
        const id = this.#watch(path, false);

        if (id < 0) {
            if (prefix === '') {
                throw uvException({ errno: id, syscall: 'watch', path: root });
            }
            return;
        }

        this.#listen(id, prefix, (changed) => {
            const stats = fs.lstatSync(pathModule.join(root, changed), { throwIfNoEntry: false });
            const known = this.#ids.has(changed);

            if (stats?.isDirectory() && !known) {
                this.#watchTree(root, changed);
            } else if (stats === undefined && known) {
                for (const [dir, watched] of this.#ids) {
                    if (dir === changed || dir.startsWith(`${changed}/`)) {
                        this.#ids.delete(dir);
                        this.#drop(watched);
                    }
                }
            }
        });

        let entries = [];

        try {
            entries = fs.readdirSync(path, { withFileTypes: true });
        } catch {}

        for (const entry of entries) {
            if (entry.isDirectory()) {
                this.#watchTree(root, pathModule.join(prefix, entry.name));
            }
        }
    }

    #drop(id) {
        native.unwatch(id);
        native.handlers[native.kinds.watch].delete(id);
    }

    close() {
        if (this.#closed) {
            return;
        }
        this.#closed = true;

        for (const id of this.#ids.values()) {
            this.#drop(id);
        }
        this.#ids.clear();
        native.nextTick(() => this.emit('close'), []);
    }

    ref() {
        return this;
    }

    unref() {
        return this;
    }

    [Symbol.dispose]() {
        this.close();
    }
}

fs.watch = function watch(path, options, listener) {
    if (typeof options == 'function') {
        listener = options;
        options = undefined;
    }
    options = toOptions(options, { persistent: true, recursive: false, encoding: 'utf8' });

    if (options.recursive !== undefined) {
        validateBoolean(options.recursive, 'options.recursive');
    }
    path = toPath(path, 'filename');

    const watcher = new FSWatcher();

    watcher.start(path, options);

    if (listener !== undefined) {
        validateFunction(listener, 'listener');
        watcher.on('change', listener);
    }
    if (options.signal) {
        if (options.signal.aborted) {
            native.nextTick(() => watcher.close(), []);
        } else {
            const abort = () => watcher.close();

            options.signal.addEventListener('abort', abort, { once: true });
            watcher.once('close', () => options.signal.removeEventListener('abort', abort));
        }
    }

    return watcher;
};

promises.watch = async function* watch(path, options = {}) {
    options = toOptions(options);
    checkSignal(options.signal);

    for (const name of ['persistent', 'recursive']) {
        if (options[name] !== undefined) {
            validateBoolean(options[name], `options.${name}`);
        }
    }
    if (options.maxQueue !== undefined) {
        validateInteger(options.maxQueue, 'options.maxQueue', 1);
    }
    if (options.overflow !== undefined && options.overflow !== 'ignore' && options.overflow !== 'throw') {
        throw new ERR_INVALID_ARG_VALUE('options.overflow', options.overflow, "must be one of: 'ignore', 'throw'");
    }

    const { signal, ...rest } = options;
    const watcher = fs.watch(path, rest);

    try {
        for await (const [eventType, filename] of EventEmitter.on(watcher, 'change', { signal })) {
            yield { eventType, filename };
        }
    } finally {
        watcher.close();
    }
};

/* Looks at a file again and again */
class StatWatcher extends EventEmitter {
    #timer;
    #previous;

    start(path, options) {
        const look = () => run(work.stat(path, { bigint: options.bigint }), (error, stats) => {
            if (this.#timer === undefined) {
                return;
            }

            const now = error ? new (options.bigint ? BigIntStats : Stats)(new (options.bigint ? BigInt64Array : Float64Array)(18))
                : stats;
            const before = this.#previous;

            this.#previous = now;

            /* The first time only says that there is no such file */
            if (before === undefined ? error : ['mtimeMs', 'ctimeMs', 'size', 'ino', 'mode', 'nlink', 'uid', 'gid', 'dev']
                .some((name) => before[name] !== now[name])) {
                this.emit('change', now, before ?? now);
            }
        });

        this.#timer = setInterval(look, options.interval);
        look();
    }

    stop() {
        if (this.#timer === undefined) {
            return;
        }
        clearInterval(this.#timer);
        this.#timer = undefined;
        native.nextTick(() => this.emit('stop'), []);
    }

    ref() {
        return this;
    }

    unref() {
        return this;
    }
}

const statWatchers = new Map();

fs.watchFile = function watchFile(path, options, listener) {
    if (typeof options == 'function') {
        listener = options;
        options = {};
    }
    path = pathModule.resolve(toPath(path, 'filename'));
    validateFunction(listener, 'listener');
    options = { interval: 5007, bigint: false, ...options };

    let watcher = statWatchers.get(path);

    if (watcher === undefined) {
        watcher = new StatWatcher();
        watcher.start(path, options);
        statWatchers.set(path, watcher);
    }
    watcher.on('change', listener);

    return watcher;
};

fs.unwatchFile = function unwatchFile(path, listener) {
    path = pathModule.resolve(toPath(path, 'filename'));

    const watcher = statWatchers.get(path);

    if (watcher === undefined) {
        return;
    }
    if (listener !== undefined) {
        watcher.removeListener('change', listener);
    } else {
        watcher.removeAllListeners('change');
    }
    if (watcher.listenerCount('change') === 0) {
        watcher.stop();
        statWatchers.delete(path);
    }
};
// }}}

// {{{ Streams
/* The streams are only loaded by what uses one */
const streams = () => require('internal/fs_streams');

const lazyClass = (name) => new Proxy(function() {}, {
    construct: (_, args, target) => Reflect.construct(streams()[name], args, target === fs[name] ? streams()[name] : target),
    /* (a class of before |class| calls it on its own object) */
    apply: (_, self, args) => streams()[name].apply(self, args),
    get: (_, key) => streams()[name][key],
    has: (_, key) => key in streams()[name]
});

fs.ReadStream = fs.FileReadStream = lazyClass('ReadStream');
fs.WriteStream = fs.FileWriteStream = lazyClass('WriteStream');
fs.createReadStream = function createReadStream(path, options) {
    return new (streams().ReadStream)(path, options);
};
fs.createWriteStream = function createWriteStream(path, options) {
    return new (streams().WriteStream)(path, options);
};
// }}}

promises.constants = constants;
Object.assign(fs, { constants, promises, Stats, Dirent, Dir, _toUnixTimestamp: toTime });

/* For the streams */
/* For the other modules, not for applications */
native.fs = { toPath, toOptions, FileHandle, kRef, kUnref };

module.exports = fs;
