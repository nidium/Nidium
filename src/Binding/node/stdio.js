'use strict';

/* process.stdin, stdout and stderr */

const { Writable } = require('stream');
const { uvException } = require('internal/errors');
const { files, ops, terminal, constants: { errno: { EAGAIN } } } = native;

function input() {
    const stream = require('internal/pipes').readable(native.openReader(0));

    stream.fd = 0;

    if (terminal(0) !== undefined) {
        stream.isTTY = true;
        stream.isRaw = false;
        stream.setRawMode = (raw) => {
            const error = terminal(0, !!raw);

            if (error < 0) {
                stream.emit('error', uvException({ errno: error, syscall: 'setRawMode' }));
            } else {
                stream.isRaw = !!raw;
            }
            return stream;
        };
    }
    stream.ref = stream.unref = () => stream;

    return stream;
}

function output(fd) {
    const write = (data) => {
        native.flush();

        for (let bytes = data; bytes.length > 0;) {
            const count = files(ops.write, 0, fd, undefined, bytes, -1);

            /* One that doesn't wait, and is full */
            if (count === -EAGAIN) {
                continue;
            }
            if (count < 0) {
                return uvException({ errno: count, syscall: 'write' });
            }
            bytes = bytes.subarray(count);
        }
        return null;
    };
    const stream = new Writable({
        write: (data, encoding, callback) => callback(write(data)),
        /* It's the one of the process : it stays open */
        destroy: (error, callback) => callback(error)
    });

    stream.fd = fd;
    stream._type = 'fs';
    stream.ref = stream.unref = () => stream;

    if (terminal(fd) !== undefined) {
        stream._type = 'tty';
        stream.isTTY = true;
        Object.defineProperties(stream, {
            columns: { configurable: true, enumerable: true, get: () => terminal(fd)?.[0] },
            rows: { configurable: true, enumerable: true, get: () => terminal(fd)?.[1] }
        });
        stream.getWindowSize = () => terminal(fd);
        stream.getColorDepth = (env = native.global.env) => (env.NO_COLOR || env.TERM === 'dumb' ? 1
            : /^(truecolor|24bit)$/.test(env.COLORTERM) ? 24 : /-256(color)?$/.test(env.TERM) ? 8 : 4);
        stream.hasColors = (count = 16, env) => count <= 2 ** stream.getColorDepth(typeof count == 'object' ? count : env);
        for (const [name, code] of [['clearScreenDown', () => '\x1b[0J'],
                                    ['clearLine', (dir) => (dir < 0 ? '\x1b[1K' : dir > 0 ? '\x1b[0K' : '\x1b[2K')],
                                    ['cursorTo', (x, y) => (typeof y == 'number' ? `\x1b[${y + 1};${x + 1}H` : `\x1b[${x + 1}G`)],
                                    ['moveCursor', (x, y) => (x < 0 ? `\x1b[${-x}D` : x > 0 ? `\x1b[${x}C` : '')
                                        + (y < 0 ? `\x1b[${-y}A` : y > 0 ? `\x1b[${y}B` : '')]]) {
            stream[name] = (...args) => stream.write(code(...args), typeof args.at(-1) == 'function' ? args.at(-1) : undefined);
        }
        stream.on('newListener', function resized(name) {
            if (name === 'resize') {
                stream.off('newListener', resized);
                native.global.on('SIGWINCH', () => stream.emit('resize'));
            }
        });
    }

    return stream;
}

module.exports = { input, output };
