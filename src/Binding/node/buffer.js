'use strict';

// Buffer, as the one of Node.js : a Uint8Array with its methods. It isn't a global of nidium : what "fs" and
// "child_process" give is one, and import { Buffer } from "node:buffer" has the class

const {
    codes: { ERR_BUFFER_OUT_OF_BOUNDS, ERR_INVALID_ARG_TYPE, ERR_INVALID_ARG_VALUE, ERR_INVALID_BUFFER_SIZE,
             ERR_OUT_OF_RANGE, ERR_UNKNOWN_ENCODING },
    validateNumber, validateString, validateInteger, validateArray
} = require('internal/errors');

const kMaxLength = 2 ** 53 - 1;
const kStringMaxLength = 536870888;

class FastBuffer extends Uint8Array {}

function Buffer(arg, encodingOrOffset, length) {
    if (typeof arg == 'number') {
        if (typeof encodingOrOffset == 'string') {
            throw new ERR_INVALID_ARG_TYPE('string', 'string', arg);
        }
        return Buffer.alloc(arg);
    }

    return Buffer.from(arg, encodingOrOffset, length);
}

Object.defineProperty(Buffer, Symbol.species, { configurable: true, enumerable: false, get: () => FastBuffer });
Object.setPrototypeOf(Buffer, Uint8Array);
FastBuffer.prototype.constructor = Buffer;
Buffer.prototype = FastBuffer.prototype;
Buffer.poolSize = 8192;

/* The same memory */
function view(bytes) {
    return new FastBuffer(bytes.buffer, bytes.byteOffset, bytes.byteLength);
}

function isBytes(value) {
    return ArrayBuffer.isView(value) && Object.prototype.toString.call(value) === '[object Uint8Array]';
}

const isBuffer = (value) => value instanceof ArrayBuffer
    || (typeof SharedArrayBuffer == 'function' && value instanceof SharedArrayBuffer);

/* What takes any bytes */
function toBytes(input) {
    if (ArrayBuffer.isView(input)) {
        return new Uint8Array(input.buffer, input.byteOffset, input.byteLength);
    }
    if (!isBuffer(input)) {
        throw new ERR_INVALID_ARG_TYPE('input', ['ArrayBuffer', 'Buffer', 'TypedArray'], input);
    }
    return new Uint8Array(input);
}

// {{{ Encodings
const names = {
    __proto__: null,
    'utf8': 'utf8', 'utf-8': 'utf8', 'hex': 'hex', 'base64': 'base64', 'base64url': 'base64url', 'ascii': 'ascii',
    'latin1': 'latin1', 'binary': 'latin1', 'ucs2': 'utf16le', 'ucs-2': 'utf16le', 'utf16le': 'utf16le',
    'utf-16le': 'utf16le'
};

/* undefined for one that isn't known */
function normalize(encoding) {
    if (encoding === undefined || encoding === null || encoding === '') {
        return 'utf8';
    }

    return names[encoding] ?? (typeof encoding == 'string' ? names[encoding.toLowerCase()] : undefined);
}

function encodingOf(encoding) {
    const name = normalize(encoding);

    if (name === undefined) {
        throw new ERR_UNKNOWN_ENCODING(encoding);
    }

    return name;
}

/* What isn't base64 in it is skipped, up to a "=" */
function fromBase64(string) {
    const text = string.replace(/-/g, '+').replace(/_/g, '/').replace(/[^A-Za-z0-9+/=]/g, '');
    const end = text.indexOf('=');
    let clean = end == -1 ? text : text.slice(0, end);

    if (clean.length % 4 == 1) {
        clean = clean.slice(0, -1);
    }

    return Uint8Array.fromBase64(clean);
}

function encode(string, encoding) {
    switch (encoding) {
        case 'utf8': return native.encode(string);
        case 'latin1':
        case 'ascii': {
            const bytes = new Uint8Array(string.length);

            for (let i = 0; i < string.length; i++) {
                bytes[i] = string.charCodeAt(i);
            }
            return bytes;
        }
        case 'utf16le': {
            const bytes = new Uint8Array(string.length * 2);

            for (let i = 0; i < string.length; i++) {
                const c = string.charCodeAt(i);

                bytes[i * 2] = c;
                bytes[i * 2 + 1] = c >> 8;
            }
            return bytes;
        }
        case 'hex': {
            // Up to what isn't
            const valid = /^(?:[0-9a-fA-F]{2})*/.exec(string)[0];

            return Uint8Array.fromHex(valid);
        }
        case 'base64':
        case 'base64url':
            try {
                return Uint8Array.fromBase64(string, { alphabet: encoding });
            } catch {
                return fromBase64(string);
            }
    }
}

