'use strict';

// Decodes what comes in pieces : what is cut at the end of one waits for the next

const { Buffer } = require('buffer');
const { normalizeEncoding } = native.buffer;
const { codes: { ERR_INVALID_ARG_TYPE, ERR_UNKNOWN_ENCODING } } = require('internal/errors');

class StringDecoder {
    #rest = Buffer.alloc(0);

    constructor(encoding) {
        this.encoding = normalizeEncoding(encoding);

        if (this.encoding === undefined) {
            throw new ERR_UNKNOWN_ENCODING(encoding);
        }
    }

    /* How many bytes of the end aren't whole */
    #cut(bytes) {
        const size = bytes.length;

        switch (this.encoding) {
            case 'utf8':
                for (let back = 1; back <= Math.min(3, size); back++) {
                    const c = bytes[size - back];

                    if ((c & 0xc0) === 0x80) {
                        continue;
                    }

                    const need = c >= 0xf0 && c <= 0xf4 ? 4 : c >= 0xe0 && c < 0xf0 ? 3 : c >= 0xc2 && c < 0xe0 ? 2 : 1;

                    if (need <= back) {
                        return 0;
                    }

                    /* What can't be the start of a character isn't kept */
                    if (back > 1) {
                        const next = bytes[size - back + 1];

                        if ((c === 0xe0 && next < 0xa0) || (c === 0xed && next > 0x9f) || (c === 0xf0 && next < 0x90)
                            || (c === 0xf4 && next > 0x8f)) {
                            return 0;
                        }
                    }

                    return back;
                }
                return 0;
            case 'utf16le': {
                const odd = size % 2;

                /* The first half of a pair */
                return size - odd >= 2 && (bytes[size - odd - 1] & 0xfc) === 0xd8 ? odd + 2 : odd;
            }
            case 'base64':
            case 'base64url': return size % 3;
            default: return 0;
        }
    }

    write(chunk) {
        if (typeof chunk == 'string') {
            return chunk;
        }
        if (!ArrayBuffer.isView(chunk)) {
            throw new ERR_INVALID_ARG_TYPE('buf', ['Buffer', 'TypedArray', 'DataView'], chunk);
        }

        let bytes = Buffer.from(chunk.buffer, chunk.byteOffset, chunk.byteLength);

        if (this.#rest.length > 0) {
            bytes = Buffer.concat([this.#rest, bytes]);
        }

        const cut = this.#cut(bytes);

        /* A copy : who gave it may write in it */
        this.#rest = Buffer.from(bytes.subarray(bytes.length - cut));

        return bytes.toString(this.encoding, 0, bytes.length - cut);
    }

    end(chunk) {
        const text = chunk === undefined ? '' : this.write(chunk);
        const rest = this.#rest;

        this.#rest = Buffer.alloc(0);

        return rest.length > 0 ? text + rest.toString(this.encoding) : text;
    }

    get lastNeed() {
        return this.#rest.length > 0 ? 1 : 0;
    }

    get lastTotal() {
        return this.#rest.length;
    }
}

module.exports = { StringDecoder };
