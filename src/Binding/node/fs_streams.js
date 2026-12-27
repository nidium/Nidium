'use strict';

/*
    ReadStream and WriteStream. As the ones of Node.js (lib/internal/fs/streams.js) they call the functions of |fs|,
    of options.fs, or of the FileHandle : packages replace these, or open()
*/

const { Readable, Writable, finished } = require('stream');
const { Buffer } = require('buffer');
const {
    codes: { ERR_FEATURE_UNAVAILABLE_ON_PLATFORM, ERR_INCOMPATIBLE_OPTION_PAIR, ERR_INVALID_ARG_TYPE, ERR_INVALID_THIS,
             ERR_METHOD_NOT_IMPLEMENTED, ERR_OUT_OF_RANGE, ERR_STREAM_DESTROYED },
    validateBoolean, validateFunction, validateInt32, validateInteger
} = require('internal/errors');
const fs = require('fs');
const { toPath, toOptions, FileHandle, kRef, kUnref } = native.fs;

const kFs = Symbol('fs'), kBusy = Symbol('busy'), kIdle = Symbol('idle'), kFlush = Symbol('flush');

function handleFunctions(handle) {
    const told = (promise, callback, name) => promise.then((result) => callback(null, result?.[name], result?.buffer),
                                                           (error) => callback(error));

    return {
        close(fd, callback) {
            handle[kUnref]();
            told(handle.close(), callback);
        },
        fsync: (fd, callback) => told(handle.sync(), callback),
        read: (fd, buffer, offset, length, position, callback) =>
            told(handle.read(buffer, offset, length, position), callback, 'bytesRead'),
        write: (fd, buffer, offset, length, position, callback) =>
            told(handle.write(buffer, offset, length, position), callback, 'bytesWritten'),
        writev: (fd, buffers, position, callback) => told(handle.writev(buffers, position), callback, 'bytesWritten')
    };
}

/* The file : the one it's given, or the one that is opened. |names| : the functions the stream calls */
function setup(stream, path, options, flags, names) {
    const { fd } = options;

    stream[kBusy] = false;

    if (options.windowsHandle !== undefined && options.windowsHandle !== null) {
        throw fd !== undefined && fd !== null ? new ERR_INCOMPATIBLE_OPTION_PAIR('windowsHandle', 'fd')
            : new ERR_FEATURE_UNAVAILABLE_ON_PLATFORM('windowsHandle');
    }

    if (fd === undefined || fd === null) {
        stream.fd = null;
        stream[kFs] = options.fs || fs;
        validateFunction(stream[kFs].open, 'options.fs.open');
        stream.path = path instanceof URL ? toPath(path) : path;
        toPath(stream.path);
        stream.flags = options.flags ?? flags;
        stream.mode = options.mode ?? 0o666;
    } else if (typeof fd == 'number') {
        validateInt32(fd, 'fd', 0);
        stream.fd = fd;
        stream[kFs] = options.fs || fs;
    } else if (fd instanceof FileHandle) {
        if (options.fs) {
            throw new ERR_METHOD_NOT_IMPLEMENTED('FileHandle with fs');
        }
        stream.fd = fd.fd;
        stream[kFs] = handleFunctions(fd);
        fd[kRef]();
        fd.on('close', () => stream.close());
    } else {
        throw new ERR_INVALID_ARG_TYPE('options.fd', ['number', 'FileHandle'], fd);
    }

    options.autoDestroy = options.autoClose ?? true;

    for (const name of options.autoDestroy ? [...names, 'close'] : names) {
        validateFunction(stream[kFs][name], `options.fs.${name}`);
    }

    stream.start = options.start;
    stream.pos = undefined;

    if (stream.start !== undefined) {
        validateInteger(stream.start, 'start', 0);
        stream.pos = stream.start;
    }
}

/*
    The stream starts on the next tick after |callback| : a write of a listener of "open" before that would go
    before the ones that wait
*/
function construct(callback) {
    if (typeof this.fd == 'number') {
        callback();
        return;
    }

    if (typeof this.open == 'function') {
        // Replaced, as it could be when the streams had one : it says it with the events
        const { emit } = this;

        this.emit = function(name, ...args) {
            if (name === 'open') {
                this.emit = emit;
                callback();
                this.emit(name, ...args);
            } else if (name === 'error') {
                this.emit = emit;
                callback(args[0]);
            } else {
                emit.call(this, name, ...args);
            }
        };
        this.open();
        return;
    }

    this[kFs].open(this.path, this.flags, this.mode, (error, fd) => {
        if (error) {
            callback(error);
            return;
        }
        this.fd = fd;
        callback();
        native.nextTick(() => {
            this.emit('open', fd);
            this.emit('ready');
        }, []);
    });
}

/* It can't be closed while a thread uses it */
function destroy(error, callback) {
    const close = (failed) => {
        const { fd } = this;

        error = error || failed;

        if (fd === null || fd === undefined) {
            callback(error);
            return;
        }

        const end = (failure) => {
            this[kFs].close(fd, (last) => callback(last || error || failure));
            this.fd = null;
        };

        if (this[kFlush]) {
            this[kFs].fsync(fd, end);
        } else {
            end();
        }
    };

    if (this[kBusy]) {
        this[kIdle] = close;
    } else {
        close();
    }
}

function idle(stream, error) {
    stream[kBusy] = false;

    if (stream[kIdle]) {
        stream[kIdle](error);
    }
}