function decode(bytes, encoding) {
    switch (encoding) {
        case 'utf8': return native.decode(bytes, false);
        case 'latin1': return native.decode(bytes, true);
        case 'ascii': return native.decode(bytes.some((b) => b > 127) ? bytes.map((b) => b & 127) : bytes, true);
        case 'hex': return Uint8Array.prototype.toHex.call(bytes);
        case 'base64': return Uint8Array.prototype.toBase64.call(bytes);
        case 'base64url': return Uint8Array.prototype.toBase64.call(bytes, { alphabet: 'base64url', omitPadding: true });
        case 'utf16le': {
            const parts = [];

            for (let i = 0; i + 1 < bytes.length;) {
                const units = [];

                for (; units.length < 4096 && i + 1 < bytes.length; i += 2) {
                    units.push(bytes[i] | (bytes[i + 1] << 8));
                }
                parts.push(String.fromCharCode(...units));
            }
            return parts.join('');
        }
    }
}
// }}}

// {{{ Buffer.*
function checkSize(size) {
    validateNumber(size, 'size', 0, kMaxLength);
}

Buffer.alloc = function alloc(size, fill, encoding) {
    checkSize(size);

    const buffer = new FastBuffer(size);

    return fill !== undefined && fill !== 0 && size > 0 ? buffer.fill(fill, encoding) : buffer;
};

Buffer.allocUnsafe = function allocUnsafe(size) {
    checkSize(size);

    return new FastBuffer(size);
};

Buffer.allocUnsafeSlow = function allocUnsafeSlow(size) {
    checkSize(size);

    return new FastBuffer(size);
};

function fromString(string, encoding) {
    return view(encode(string, encodingOf(encoding)));
}

function fromArrayLike(source) {
    if (!(source.length > 0)) {
        return new FastBuffer();
    }

    const buffer = new FastBuffer(source.length);

    buffer.set(source, 0);

    return buffer;
}

const kExpected = ['string', 'Buffer', 'ArrayBuffer', 'Array', 'Array-like Object'];

Buffer.from = function from(value, encodingOrOffset, length) {
    if (typeof value == 'string') {
        return fromString(value, encodingOrOffset);
    }

    if (typeof value == 'object' && value !== null) {
        if (isBuffer(value)) {
            let offset = encodingOrOffset === undefined ? 0 : +encodingOrOffset;

            if (Number.isNaN(offset)) {
                offset = 0;
            }

            const max = value.byteLength - offset;

            if (max < 0) {
                throw new ERR_BUFFER_OUT_OF_BOUNDS('offset');
            }

            if (length === undefined) {
                return new FastBuffer(value, offset);
            }

            length = +length > 0 ? +length : 0;

            if (length > max) {
                throw new ERR_BUFFER_OUT_OF_BOUNDS('length');
            }

            return new FastBuffer(value, offset, length);
        }

        const primitive = typeof value.valueOf == 'function' ? value.valueOf() : undefined;

        if (primitive !== null && primitive !== undefined && primitive !== value
            && (typeof primitive == 'string' || typeof primitive == 'object')) {
            return Buffer.from(primitive, encodingOrOffset, length);
        }

        if (value.length !== undefined || isBuffer(value.buffer)) {
            return typeof value.length == 'number' ? fromArrayLike(value) : new FastBuffer();
        }

        if (value.type === 'Buffer' && Array.isArray(value.data)) {
            return fromArrayLike(value.data);
        }

        if (typeof value[Symbol.toPrimitive] == 'function') {
            const text = value[Symbol.toPrimitive]('string');

            if (typeof text == 'string') {
                return fromString(text, encodingOrOffset);
            }
        }
    }

    throw new ERR_INVALID_ARG_TYPE('first argument', kExpected, value);
};

