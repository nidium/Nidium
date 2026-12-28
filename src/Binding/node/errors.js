'use strict';

// The errors of Node.js, with their codes and messages, and what checks the arguments of its functions

const { errorText, constants: { errno: errnoOf } } = native;

const kTypes = ['string', 'function', 'number', 'object', 'Function', 'Object', 'boolean', 'bigint', 'symbol'];
const classRegExp = /^[A-Z][a-zA-Z0-9]*$/;

// A value in a message : what util.inspect() gives for the simple ones
function inspect(value, depth = 1) {
    switch (typeof value) {
        case 'string':
            return value.includes("'") && !value.includes('"') ? JSON.stringify(value)
                : `'${value.replace(/[\\']/g, '\\$&').replace(/\n/g, '\\n')}'`;
        case 'bigint': return `${value}n`;
        case 'number': return Object.is(value, -0) ? '-0' : `${value}`;
        case 'function': return value.name ? `[Function: ${value.name}]` : '[Function (anonymous)]';
        case 'object': {
            if (value === null) {
                return 'null';
            }
            if (value instanceof Error || value instanceof RegExp || value instanceof Date) {
                return value instanceof Date ? value.toISOString() : String(value);
            }

            if (ArrayBuffer.isView(value) && !(value instanceof DataView)) {
                return `${value.constructor.name}(${value.length}) ${inspect(Array.from(value.subarray(0, 100)))}`;
            }

            const list = Array.isArray(value);
            const keys = Object.keys(value);

            if (depth < 0) {
                return list ? '[Array]' : keys.length ? '[Object]' : '{}';
            }

            const name = list ? '' : value.constructor === Object ? ''
                : value.constructor && value.constructor.name ? `${value.constructor.name} ` : '[Object: null prototype] ';
            const items = list ? value.map((item) => inspect(item, depth - 1))
                : keys.map((key) => `${/^[a-zA-Z_$][\w$]*$/.test(key) ? key : inspect(key)}: ${inspect(value[key], depth - 1)}`);

            return items.length == 0 ? `${name}${list ? '[]' : '{}'}`
                : list ? `[ ${items.join(', ')} ]` : `${name}{ ${items.join(', ')} }`;
        }
        default: return String(value);
    }
}

function received(value) {
    if (value === null || value === undefined) {
        return `${value}`;
    }

    switch (typeof value) {
        case 'function': return `function ${value.name}`;
        case 'object': {
            const name = value.constructor?.name;

            return typeof name == 'string' && name !== '' ? `an instance of ${name}` : inspect(value, -1);
        }
        case 'string':
            if (value.length > 28) {
                value = `${value.slice(0, 25)}...`;
            }
            return value.includes("'") ? `type string (${JSON.stringify(value)})` : `type string ('${value}')`;
        default: return `type ${typeof value} (${inspect(value)})`;
    }
}

function list(items) {
    return items.length < 3 ? items.join(' or ') : `${items.slice(0, -1).join(', ')}, or ${items.at(-1)}`;
}

function separated(text) {
    return text.replace(/\B(?=(\d{3})+(?!\d))/g, '_');
}

