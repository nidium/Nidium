'use strict';

/*
    gzip and deflate, both ways, and brotli to decompress : what nidium has anyway (Core/Compressor). A function that
    takes a callback does all its work in a thread, a stream does each of its chunks there.
*/

const { Transform, finished } = require('stream');
const { Buffer, kMaxLength } = require('buffer');
const {
    codes: { ERR_BROTLI_INVALID_PARAM, ERR_BUFFER_TOO_LARGE, ERR_INVALID_ARG_TYPE, ERR_OUT_OF_RANGE,
             ERR_STREAM_DESTROYED, ERR_TRAILING_JUNK_AFTER_STREAM_END },
    validateFunction, validateUint32
} = require('internal/errors');

const constants = Object.freeze({
    Z_NO_FLUSH: 0, Z_PARTIAL_FLUSH: 1, Z_SYNC_FLUSH: 2, Z_FULL_FLUSH: 3, Z_FINISH: 4, Z_BLOCK: 5,
    Z_OK: 0, Z_STREAM_END: 1, Z_NEED_DICT: 2, Z_ERRNO: -1, Z_STREAM_ERROR: -2, Z_DATA_ERROR: -3, Z_MEM_ERROR: -4,
    Z_BUF_ERROR: -5, Z_VERSION_ERROR: -6,
    Z_NO_COMPRESSION: 0, Z_BEST_SPEED: 1, Z_BEST_COMPRESSION: 9, Z_DEFAULT_COMPRESSION: -1,
    Z_FILTERED: 1, Z_HUFFMAN_ONLY: 2, Z_RLE: 3, Z_FIXED: 4, Z_DEFAULT_STRATEGY: 0,
    DEFLATE: 1, INFLATE: 2, GZIP: 3, GUNZIP: 4, DEFLATERAW: 5, INFLATERAW: 6, UNZIP: 7, BROTLI_DECODE: 8,
    Z_MIN_WINDOWBITS: 8, Z_MAX_WINDOWBITS: 15, Z_DEFAULT_WINDOWBITS: 15,
    Z_MIN_CHUNK: 64, Z_MAX_CHUNK: Infinity, Z_DEFAULT_CHUNK: 16384,
    Z_MIN_MEMLEVEL: 1, Z_MAX_MEMLEVEL: 9, Z_DEFAULT_MEMLEVEL: 8,
    Z_MIN_LEVEL: -1, Z_MAX_LEVEL: 9, Z_DEFAULT_LEVEL: -1,
    BROTLI_OPERATION_PROCESS: 0, BROTLI_OPERATION_FLUSH: 1, BROTLI_OPERATION_FINISH: 2, BROTLI_OPERATION_EMIT_METADATA: 3,
    BROTLI_DECODER_PARAM_DISABLE_RING_BUFFER_REALLOCATION: 0, BROTLI_DECODER_PARAM_LARGE_WINDOW: 1
});

const {
    Z_NO_FLUSH, Z_PARTIAL_FLUSH, Z_SYNC_FLUSH, Z_FULL_FLUSH, Z_FINISH, Z_BLOCK, Z_DEFAULT_CHUNK, Z_MIN_CHUNK,
    INFLATE, GZIP, GUNZIP, UNZIP, BROTLI_DECODE
} = constants;

// Both ways, as in Node.js
const codes = {};

for (const name of ['Z_OK', 'Z_STREAM_END', 'Z_NEED_DICT', 'Z_ERRNO', 'Z_STREAM_ERROR', 'Z_DATA_ERROR', 'Z_MEM_ERROR',
                    'Z_BUF_ERROR', 'Z_VERSION_ERROR']) {
    codes[name] = constants[name];
    codes[constants[name]] = name;
}
Object.freeze(codes);

const kFlushFlag = Symbol('flush');
// From the one that does the least
const kFlushOrder = [Z_NO_FLUSH, Z_BLOCK, Z_PARTIAL_FLUSH, Z_SYNC_FLUSH, Z_FULL_FLUSH, Z_FINISH];
const isView = ArrayBuffer.isView;
const isArrayBuffer = (value) => value instanceof ArrayBuffer
    || (typeof SharedArrayBuffer != 'undefined' && value instanceof SharedArrayBuffer);

// {{{ Options
function range(value, name, min, max, otherwise) {
    if (value === undefined || Number.isNaN(value)) {
        return otherwise;
    }
    if (typeof value != 'number') {
        throw new ERR_INVALID_ARG_TYPE(name, 'number', value);
    }
    if (value < min || value > max) {
        throw new ERR_OUT_OF_RANGE(name, max === Infinity ? `>= ${min}` : `>= ${min} and <= ${max}`, value);
    }

    return value;
}