Buffer.of = function of(...items) {
    return fromArrayLike(items);
};

Buffer.copyBytesFrom = function copyBytesFrom(source, offset, length) {
    if (!ArrayBuffer.isView(source) || source instanceof DataView) {
        throw new ERR_INVALID_ARG_TYPE('view', ['TypedArray'], source);
    }

    offset = offset === undefined ? 0 : (validateInteger(offset, 'offset', 0), offset);

    if (length !== undefined) {
        validateInteger(length, 'length', 0);
    }

    const part = source.subarray(offset, length === undefined ? undefined : offset + length);

    return fromArrayLike(new Uint8Array(part.buffer, part.byteOffset, part.byteLength));
};

Buffer.isBuffer = function isBuffer(value) {
    return value instanceof Buffer;
};

Buffer.isEncoding = function isEncoding(encoding) {
    return typeof encoding == 'string' && encoding.length !== 0 && normalize(encoding) !== undefined;
};

Buffer.concat = function concat(list, length) {
    validateArray(list, 'list');

    if (list.length === 0) {
        return new FastBuffer();
    }

    for (let i = 0; i < list.length; i++) {
        if (!isBytes(list[i])) {
            throw new ERR_INVALID_ARG_TYPE(`list[${i}]`, ['Buffer', 'Uint8Array'], list[i]);
        }
    }

    if (length === undefined) {
        length = list.reduce((sum, item) => sum + item.byteLength, 0);
    } else {
        validateInteger(length, 'length', 0);
    }

    const buffer = new FastBuffer(length);
    let at = 0;

    for (const item of list) {
        if (at + item.byteLength > length) {
            buffer.set(item.subarray(0, length - at), at);
            break;
        }
        buffer.set(item, at);
        at += item.byteLength;
    }

    return buffer;
};

Buffer.byteLength = function byteLength(value, encoding) {
    if (typeof value != 'string') {
        if (ArrayBuffer.isView(value) || isBuffer(value)) {
            return value.byteLength;
        }
        throw new ERR_INVALID_ARG_TYPE('string', ['string', 'Buffer', 'ArrayBuffer'], value);
    }

    switch (normalize(encoding) ?? 'utf8') {
        case 'utf8': return native.encode(value).length;
        case 'hex': return value.length >>> 1;
        case 'utf16le': return value.length * 2;
        case 'base64':
        case 'base64url': {
            const end = value.endsWith('==') ? 2 : value.endsWith('=') ? 1 : 0;

            return ((value.length - end) * 3) >>> 2;
        }
        default: return value.length;
    }
};

/* Of what toString() gives */
Buffer.stringLength = function stringLength(input, encoding = 'utf8') {
    const bytes = toBytes(input);

    validateString(encoding, 'encoding');

    return decode(bytes, encodingOf(encoding || 'unknown')).length;
};

function compareBytes(a, b) {
    const length = Math.min(a.length, b.length);

    for (let i = 0; i < length; i++) {
        if (a[i] !== b[i]) {
            return a[i] < b[i] ? -1 : 1;
        }
    }

    return a.length < b.length ? -1 : a.length > b.length ? 1 : 0;
}

Buffer.compare = function compare(a, b) {
    if (!isBytes(a)) {
        throw new ERR_INVALID_ARG_TYPE('buf1', ['Buffer', 'Uint8Array'], a);
    }
    if (!isBytes(b)) {
        throw new ERR_INVALID_ARG_TYPE('buf2', ['Buffer', 'Uint8Array'], b);
    }

    return compareBytes(a, b);
};
// }}}

// {{{ Methods
const proto = Buffer.prototype;

Object.defineProperty(proto, 'parent', { enumerable: true, get() {
    return this instanceof Buffer ? this.buffer : undefined;
} });
Object.defineProperty(proto, 'offset', { enumerable: true, get() {
    return this instanceof Buffer ? this.byteOffset : undefined;
} });

proto.toString = function toString(encoding, start, end) {
    if (arguments.length === 0) {
        return decode(this, 'utf8');
    }

    const length = this.length;

    start = start <= 0 || start === undefined ? 0 : start >= length ? length : Math.trunc(start) || 0;
    end = end === undefined || end > length ? length : Math.trunc(end) || 0;

    if (end <= start) {
        return '';
    }

    const name = encodingOf(encoding === undefined ? undefined : `${encoding}` || 'unknown');

    return decode(start === 0 && end === length ? this : new Uint8Array(this.buffer, this.byteOffset + start, end - start),
                  name);
};