const messages = {
    ERR_INVALID_ARG_TYPE(name, expected, actual) {
        const types = [], instances = [], other = [];
        let msg = name.endsWith(' argument') ? `The ${name} ` : `The "${name}" ${name.includes('.') ? 'property' : 'argument'} `;

        for (const value of [expected].flat()) {
            if (kTypes.includes(value)) {
                types.push(value.toLowerCase());
            } else if (classRegExp.test(value)) {
                instances.push(value);
            } else {
                other.push(value);
            }
        }

        if (instances.length > 0 && types.includes('object')) {
            types.splice(types.indexOf('object'), 1);
            instances.push('Object');
        }

        const parts = [];

        if (types.length > 0) {
            parts.push(`${types.length > 1 ? 'one of type' : 'of type'} ${list(types)}`);
        }
        if (instances.length > 0) {
            parts.push(`an instance of ${list(instances)}`);
        }
        if (other.length > 0) {
            parts.push(other.length > 1 ? `one of ${list(other)}`
                : `${other[0].toLowerCase() !== other[0] ? 'an ' : ''}${other[0]}`);
        }

        return `${msg}must be ${parts.join(' or ')}. Received ${received(actual)}`;
    },
    ERR_INVALID_ARG_VALUE(name, value, reason = 'is invalid') {
        let text = inspect(value);

        if (text.length > 128) {
            text = `${text.slice(0, 128)}...`;
        }

        return `The ${name.includes('.') ? 'property' : 'argument'} '${name}' ${reason}. Received ${text}`;
    },
    ERR_OUT_OF_RANGE(name, range, value, isMessage = false) {
        const text = Number.isInteger(value) && Math.abs(value) > 2 ** 32 ? separated(String(value))
            : typeof value == 'bigint' ? `${value > 2n ** 32n || value < -(2n ** 32n) ? separated(String(value)) : value}n`
                : inspect(value);

        return `${isMessage ? name : `The value of "${name}" is out of range.`} It must be ${range}. Received ${text}`;
    },
    ERR_BROTLI_INVALID_PARAM: (param) => `${param} is not a valid Brotli parameter`,
    ERR_BUFFER_TOO_LARGE: (size) => `Cannot create a Buffer larger than ${size} bytes`,
    ERR_BUFFER_OUT_OF_BOUNDS: (name) => (name ? `"${name}" is outside of buffer bounds`
        : 'Attempt to access memory outside buffer bounds'),
    ERR_INVALID_BUFFER_SIZE: (size) => `Buffer size must be a multiple of ${size}`,
    ERR_UNKNOWN_ENCODING: (encoding) => `Unknown encoding: ${encoding}`,
    ERR_UNKNOWN_SIGNAL: (signal) => `Unknown signal: ${signal}`,
    ERR_UNHANDLED_ERROR: (text) => (text === undefined ? 'Unhandled error.' : `Unhandled error. (${text})`),
    ERR_FS_FILE_TOO_LARGE: (size) => `File size (${size}) is greater than 2 GiB`,
    ERR_FS_EISDIR: (what) => what,
    ERR_FS_CP_DIR_TO_NON_DIR: (what) => what,
    ERR_FS_CP_NON_DIR_TO_DIR: (what) => what,
    ERR_FS_CP_EEXIST: (what) => what,
    ERR_FS_CP_EINVAL: (what) => what,
    ERR_DIR_CLOSED: () => 'Directory handle was closed',
    ERR_DIR_CONCURRENT_OPERATION: () =>
        'Cannot do synchronous work on directory handle with concurrent asynchronous operations',
    ERR_INVALID_URL_SCHEME: () => 'The URL must be of scheme file',
    ERR_INVALID_FILE_URL_PATH: (what) => `File URL path ${what}`,
    ERR_INVALID_FILE_URL_HOST: (platform) => `File URL host must be "localhost" or empty on ${platform}`,
    ERR_CHILD_PROCESS_STDIO_MAXBUFFER: (name) => `${name} maxBuffer length exceeded`,
    ERR_INVALID_SYNC_FORK_INPUT: (type) => `Asynchronous forks do not support Buffer, TypedArray, DataView or string input: ${type}`,
    ERR_FEATURE_UNAVAILABLE_ON_PLATFORM: (what) =>
        `The feature ${what} is unavailable on the current platform, which is being used to run nidium`,
    ERR_INCOMPATIBLE_OPTION_PAIR: (a, b) => `Option "${a}" cannot be used in combination with option "${b}"`,
    ERR_INVALID_THIS: (type) => `Value of "this" must be of type ${type}`,
    ERR_MISSING_ARGS: (name) => `The "${name}" argument must be specified`,
    ERR_METHOD_NOT_IMPLEMENTED: (name) => `The ${name} method is not implemented`,
    ERR_STREAM_DESTROYED: (name) => `Cannot call ${name} after a stream was destroyed`,
    ERR_TRAILING_JUNK_AFTER_STREAM_END: () => 'Trailing junk found after the end of the compressed stream',
    ERR_USE_AFTER_CLOSE: (name) => `${name} was closed`
};

// Which class each is of : TypeError unless it's here
const ranges = new Set(['ERR_OUT_OF_RANGE', 'ERR_BROTLI_INVALID_PARAM', 'ERR_BUFFER_TOO_LARGE', 'ERR_BUFFER_OUT_OF_BOUNDS', 'ERR_INVALID_BUFFER_SIZE', 'ERR_FS_FILE_TOO_LARGE',
                        'ERR_CHILD_PROCESS_STDIO_MAXBUFFER']);
const plain = new Set(['ERR_UNHANDLED_ERROR', 'ERR_DIR_CLOSED', 'ERR_DIR_CONCURRENT_OPERATION', 'ERR_METHOD_NOT_IMPLEMENTED',
                       'ERR_STREAM_DESTROYED', 'ERR_USE_AFTER_CLOSE']);

const codes = {};

function define(code, message, Base) {
    codes[code] = class NodeError extends Base {
        constructor(...args) {
            super(message(...args));
            Object.defineProperty(this, 'code', { value: code, enumerable: true, writable: true, configurable: true });
        }

        // The class its code says, for who looks at the constructor
        get ['constructor']() {
            return Base;
        }

        toString() {
            return `${this.name} [${code}]: ${this.message}`;
        }
    };
}

for (const code of Object.keys(messages)) {
    define(code, messages[code], ranges.has(code) ? RangeError
        : plain.has(code) || code.startsWith('ERR_FS_') ? Error : TypeError);
}

class AbortError extends Error {
    constructor(message = 'The operation was aborted', options = undefined) {
        super(message, options);
        this.code = 'ABORT_ERR';
        this.name = 'AbortError';
    }
}

