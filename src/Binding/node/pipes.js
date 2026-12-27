'use strict';

/* The ends of the pipes of the processes, and the standard input (Core/ChildProcess.h), as streams */

const { Duplex, Readable, Writable } = require('stream');
require('buffer');

const { viewOf } = native.buffer;
const { errnoException } = require('internal/errors');
const { handlers, kinds } = native;

/* One at a time : what isn't read stays in the pipe */
function reading(stream, id) {
    handlers[kinds.data].set(id, (size, _, data) => {
        if (size > 0) {
            stream.bytesRead = (stream.bytesRead ?? 0) + size;
            stream.push(viewOf(data));
        } else if (size === 0) {
            stream.push(null);
        } else {
            stream.destroy(errnoException(size, 'read'));
        }
    });

    return () => native.read(id);
}

function closed(id) {
    handlers[kinds.data].delete(id);
    native.closePipe(id);
}

/* The writes that wait are dropped with the pipe : they aren't told */
function writing(id) {
    const pending = new Set();
    const start = (what, callback) => {
        const number = native.once((error) => {
            pending.delete(number);
            callback(error < 0 ? errnoException(error, 'write') : null);
        });

        pending.add(number);
        what(number);
    };

    return {
        write: (data, callback) => start((number) => native.write(id, data, number), callback),
        final: (callback) => start((number) => native.end(id, number), callback),
        drop: () => pending.forEach(native.forget_once)
    };
}

function readable(id) {
    const stream = new Readable({
        read() {
            ask();
        },
        destroy(error, callback) {
            closed(id);
            callback(error);
        }
    });
    const ask = reading(stream, id);

    /* As a socket that goes one way */
    stream.writable = false;

    return stream;
}

function writable(id) {
    const pipe = writing(id);

    const stream = new Writable({
        write: (data, encoding, callback) => pipe.write(data, callback),
        final: (callback) => pipe.final(callback),
        destroy(error, callback) {
            pipe.drop();
            closed(id);
            callback(error);
        }
    });

    stream.readable = false;

    return stream;
}

function duplex(reader, writer) {
    const pipe = writing(writer);
    const stream = new Duplex({
        read() {
            ask();
        },
        write: (data, encoding, callback) => pipe.write(data, callback),
        final: (callback) => pipe.final(callback),
        destroy(error, callback) {
            pipe.drop();
            closed(reader);
            closed(writer);
            callback(error);
        }
    });
    const ask = reading(stream, reader);

    return stream;
}

module.exports = { readable, writable, duplex };