proto.toLocaleString = proto.toString;

/* What util.inspect() of the npm packages shows */
proto[Symbol.for('nodejs.util.inspect.custom')] = function() {
    const shown = Array.from(this.subarray(0, 50), (b) => b.toString(16).padStart(2, '0')).join(' ');
    const rest = this.length - 50;

    return `<Buffer${shown ? ' ' : ''}${shown}${rest > 0 ? ` ... ${rest} more byte${rest > 1 ? 's' : ''}` : ''}>`;
};

proto.toJSON = function toJSON() {
    return { type: 'Buffer', data: Array.from(this) };
};

proto.equals = function equals(other) {
    if (!isBytes(other)) {
        throw new ERR_INVALID_ARG_TYPE('otherBuffer', ['Buffer', 'Uint8Array'], other);
    }

    return this === other || (this.byteLength === other.byteLength && compareBytes(this, other) === 0);
};

proto.compare = function compare(target, targetStart, targetEnd, sourceStart, sourceEnd) {
    if (!isBytes(target)) {
        throw new ERR_INVALID_ARG_TYPE('target', ['Buffer', 'Uint8Array'], target);
    }
    if (arguments.length === 1) {
        return compareBytes(this, target);
    }

    const check = (value, name, max, otherwise) => {
        if (value === undefined) {
            return otherwise;
        }
        validateInteger(value, name, 0, max);
        return value;
    };

    targetStart = check(targetStart, 'targetStart', kMaxLength, 0);
    targetEnd = check(targetEnd, 'targetEnd', target.length, target.length);
    sourceStart = check(sourceStart, 'sourceStart', kMaxLength, 0);
    sourceEnd = check(sourceEnd, 'sourceEnd', this.length, this.length);

    if (sourceStart >= sourceEnd) {
        return targetStart >= targetEnd ? 0 : -1;
    }
    if (targetStart >= targetEnd) {
        return 1;
    }

    return compareBytes(this.subarray(sourceStart, sourceEnd), target.subarray(targetStart, targetEnd));
};

proto.copy = function copy(target, targetStart, sourceStart, sourceEnd) {
    if (!ArrayBuffer.isView(target)) {
        throw new ERR_INVALID_ARG_TYPE('target', ['Buffer', 'Uint8Array'], target);
    }

    const integer = (value, otherwise, name) => {
        if (value === undefined) {
            return otherwise;
        }
        value = Math.trunc(+value) || 0;
        if (value < 0) {
            throw new ERR_OUT_OF_RANGE(name, '>= 0', value);
        }
        return value;
    };

    targetStart = integer(targetStart, 0, 'targetStart');
    sourceStart = integer(sourceStart, 0, 'sourceStart');

    if (sourceStart > this.length) {
        throw new ERR_OUT_OF_RANGE('sourceStart', `>= 0 && <= ${this.length}`, sourceStart);
    }

    sourceEnd = integer(sourceEnd, this.length, 'sourceEnd');

    const bytes = new Uint8Array(target.buffer, target.byteOffset, target.byteLength);

    if (targetStart >= bytes.length || sourceStart >= sourceEnd) {
        return 0;
    }

    const count = Math.min(sourceEnd - sourceStart, bytes.length - targetStart, this.length - sourceStart);

    bytes.set(this.subarray(sourceStart, sourceStart + count), targetStart);

    return count;
};

proto.write = function write(string, offset, length, encoding) {
    validateString(string, 'argument');

    if (typeof offset == 'string') {
        encoding = offset;
        offset = undefined;
        length = undefined;
    } else if (typeof length == 'string') {
        encoding = length;
        length = undefined;
    }

    if (offset === undefined) {
        offset = 0;
    } else {
        validateInteger(offset, 'offset', 0, this.length);
    }

    const rest = this.length - offset;

    if (length === undefined) {
        length = rest;
    } else {
        validateInteger(length, 'length', 0, this.length);
        length = Math.min(length, rest);
    }

    const name = encodingOf(encoding);
    const bytes = encode(string, name);

    if (bytes.length > length) {
        // Never a part of a character
        if (name === 'utf8') {
            while (length > 0 && (bytes[length] & 0xc0) === 0x80) {
                length--;
            }
        } else if (name === 'utf16le') {
            length &= ~1;
        }
        this.set(bytes.subarray(0, length), offset);
        return length;
    }

    this.set(bytes, offset);

    return bytes.length;
};