function finish(Stream, name, state) {
    Object.assign(Stream.prototype, { _construct: construct, _destroy: destroy });
    Object.defineProperties(Stream.prototype, {
        pending: { configurable: true, get() {
            return this.fd === null;
        } },
        autoClose: {
            get() {
                if (this[state] === undefined || this === Stream.prototype) {
                    throw new ERR_INVALID_THIS(name);
                }
                return this[state].autoDestroy;
            },
            set(value) {
                this[state].autoDestroy = value;
            }
        }
    });
}

// {{{ ReadStream
function ReadStream(path, options) {
    if (!(this instanceof ReadStream)) {
        return new ReadStream(path, options);
    }

    options = { ...toOptions(options) };
    options.highWaterMark ??= 65536;
    setup(this, path, options, 'r', ['read']);
    this.end = options.end ?? Infinity;
    this.bytesRead = 0;

    if (this.end !== Infinity) {
        validateInteger(this.end, 'end', 0);

        if (this.start !== undefined && this.start > this.end) {
            throw new ERR_OUT_OF_RANGE('start', `<= "end" (here: ${this.end})`, this.start);
        }
    }

    Readable.call(this, options);
}

Object.setPrototypeOf(ReadStream.prototype, Readable.prototype);
Object.setPrototypeOf(ReadStream, Readable);
finish(ReadStream, 'ReadStream', '_readableState');

ReadStream.prototype._read = function(size) {
    size = Math.min(this.end - (this.pos ?? this.bytesRead) + 1, size);

    if (size <= 0) {
        this.push(null);
        return;
    }

    this[kBusy] = true;
    this[kFs].read(this.fd, Buffer.allocUnsafeSlow(size), 0, size, this.pos, (error, count, buffer) => {
        if (this.destroyed) {
            idle(this, error);
            return;
        }
        this[kBusy] = false;

        if (error) {
            if (this.autoClose) {
                this.destroy(error);
            } else {
                this.emit('error', error);
            }
        } else if (count > 0) {
            if (this.pos !== undefined) {
                this.pos += count;
            }
            this.bytesRead += count;
            /* What is small doesn't keep all of it */
            this.push(count === buffer.length ? buffer : Buffer.from(buffer.subarray(0, count)));
        } else {
            this.push(null);
        }
    });
};

ReadStream.prototype.close = function(callback) {
    if (typeof callback == 'function') {
        finished(this, callback);
    }
    this.destroy();
};
// }}}

// {{{ WriteStream
function WriteStream(path, options) {
    if (!(this instanceof WriteStream)) {
        return new WriteStream(path, options);
    }

    options = { ...toOptions(options), decodeStrings: true };

    const given = options.fs;

    if (given && !given.write && !given.writev) {
        throw new ERR_INVALID_ARG_TYPE('options.fs.write', 'function', given.write);
    }

    setup(this, path, options, 'w', given ? ['write', 'writev'].filter((name) => given[name]) : []);

    if (options.flush !== undefined && options.flush !== null) {
        validateBoolean(options.flush, 'options.flush');
        validateFunction(this[kFs].fsync, 'options.fs.fsync');
    }
    this.flush = this[kFlush] = options.flush === true;
    this.bytesWritten = 0;

    if (!this[kFs].write) {
        this._write = null;
    }
    if (!this[kFs].writev) {
        this._writev = null;
    }

    Writable.call(this, options);

    if (options.encoding) {
        this.setDefaultEncoding(options.encoding);
    }
}

Object.setPrototypeOf(WriteStream.prototype, Writable.prototype);
Object.setPrototypeOf(WriteStream, Writable);
finish(WriteStream, 'WriteStream', '_writableState');

/* Until all of it is : a call may take a part. |start| calls the function with what is left */
function writeAll(stream, size, start, callback) {
    let position = stream.pos, retries = 0;

    if (position !== undefined) {
        stream.pos += size;
    }

    const next = (done) => start(done, position, (error, count) => {
        if (error?.code === 'EAGAIN') {
            error = null;
            count = 0;
        }

        const over = (failure) => {
            const { destroyed } = stream;

            stream[kBusy] = false;
            callback(failure);
            if (destroyed) {
                idle(stream, failure);
            }
        };

        if (error || stream.destroyed) {
            over(error || new ERR_STREAM_DESTROYED('write'));
            return;
        }

        stream.bytesWritten += count;
        retries = count > 0 ? 0 : retries + 1;
        done += count;

        if (position !== undefined) {
            position += count;
        }

        if (done >= size) {
            over();
        } else if (retries > 5) {
            over(new Error('write failed'));
        } else {
            next(done);
        }
    });

    stream[kBusy] = true;
    next(0);
}

WriteStream.prototype._write = function(data, encoding, callback) {
    writeAll(this, data.length, (done, position, told) => {
        this[kFs].write(this.fd, data, done, data.length - done, position, told);
    }, callback);
};

WriteStream.prototype._writev = function(data, callback) {
    const chunks = data.map(({ chunk }) => chunk);

    writeAll(this, chunks.reduce((sum, chunk) => sum + chunk.length, 0), (done, position, told) => {
        this[kFs].writev(this.fd, done === 0 ? chunks : [Buffer.concat(chunks).subarray(done)], position, told);
    }, callback);
};

WriteStream.prototype.close = function(callback) {
    if (callback) {
        if (this.closed) {
            native.nextTick(callback, []);
            return;
        }
        this.on('close', callback);
    }

    /* Closed once what waits is written, whether it closes by itself or not */
    if (!this.autoClose) {
        this.on('finish', this.destroy);
    }
    this.end();
};

WriteStream.prototype.destroySoon = WriteStream.prototype.end;
// }}}

module.exports = { ReadStream, WriteStream };