/* What the options of an application say, checked */
function configure(mode, options) {
    const brotli = mode === BROTLI_DECODE, last = brotli ? 3 : Z_BLOCK;
    const config = {
        mode,
        chunkSize: range(options?.chunkSize, 'options.chunkSize', Z_MIN_CHUNK, Infinity, Z_DEFAULT_CHUNK),
        flush: range(options?.flush, 'options.flush', 0, last, 0),
        finishFlush: range(options?.finishFlush, 'options.finishFlush', 0, last, brotli ? 2 : Z_FINISH),
        fullFlush: brotli ? 1 : Z_FULL_FLUSH,
        maxOutputLength: range(options?.maxOutputLength, 'options.maxOutputLength', 1, kMaxLength, kMaxLength),
        rejectGarbage: options?.rejectGarbageAfterEnd === true,
        windowBits: 0, level: -1, memLevel: 8, strategy: 0, dictionary: undefined, params: undefined
    };

    if (brotli) {
        config.params = [];

        for (const key of Object.keys(options?.params ?? {})) {
            const value = options.params[key];

            if (Number.isNaN(+key) || key < 0 || key > 1) {
                throw new ERR_BROTLI_INVALID_PARAM(key);
            }
            if (typeof value != 'number' && typeof value != 'boolean') {
                throw new ERR_INVALID_ARG_TYPE('options.params[key]', 'number', value);
            }
            config.params.push(+key, +value);
        }

        return config;
    }

    // Without it, what decompresses takes the one of the data
    if (options?.windowBits || (mode !== INFLATE && mode !== GUNZIP && mode !== UNZIP)) {
        config.windowBits = range(options?.windowBits, 'options.windowBits', mode === GZIP ? 9 : 8, 15, 15);
    }

    config.level = range(options?.level, 'options.level', -1, 9, -1);
    config.memLevel = range(options?.memLevel, 'options.memLevel', 1, 9, 8);
    config.strategy = range(options?.strategy, 'options.strategy', 0, 4, 0);

    const dictionary = options?.dictionary;

    if (dictionary !== undefined) {
        if (isArrayBuffer(dictionary)) {
            config.dictionary = Buffer.from(dictionary);
        } else if (isView(dictionary)) {
            config.dictionary = dictionary;
        } else {
            throw new ERR_INVALID_ARG_TYPE('options.dictionary', ['Buffer', 'TypedArray', 'DataView', 'ArrayBuffer'], dictionary);
        }
    }

    return config;
}

const create = ({ mode, windowBits, level, memLevel, strategy, dictionary, params, rejectGarbage }) =>
    native.compressor(mode, windowBits, level, memLevel, strategy, dictionary, params, !rejectGarbage);
// }}}

function failure([errno, code, message]) {
    const error = new Error(message);

    error.errno = errno;
    error.code = code;

    return error;
}

const toBuffer = (bytes) => Buffer.from(bytes.buffer, bytes.byteOffset, bytes.byteLength);

// {{{ Streams
/* What a stream has of the native side : freed when it's closed, once no thread uses it */
class Handle {
    #compressor;
    #config;
    #busy = false;
    #closed = false;

    constructor(config) {
        this.#compressor = create(config);
        this.#config = config;
    }