proto.fill = function fill(value, offset, end, encoding) {
    if (typeof offset == 'string') {
        encoding = offset;
        offset = undefined;
        end = undefined;
    } else if (typeof end == 'string') {
        encoding = end;
        end = undefined;
    }

    if (offset === undefined) {
        offset = 0;
    } else {
        validateNumber(offset, 'offset', 0, this.length);
    }
    if (end === undefined) {
        end = this.length;
    } else {
        validateNumber(end, 'end', 0, this.length);
    }

    if (typeof value == 'string') {
        if (encoding !== undefined && typeof encoding != 'string') {
            throw new ERR_INVALID_ARG_TYPE('encoding', 'string', encoding);
        }

        const name = encodingOf(encoding);

        if (value.length === 0) {
            value = 0;
        } else {
            const bytes = encode(value, name);

            if (bytes.length === 0) {
                throw new ERR_INVALID_ARG_VALUE('value', value);
            }
            value = bytes;
        }
    }

    if (offset >= end) {
        return this;
    }

    if (typeof value == 'object' && value !== null && ArrayBuffer.isView(value)) {
        const bytes = new Uint8Array(value.buffer, value.byteOffset, value.byteLength);

        if (bytes.length === 0) {
            throw new ERR_INVALID_ARG_VALUE('value', value);
        }
        for (let i = offset; i < end; i += bytes.length) {
            this.set(i + bytes.length > end ? bytes.subarray(0, end - i) : bytes, i);
        }
        return this;
    }

    Uint8Array.prototype.fill.call(this, typeof value == 'boolean' ? +value : value & 255, offset, end);

    return this;
};

function search(buffer, value, offset, encoding, forward) {
    if (typeof offset == 'string') {
        encoding = offset;
        offset = undefined;
    }

    offset = +offset;

    if (Number.isNaN(offset)) {
        offset = forward ? 0 : buffer.length;
    }

    offset = Math.trunc(offset);

    if (offset < 0) {
        offset += buffer.length;
        if (offset < 0) {
            if (!forward) {
                return -1;
            }
            offset = 0;
        }
    }

    if (typeof value == 'number') {
        value &= 255;

        return forward ? Uint8Array.prototype.indexOf.call(buffer, value, offset)
            : Uint8Array.prototype.lastIndexOf.call(buffer, value, offset);
    }

    let bytes, step = 1;

    if (typeof value == 'string') {
        const name = encodingOf(encoding);

        bytes = encode(value, name);
        step = name === 'utf16le' ? 2 : 1;
    } else if (isBytes(value)) {
        bytes = value;
        step = normalize(encoding) === 'utf16le' ? 2 : 1;
    } else {
        throw new ERR_INVALID_ARG_TYPE('value', ['number', 'string', 'Buffer', 'Uint8Array'], value);
    }

    const last = buffer.length - bytes.length;

    if (bytes.length === 0) {
        return Math.min(offset, buffer.length);
    }
    if (last < 0) {
        return -1;
    }

    const matches = (at) => {
        for (let i = 0; i < bytes.length; i++) {
            if (buffer[at + i] !== bytes[i]) {
                return false;
            }
        }
        return true;
    };

    if (!forward) {
        for (let at = Math.min(offset, last); at >= 0; at--) {
            if (at % step === 0 && matches(at)) {
                return at;
            }
        }
        return -1;
    }

    for (let at = offset; at <= last; at++) {
        at = Uint8Array.prototype.indexOf.call(buffer, bytes[0], at);

        if (at === -1 || at > last) {
            return -1;
        }
        if (at % step === 0 && matches(at)) {
            return at;
        }
    }

    return -1;
}

proto.indexOf = function indexOf(value, offset, encoding) {
    return search(this, value, offset, encoding, true);
};