// {{{ Errors of the system
const texts = new Map();

function describe(errno) {
    let text = texts.get(errno);

    if (text === undefined) {
        text = errorText(errno);

        if (errno === -errnoOf.ENOBUFS) {
            text = ['ENOBUFS', 'no buffer space available'];
        }
        texts.set(errno, text);
    }

    return text;
}

// "ENOENT: no such file or directory, open 'file'"
function uvException({ errno, syscall, path, dest, message }) {
    const [code, text] = describe(errno);
    let msg = `${code}: ${message || text}, ${syscall}`;

    if (path !== undefined) {
        msg += ` '${path}'`;
    }
    if (dest !== undefined) {
        msg += ` -> '${dest}'`;
    }

    const error = new Error(msg);

    error.errno = errno;
    error.code = code;
    error.syscall = syscall;

    if (path !== undefined) {
        error.path = `${path}`;
    }
    if (dest !== undefined) {
        error.dest = `${dest}`;
    }

    return error;
}

// "spawn file ENOENT"
function errnoException(errno, syscall, original) {
    const [code] = describe(errno);
    const error = new Error(original ? `${syscall} ${code} ${original}` : `${syscall} ${code}`);

    error.errno = errno;
    error.code = code;
    error.syscall = syscall;

    return error;
}

// What os.* throws
class SystemError extends Error {
    constructor(errno, syscall) {
        const [code, text] = describe(errno);

        super(`A system error occurred: ${syscall} returned ${code} (${text})`);
        this.name = 'SystemError';
        this.code = 'ERR_SYSTEM_ERROR';
        this.info = { errno, code, message: text, syscall };
        this.errno = errno;
        this.syscall = syscall;
    }
}
// }}}

// {{{ Arguments
function validateString(value, name) {
    if (typeof value != 'string') {
        throw new codes.ERR_INVALID_ARG_TYPE(name, 'string', value);
    }
}

function validateNumber(value, name, min = undefined, max = undefined) {
    if (typeof value != 'number') {
        throw new codes.ERR_INVALID_ARG_TYPE(name, 'number', value);
    }
    if ((min !== undefined && value < min) || (max !== undefined && value > max)
        || ((min !== undefined || max !== undefined) && Number.isNaN(value))) {
        throw new codes.ERR_OUT_OF_RANGE(name, `${min !== undefined ? `>= ${min}` : ''}${
            min !== undefined && max !== undefined ? ' && ' : ''}${max !== undefined ? `<= ${max}` : ''}`, value);
    }
}

function validateInteger(value, name, min = Number.MIN_SAFE_INTEGER, max = Number.MAX_SAFE_INTEGER) {
    if (typeof value != 'number') {
        throw new codes.ERR_INVALID_ARG_TYPE(name, 'number', value);
    }
    if (!Number.isInteger(value)) {
        throw new codes.ERR_OUT_OF_RANGE(name, 'an integer', value);
    }
    if (value < min || value > max) {
        throw new codes.ERR_OUT_OF_RANGE(name, `>= ${min} && <= ${max}`, value);
    }
}

function validateInt32(value, name, min = -2147483648, max = 2147483647) {
    validateInteger(value, name, min, max);
}

function validateUint32(value, name, positive = false) {
    validateInteger(value, name, positive ? 1 : 0, 4294967295);
}

function validateBoolean(value, name) {
    if (typeof value != 'boolean') {
        throw new codes.ERR_INVALID_ARG_TYPE(name, 'boolean', value);
    }
}

function validateFunction(value, name) {
    if (typeof value != 'function') {
        throw new codes.ERR_INVALID_ARG_TYPE(name, 'Function', value);
    }
}

function validateObject(value, name) {
    if (value === null || typeof value != 'object' || Array.isArray(value)) {
        throw new codes.ERR_INVALID_ARG_TYPE(name, 'Object', value);
    }
}

function validateArray(value, name) {
    if (!Array.isArray(value)) {
        throw new codes.ERR_INVALID_ARG_TYPE(name, 'Array', value);
    }
}

function validateAbortSignal(value, name) {
    if (value !== undefined && (value === null || typeof value != 'object' || !('aborted' in value))) {
        throw new codes.ERR_INVALID_ARG_TYPE(name, 'AbortSignal', value);
    }
}

function validateOneOf(value, name, allowed) {
    if (!allowed.includes(value)) {
        throw new codes.ERR_INVALID_ARG_VALUE(name, value, `must be one of: ${
            allowed.map((v) => (typeof v == 'string' ? `'${v}'` : String(v))).join(', ')}`);
    }
}
// }}}

module.exports = {
    codes, AbortError, SystemError, uvException, errnoException, describe, inspect,
    validateString, validateNumber, validateInteger, validateInt32, validateUint32, validateBoolean, validateFunction,
    validateObject, validateArray, validateAbortSignal, validateOneOf
};