    /* |callback| gets the result, without one it's returned */
    run(bytes, flush, limit, callback) {
        if (this.#busy) {
            throw new Error('A chunk is being processed');
        }
        if (callback === undefined) {
            return native.compress(0, this.#compressor, bytes, flush, limit);
        }

        this.#busy = true;
        native.compress(native.once((result) => {
            this.#busy = false;
            if (this.#closed) {
                this.#compressor = undefined;
            }
            callback(result);
        }), this.#compressor, bytes, flush, limit);

        return undefined;
    }

    reset() {
        if (this.#busy) {
            throw new Error('A chunk is being processed');
        }
        native.setCompressor(this.#compressor);
    }

    params(level, strategy) {
        return native.setCompressor(this.#compressor, level, strategy);
    }

    close() {
        this.#closed = true;
        if (!this.#busy && this.#compressor !== undefined) {
            // Its memory now, not when the garbage collector sees it
            native.setCompressor(this.#compressor);
            this.#compressor = undefined;
        }
    }
}

const strongest = (a, b, brotli) => (brotli ? Math.max(a, b)
    : kFlushOrder.indexOf(a) > kFlushOrder.indexOf(b) ? a : b);

/* Chunks of chunkSize at most, each asked when the one before was given */
function processChunk(stream, chunk, flush, callback) {
    const handle = stream._handle;

    if (!handle) {
        native.nextTick(callback, []);
        return;
    }

    const step = (result) => {
        // Closed meanwhile
        if (stream.destroyed) {
            callback();
            return;
        }
        if (typeof result[0] == 'number') {
            stream.destroy(failure(result));
            return;
        }

        const [bytes, left, ended] = result;
        const full = bytes.byteLength === stream._chunkSize;

        stream.bytesWritten += chunk.byteLength - left;
        chunk = chunk.subarray(chunk.byteLength - left);

        if (bytes.byteLength > 0) {
            stream.push(toBuffer(bytes));
            // (a listener can close it)
            if (stream.destroyed) {
                callback();
                return;
            }
        }

        if (full && (!ended || stream._mode === GUNZIP || stream._mode === UNZIP)) {
            handle.run(chunk, flush, stream._chunkSize, step);
            return;
        }
        if (left > 0) {
            // What follows the end of the data
            if (stream._rejectGarbage) {
                stream.destroy(new ERR_TRAILING_JUNK_AFTER_STREAM_END());
                return;
            }
            stream.push(null);
        }

        callback();
    };

    chunk = isView(chunk) ? new Uint8Array(chunk.buffer, chunk.byteOffset, chunk.byteLength) : chunk;
    handle.run(chunk, flush, stream._chunkSize, step);
}

function ZlibBase(options, mode) {
    const config = configure(mode, options);

    // The bytes are what counts
    if (options && (options.encoding || options.objectMode || options.writableObjectMode || options.readableObjectMode)) {
        options = { ...options, encoding: null, objectMode: false, writableObjectMode: false, readableObjectMode: false };
    }

    Transform.call(this, { autoDestroy: true, ...options });

    this._handle = new Handle(config);
    this._mode = mode;
    this._chunkSize = Math.min(config.chunkSize, 2 ** 31);
    this._defaultFlushFlag = config.flush;
    this._finishFlushFlag = config.finishFlush;
    this._defaultFullFlushFlag = config.fullFlush;
    this._maxOutputLength = config.maxOutputLength;
    this._rejectGarbage = config.rejectGarbage;
    this._level = config.level;
    this._strategy = config.strategy;
    this.bytesWritten = 0;
}
Object.setPrototypeOf(ZlibBase.prototype, Transform.prototype);
Object.setPrototypeOf(ZlibBase, Transform);

Object.defineProperty(ZlibBase.prototype, '_closed', {
    configurable: true, enumerable: true,
    get() {
        return !this._handle;
    }
});

const methods = {
    reset() {
        if (!this._handle) {
            throw new ERR_STREAM_DESTROYED('reset');
        }
        this._handle.reset();
    },
    _transform(chunk, encoding, callback) {
        const brotli = this._mode === BROTLI_DECODE;
        // An empty chunk brings what flush() asks for
        let flush = chunk[kFlushFlag] ?? this._defaultFlushFlag;

        if (this.writableEnded && this.writableLength === chunk.byteLength) {
            flush = strongest(flush, this._finishFlushFlag, brotli);
        }
        processChunk(this, chunk, flush, callback);
    },
    _flush(callback) {
        this._transform(Buffer.alloc(0), '', callback);
    },
    _final(callback) {
        callback();
    },
    flush(kind, callback) {
        if (typeof kind == 'function' || (kind === undefined && !callback)) {
            callback = kind;
            kind = undefined;
        }
        kind = range(kind, 'kind', 0, this._mode === BROTLI_DECODE ? 3 : Z_BLOCK, this._defaultFullFlushFlag);

        if (this.writableFinished) {
            if (callback) {
                native.nextTick(callback, []);
            }
        } else if (this.writableEnded) {
            if (callback) {
                this.once('end', callback);
            }
        } else {
            const chunk = Buffer.alloc(0);

            chunk[kFlushFlag] = kind;
            this.write(chunk, '', callback);
        }
    },
    close(callback) {
        if (callback) {
            finished(this, callback);
        }
        this.destroy();
    },
    _destroy(error, callback) {
        this._handle?.close();
        this._handle = null;
        callback(error);
    },
    /* Without a callback, all that the chunk gives : packages call it */
    _processChunk(chunk, flush, callback) {
        if (typeof callback == 'function') {
            processChunk(this, chunk, flush, callback);
            return undefined;
        }

        const result = this._handle.run(chunk, flush, this._maxOutputLength + 1);

        if (typeof result[0] == 'number') {
            const error = failure(result);

            this.destroy(error);
            throw error;
        }
        if (result[0].byteLength > this._maxOutputLength) {
            this.close();
            throw new ERR_BUFFER_TOO_LARGE(this._maxOutputLength);
        }
        this.bytesWritten += chunk.byteLength - result[1];

        return toBuffer(result[0]);
    }
};

for (const name of Object.keys(methods)) {
    Object.defineProperty(ZlibBase.prototype, name, { value: methods[name], configurable: true, writable: true, enumerable: true });
}

function params(level, strategy, callback) {
    range(level, 'level', -1, 9);
    range(strategy, 'strategy', 0, 4);

    if (this._level === level && this._strategy === strategy) {
        if (callback) {
            native.nextTick(callback, []);
        }
        return;
    }

    this.flush(Z_SYNC_FLUSH, () => {
        if (this.destroyed) {
            return;
        }
        if (!this._handle.params(level, strategy)) {
            this.destroy(failure([constants.Z_STREAM_ERROR, 'Z_STREAM_ERROR', 'Failed to set parameters']));
            return;
        }
        this._level = level;
        this._strategy = strategy;
        callback?.();
    });
}
// }}}

// {{{ Everything at once
function toInput(buffer) {
    if (typeof buffer == 'string' || isArrayBuffer(buffer)) {
        return Buffer.from(buffer);
    }
    if (!isView(buffer)) {
        throw new ERR_INVALID_ARG_TYPE('buffer', ['string', 'Buffer', 'TypedArray', 'DataView', 'ArrayBuffer'], buffer);
    }

    return buffer;
}

/* The whole result, or an Error */
function whole(config, result) {
    if (typeof result[0] == 'number') {
        return failure(result);
    }
    if (result[0].byteLength > config.maxOutputLength) {
        return new ERR_BUFFER_TOO_LARGE(config.maxOutputLength);
    }
    if (result[1] > 0 && config.rejectGarbage) {
        return new ERR_TRAILING_JUNK_AFTER_STREAM_END();
    }

    return toBuffer(result[0]);
}

const answer = (options, Stream, buffer) => (options?.info ? { buffer, engine: new Stream(options) } : buffer);

function makeAsync(Stream, mode) {
    return (buffer, options, callback) => {
        if (typeof options == 'function') {
            callback = options;
            options = {};
        }

        const config = configure(mode, options);

        validateFunction(callback, 'callback');
        buffer = toInput(buffer);

        native.compress(native.once((result) => {
            const value = whole(config, result);

            if (value instanceof Error) {
                callback(value);
            } else {
                callback(null, answer(options, Stream, value));
            }
        }), create(config), buffer, config.finishFlush, config.maxOutputLength + 1);
    };
}

function makeSync(Stream, mode) {
    return (buffer, options) => {
        const config = configure(mode, options), input = toInput(buffer);
        const value = whole(config, native.compress(0, create(config), input, config.finishFlush, config.maxOutputLength + 1));

        if (value instanceof Error) {
            throw value;
        }

        return answer(options, Stream, value);
    };
}
// }}}

function crc32(data, value = 0) {
    if (typeof data != 'string' && !isView(data)) {
        throw new ERR_INVALID_ARG_TYPE('data', ['Buffer', 'TypedArray', 'DataView', 'string'], data);
    }
    validateUint32(value, 'value');

    return native.crc32(typeof data == 'string' ? Buffer.from(data) : data, value);
}

const streams = {}, functions = {}, creators = {};

for (const [name, mode, compresses] of [
    ['Deflate', constants.DEFLATE, true], ['Inflate', INFLATE], ['Gzip', GZIP, true], ['Gunzip', GUNZIP],
    ['DeflateRaw', constants.DEFLATERAW, true], ['InflateRaw', constants.INFLATERAW], ['Unzip', UNZIP],
    ['BrotliDecompress', BROTLI_DECODE]
]) {
    // Functions, not classes : they are called without |new| too
    const Stream = {
        [name]: function(options) {
            if (!(this instanceof Stream)) {
                return new Stream(options);
            }
            ZlibBase.call(this, options, mode);
        }
    }[name];
    const method = name[0].toLowerCase() + name.slice(1);

    Object.setPrototypeOf(Stream.prototype, ZlibBase.prototype);
    Object.setPrototypeOf(Stream, ZlibBase);
    if (compresses) {
        Object.defineProperty(Stream.prototype, 'params', { value: params, configurable: true, writable: true });
    }

    streams[name] = Stream;
    functions[method] = makeAsync(Stream, mode);
    functions[`${method}Sync`] = makeSync(Stream, mode);
    creators[`create${name}`] = (options) => new Stream(options);
}

module.exports = { crc32, ...streams, ...functions, ...creators, constants, codes };