proto.lastIndexOf = function lastIndexOf(value, offset, encoding) {
    return search(this, value, offset, encoding, false);
};

proto.includes = function includes(value, offset, encoding) {
    return search(this, value, offset, encoding, true) !== -1;
};

/* The same memory, where the one of Uint8Array copies */
proto.subarray = function subarray(start, end) {
    const part = Uint8Array.prototype.subarray.call(this, start, end);

    return part instanceof FastBuffer ? part : view(part);
};

proto.slice = function slice(start, end) {
    return this.subarray(start, end);
};

for (const [size, name] of [[2, 'swap16'], [4, 'swap32'], [8, 'swap64']]) {
    proto[name] = { [name]() {
        if (this.length % size !== 0) {
            throw new ERR_INVALID_BUFFER_SIZE(`${size * 8}-bits`);
        }
        for (let i = 0; i < this.length; i += size) {
            Uint8Array.prototype.subarray.call(this, i, i + size).reverse();
        }
        return this;
    } }[name];
}

for (const name of ['utf8', 'latin1', 'ascii', 'hex', 'base64', 'base64url', 'utf16le']) {
    const prefix = name === 'utf16le' ? 'ucs2' : name;

    proto[`${prefix}Slice`] = function(start = 0, end = this.length) {
        return this.toString(name, start, end);
    };
    proto[`${prefix}Write`] = function(string, offset = 0, length = this.length - offset) {
        if (offset < 0 || offset > this.length) {
            throw new ERR_BUFFER_OUT_OF_BOUNDS('offset');
        }
        if (length < 0 || length > this.length - offset) {
            throw new ERR_BUFFER_OUT_OF_BOUNDS('length');
        }
        return this.write(string, offset, length, name);
    };
}
// }}}

// {{{ Numbers
const data = (buffer) => new DataView(buffer.buffer, buffer.byteOffset, buffer.byteLength);

function checkOffset(buffer, offset, size) {
    validateNumber(offset, 'offset');

    if (buffer[offset] === undefined || buffer[offset + size - 1] === undefined) {
        if (Math.floor(offset) !== offset) {
            throw new ERR_OUT_OF_RANGE('offset', 'an integer', offset);
        }
        if (buffer.length - size < 0) {
            throw new ERR_BUFFER_OUT_OF_BOUNDS();
        }
        throw new ERR_OUT_OF_RANGE('offset', `>= 0 and <= ${buffer.length - size}`, offset);
    }
}

function rangeText(min, max, bytes, big) {
    const n = big ? 'n' : '';

    if (bytes > 4 || big) {
        return min == 0 ? `>= 0${n} and < 2${n} ** ${bytes * 8}${n}`
            : `>= -(2${n} ** ${bytes * 8 - 1}${n}) and < 2${n} ** ${bytes * 8 - 1}${n}`;
    }

    return `>= ${min} and <= ${max}`;
}

function checkValue(value, min, max, bytes, big) {
    if (value > max || value < min) {
        throw new ERR_OUT_OF_RANGE('value', rangeText(min, max, bytes, big), value);
    }
}

for (const [type, size, min, max] of [['Uint8', 1, 0, 255], ['Uint16', 2, 0, 65535], ['Uint32', 4, 0, 4294967295],
                                      ['Int8', 1, -128, 127], ['Int16', 2, -32768, 32767],
                                      ['Int32', 4, -2147483648, 2147483647], ['Float32', 4], ['Float64', 8],
                                      ['BigUint64', 8, 0n, 2n ** 64n - 1n], ['BigInt64', 8, -(2n ** 63n), 2n ** 63n - 1n]]) {
    const big = type.startsWith('Big');
    const name = type === 'Float32' ? 'Float' : type === 'Float64' ? 'Double' : type.replace('Uint', 'UInt');

    for (const order of size === 1 ? [''] : ['LE', 'BE']) {
        const little = order === 'LE';
        const read = function(offset = 0) {
            checkOffset(this, offset, size);
            return data(this)[`get${type}`](offset, little);
        };
        const write = function(value, offset = 0) {
            if (big) {
                if (typeof value != 'bigint') {
                    throw new ERR_INVALID_ARG_TYPE('value', 'bigint', value);
                }
                checkValue(value, min, max, size, true);
            } else {
                value = +value;
                if (min !== undefined) {
                    checkValue(value, min, max, size, false);
                }
            }
            checkOffset(this, offset, size);
            data(this)[`set${type}`](offset, value, little);

            return offset + size;
        };

        for (const alias of new Set([name, name.replace('UInt', 'Uint')])) {
            proto[`read${alias}${order}`] = read;
            proto[`write${alias}${order}`] = write;
        }
        Object.defineProperty(read, 'name', { value: `read${name}${order}` });
        Object.defineProperty(write, 'name', { value: `write${name}${order}` });
    }
}

/* From 1 to 6 bytes : what a number has without losing one */
function checkByteLength(size) {
    if (size === undefined) {
        throw new ERR_INVALID_ARG_TYPE('byteLength', 'number', size);
    }
    validateNumber(size, 'byteLength');

    if (Number.isNaN(size) || Math.floor(size) !== size) {
        throw new ERR_OUT_OF_RANGE('byteLength', 'an integer', size);
    }
    if (size < 1 || size > 6) {
        throw new ERR_OUT_OF_RANGE('byteLength', '>= 1 and <= 6', size);
    }
}

for (const order of ['LE', 'BE']) {
    const at = (offset, size, i) => (order === 'LE' ? offset + i : offset + size - 1 - i);

    const readUInt = function(offset, byteLength) {
        if (offset === undefined) {
            throw new ERR_INVALID_ARG_TYPE('offset', 'number', offset);
        }
        checkByteLength(byteLength);
        checkOffset(this, offset, byteLength);

        let value = 0;

        for (let i = byteLength - 1; i >= 0; i--) {
            value = value * 256 + this[at(offset, byteLength, i)];
        }
        return value;
    };
    const writeBytes = (buffer, value, offset, size) => {
        for (let i = 0; i < size; i++) {
            const byte = ((value % 256) + 256) % 256;

            buffer[at(offset, size, i)] = byte;
            value = Math.floor((value - byte) / 256);
        }
        return offset + size;
    };
    const writer = (signed) => function(value, offset, byteLength) {
        checkByteLength(byteLength);
        value = +value;

        const max = signed ? 2 ** (byteLength * 8 - 1) - 1 : 2 ** (byteLength * 8) - 1;

        checkValue(value, signed ? -max - 1 : 0, max, byteLength, false);
        if (offset === undefined) {
            throw new ERR_INVALID_ARG_TYPE('offset', 'number', offset);
        }
        checkOffset(this, offset, byteLength);

        return writeBytes(this, Math.trunc(value) || 0, offset, byteLength);
    };

    proto[`readUInt${order}`] = readUInt;
    proto[`readUint${order}`] = readUInt;
    proto[`readInt${order}`] = function(offset, byteLength) {
        const value = readUInt.call(this, offset, byteLength);

        return value >= 2 ** (byteLength * 8 - 1) ? value - 2 ** (byteLength * 8) : value;
    };
    proto[`writeUInt${order}`] = writer(false);
    proto[`writeUint${order}`] = proto[`writeUInt${order}`];
    proto[`writeInt${order}`] = writer(true);
}
// }}}

function isAscii(input) {
    return toBytes(input).every((b) => b < 128);
}

function isLatin1(input) {
    validateString(input, 'input');

    return !/[^\0-\xff]/.test(input);
}

function isUtf8(input) {
    const bytes = toBytes(input);

    try {
        new TextDecoder('utf-8', { fatal: true }).decode(bytes);
        return true;
    } catch {
        return false;
    }
}

function transcode(source, from, to) {
    return Buffer.from(Buffer.from(source).toString(from), to);
}

module.exports = {
    Buffer, SlowBuffer: Buffer.allocUnsafeSlow, isAscii, isLatin1, isUtf8, transcode, atob: globalThis.atob, btoa: globalThis.btoa,
    kMaxLength, kStringMaxLength, INSPECT_MAX_BYTES: 50,
    constants: { MAX_LENGTH: kMaxLength, MAX_STRING_LENGTH: kStringMaxLength }
};

/* For the other modules, not for applications */
native.buffer = { viewOf: view, normalizeEncoding: normalize };
