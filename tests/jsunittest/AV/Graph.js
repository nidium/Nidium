/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What goes through the graph, heard by a custom node (nothing goes to the speakers : a gain of 0
    comes after it). AV/sine-48k.flac is 1.2 seconds of a 440 Hz sine.
*/

import OS from "OS";

/* Runs in the audio thread : counts the samples that aren't silence, and the sign changes */
function GraphMeter(frames, scope) {
    var data = frames.data[0];
    var state = this.state || (this.state = {last: 0, crossings: 0, samples: 0, heard: 0});

    for (var i = 0; i < frames.size; i++) {
        var value = data[i];
        if (value != 0) state.heard++;
        if (value == 0 && state.last == 0) continue; // Nothing yet
        if ((state.last < 0) != (value < 0)) state.crossings++;
        state.last = value;
        state.samples++;
    }

    this.send({crossings: state.crossings, samples: state.samples, heard: state.heard});
}

/* A meter of |channels| channels wired to the target through a gain of 0 */
function GraphListen(dsp, channels) {
    var meter = dsp.createNode("custom", channels, channels);
    var mute = dsp.createNode("gain", channels, 2);
    var target = dsp.createNode("target", 2, 0);
    var self = {meter: meter, mute: mute, target: target, measured: null};

    for (var i = 0; i < 2; i++) {
        dsp.connect(meter.output[Math.min(i, channels - 1)], mute.input[Math.min(i, channels - 1)]);
        dsp.connect(mute.output[i], target.input[i]);
    }

    mute.set("gain", 0);
    meter.assignProcessor(GraphMeter);
    meter.addEventListener("message", function(msg) {
        self.measured = msg.data;
    });

    self.frequency = function() {
        return (self.measured.crossings / 2) / (self.measured.samples / dsp.sampleRate);
    };

    return self;
}

Tests.registerAsync("Graph : the last samples of a file are played", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("source", 0, 2);
    var listen = GraphListen(dsp, 2);

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], listen.meter.input[i]);
    }

    source.addEventListener("ready", function() {
        source.play();
    });

    source.addEventListener("end", function() {
        // The messages of the last blocks are on their way
        setTimeout(function() {
            var expected = Math.round(1.2 * dsp.sampleRate);

            Assert(listen.measured !== null, "Nothing was played");
            // The end of a file is rarely a whole block : what was left of it was dropped
            Assert(Math.abs(listen.measured.samples - expected) < 64,
                   "Expected " + expected + " samples but heard " + listen.measured.samples);

            listen.meter.assignProcessor(null);
            source.close();
            next();
        }, 100);
    });

    source.open("AV/sine-48k.flac");
}, 5000);

Tests.registerAsync("Graph : a source with one channel", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("source", 0, 1);
    var listen = GraphListen(dsp, 1);

    dsp.connect(source.output[0], listen.meter.input[0]);

    source.addEventListener("ready", function() {
        source.play();
    });

    source.addEventListener("end", function() {
        setTimeout(function() {
            Assert(listen.measured !== null, "Nothing was played");

            // The two channels of the file, read as one, would be an octave lower
            var frequency = listen.frequency();
            Assert(Math.abs(frequency - 440) < 3, "Expected 440 Hz but measured " + frequency.toFixed(1) + " Hz");

            listen.meter.assignProcessor(null);
            source.close();
            next();
        }, 100);
    });

    source.open("AV/sine-48k.flac");
}, 5000);

Tests.registerAsync("Graph : wires removed in the order they were added", function(next) {
    var dsp = Audio.getContext();
    var quiet = dsp.createNode("source", 0, 2);
    var playing = dsp.createNode("source", 0, 2);
    var listen = GraphListen(dsp, 2);
    var ready = 0;

    for (var i = 0; i < 2; i++) {
        dsp.connect(quiet.output[i], listen.meter.input[i]);
        dsp.connect(playing.output[i], listen.meter.input[i]);
    }

    // The first wire of each input, then the second : the second one used to stay
    for (var i = 0; i < 2; i++) {
        dsp.disconnect(quiet.output[i], listen.meter.input[i]);
        dsp.disconnect(playing.output[i], listen.meter.input[i]);
    }

    for (var i = 0; i < 2; i++) {
        dsp.connect(quiet.output[i], listen.meter.input[i]);
    }

    var onReady = function() {
        if (++ready < 2) return;

        // Only the one that isn't wired anymore plays
        playing.play();

        setTimeout(function() {
            Assert(listen.measured === null || listen.measured.heard == 0,
                   "A source that was disconnected is heard");

            listen.meter.assignProcessor(null);
            playing.close();
            quiet.close();
            next();
        }, 400);
    };

    quiet.addEventListener("ready", onReady);
    playing.addEventListener("ready", onReady);

    quiet.open("AV/sine-48k.flac");
    playing.open("AV/sine-48k.flac");
}, 5000);

Tests.registerAsync("Graph : the same wire twice is one wire", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("source", 0, 2);
    var listen = GraphListen(dsp, 2);
    var loudest = 0;

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], listen.meter.input[i]);
        dsp.connect(source.output[i], listen.meter.input[i]);
    }

    listen.meter.assignProcessor(function(frames, scope) {
        var data = frames.data[0];
        var max = this.max || 0;

        for (var i = 0; i < frames.size; i++) {
            if (Math.abs(data[i]) > max) max = Math.abs(data[i]);
        }

        this.max = max;
        this.send(max);
    });

    listen.meter.removeEventListener("message");
    listen.meter.addEventListener("message", function(msg) {
        loudest = msg.data;
    });

    source.addEventListener("ready", function() {
        source.play();
    });

    source.addEventListener("end", function() {
        setTimeout(function() {
            Assert(loudest > 0, "Nothing was played");
            Assert(loudest <= 1, "The source is heard twice : a peak of " + loudest.toFixed(2));

            listen.meter.assignProcessor(null);
            source.close();
            next();
        }, 100);
    });

    source.open("AV/sine-48k.flac");
}, 5000);

/*
    A node wired back to a node before it. Each of the two used to wait for the other : nothing
    after them was played.
*/
Tests.registerAsync("Graph : a feedback loop is played", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("source", 0, 2);
    var mix = dsp.createNode("gain", 2, 2);
    var echo = dsp.createNode("gain", 2, 2);
    var listen = GraphListen(dsp, 2);

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], mix.input[i]);
        dsp.connect(mix.output[i], listen.meter.input[i]);
        // The loop : what the mix gives comes back to it, a block later and half as loud
        dsp.connect(mix.output[i], echo.input[i]);
        dsp.connect(echo.output[i], mix.input[i]);
    }

    echo.set("gain", 0.5);

    source.addEventListener("ready", function() {
        source.play();
    });

    source.addEventListener("end", function() {
        setTimeout(function() {
            Assert(listen.measured !== null && listen.measured.heard > 0, "Nothing was played");

            var frequency = listen.frequency();
            Assert(Math.abs(frequency - 440) < 3, "Expected 440 Hz but measured " + frequency.toFixed(1) + " Hz");

            listen.meter.assignProcessor(null);
            source.close();
            next();
        }, 100);
    });

    source.open("AV/sine-48k.flac");
}, 5000);

/*
    The arrays of a block are the ones of the node, made once (2026-12-20):
    the same from a block to the next, and a processor that replaces one of them (`frames.data[0] = mine`)
    gets the block in the array of the node at the next call.
*/
Tests.registerAsync("Graph : the arrays of a block are the node's, replaced ones too", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("custom-source", 0, 2);
    var node = dsp.createNode("custom", 2, 2);
    var mute = dsp.createNode("gain", 2, 2);
    var target = dsp.createNode("target", 2, 0);
    var seen = null;

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], node.input[i]);
        dsp.connect(node.output[i], mute.input[i]);
        dsp.connect(mute.output[i], target.input[i]);
    }

    mute.set("gain", 0);

    source.assignProcessor(function(frames, scope) {
        for (var c = 0; c < 2; c++) {
            for (var i = 0; i < frames.size; i++) frames.data[c][i] = 0.25;
        }
    });

    node.assignProcessor(function(frames, scope) {
        var n = this.n = (this.n || 0) + 1;

        if (n == 1) {
            this.right = frames.data[1];
        } else if (n == 2) {
            this.mine = new Float32Array(frames.size).fill(9);
            frames.data[0] = this.mine;
            frames.data.length = 1;
        } else if (!this.report) {
            // After the replacement: the input, in the array of the node
            this.report = { first: frames.data[0][0], length: frames.data.length,
                            same: frames.data[0] === this.mine, right: frames.data[1] === this.right };
            this.send(this.report);
        }
    });

    node.addEventListener("message", function(msg) {
        seen = msg.data;
    });

    source.play();

    setTimeout(function() {
        source.stop();
        source.assignProcessor(null);
        node.assignProcessor(null);

        Assert(seen !== null, "The processor said nothing");
        Assert.equal(seen.first, 0.25, "The input of the block, not the array that was put there");
        Assert.equal(seen.length, 2, "The channels of the node");
        Assert(!seen.same, "The array of the node");
        Assert(seen.right, "The same array from a block to the next");

        next();
    }, 400);
}, 5000);

/*
    A click on each channel, at different times, through a delay node : each one comes back on its
    channel, 100 ms later. (The two channels used to share one delay line.)
*/
Tests.registerAsync("Graph : a delay node delays each channel", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("custom-source", 0, 2);
    var delay = dsp.createNode("delay", 2, 2);
    var meter = dsp.createNode("custom", 2, 2);
    var mute = dsp.createNode("gain", 2, 2);
    var target = dsp.createNode("target", 2, 0);
    var clicks = null;

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], delay.input[i]);
        dsp.connect(delay.output[i], meter.input[i]);
        dsp.connect(meter.output[i], mute.input[i]);
        dsp.connect(mute.output[i], target.input[i]);
    }

    mute.set("gain", 0);
    delay.set("delay", 100);
    delay.set("feedback", 0.5);
    delay.set("wet", 1);

    // One sample at 1 on the left at the very start, one on the right 1000 samples later
    source.assignProcessor(function(frames, scope) {
        var at = this.at || 0;

        for (var c = 0; c < 2; c++) {
            for (var i = 0; i < frames.size; i++) {
                frames.data[c][i] = (at + i == c * 1000) ? 1 : 0;
            }
        }

        this.at = at + frames.size;
    });

    // Where the samples that aren't silence are, on each channel
    meter.assignProcessor(function(frames, scope) {
        var at = this.at || 0;
        var found = this.found || (this.found = [[], []]);

        for (var c = 0; c < 2; c++) {
            for (var i = 0; i < frames.size; i++) {
                if (frames.data[c][i] != 0 && found[c].length < 4) found[c].push(at + i);
            }
        }

        this.at = at + frames.size;
        this.send(found);
    });

    meter.addEventListener("message", function(msg) {
        clicks = msg.data;
    });

    source.play();

    setTimeout(function() {
        var after = Math.round(0.1 * dsp.sampleRate);

        source.stop();
        source.assignProcessor(null);
        meter.assignProcessor(null);

        Assert(clicks !== null, "Nothing was played");
        // The click, then its echo
        Assert.equal(clicks[0][0], 0);
        Assert.equal(clicks[0][1], after, "The echo of the left channel");
        Assert.equal(clicks[1][0], 1000);
        Assert.equal(clicks[1][1], 1000 + after, "The echo of the right channel");

        next();
    }, 600);
}, 5000);

/*
    The audio thread has ctypes, as the main one: a source can ask a library for its samples at
    each block. Here the C library fills the block (memset(), with the bytes of 0.747...) and says
    which process it's in.
*/
// iOS has no ctypes (JS/JS_ctypes.js)
(typeof ctypes == "undefined" ? () => {} : Tests.registerAsync.bind(Tests))("Graph : a library called with ctypes on the audio thread", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("custom-source", 0, 2);
    var mute = dsp.createNode("gain", 2, 2);
    var target = dsp.createNode("target", 2, 0);
    var windows = OS.platform == "windows";
    var name = OS.platform == "mac" ? "libSystem.dylib" : (windows ? "kernel32.dll" : "libc.so.6");
    var libc = ctypes.open(name);
    var pid = libc.declare(windows ? "GetCurrentProcessId" : "getpid", ctypes.default_abi, ctypes.int32_t)();
    var said = null;

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], mute.input[i]);
        dsp.connect(mute.output[i], target.input[i]);
    }

    mute.set("gain", 0);

    // The library is opened there too, when its name comes: a function of the main thread can't be given
    source.assignSetter(function(key, value, scope) {
        if (key == "library") {
            var lib = ctypes.open(value);

            this.getpid = lib.declare(value == "kernel32.dll" ? "GetCurrentProcessId" : "getpid", ctypes.default_abi, ctypes.int32_t);
            // (kernel32.dll has none)
            this.memset = (value == "kernel32.dll" ? ctypes.open("ntdll.dll") : lib).declare("memset", ctypes.default_abi, ctypes.voidptr_t, ctypes.voidptr_t,
                                      ctypes.int32_t, ctypes.size_t);
        }
    });

    source.assignProcessor(function(frames, scope) {
        if (!this.memset) {
            return;
        }

        // A typed array is given as the address of its samples
        this.memset(frames.data[0], 0x3f, frames.size * 4);
        this.send({ pid: this.getpid(), first: frames.data[0][0], last: frames.data[0][frames.size - 1] });
    });

    source.addEventListener("message", function(msg) {
        said = msg.data;
    });

    source.set("library", name);
    source.play();

    setTimeout(function() {
        source.stop();
        source.assignProcessor(null);

        Assert(said !== null, "The processor said nothing");
        Assert.equal(said.pid, pid, "getpid() on the audio thread");
        Assert(Math.abs(said.first - 0.7470588) < 0.0001, "The first sample is " + said.first);
        Assert.equal(said.last, said.first, "The whole block was filled");

        next();
    }, 500);
}, 5000);

Tests.registerAsync("Graph : the position of a source moves with the time", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("source", 0, 2);
    var listen = GraphListen(dsp, 2);

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], listen.meter.input[i]);
    }

    source.addEventListener("ready", function() {
        source.play();

        // Once the device plays it : what is heard is then known at any time, not only when the device asks for more
        setTimeout(function() {
            var readings = [];
            var start = performance.now();

            (function read() {
                readings.push([performance.now() / 1000, source.position]);

                // Every 8 ms : a jump of the device's position is then seen once, not over several readings
                if (performance.now() - start < 500) {
                    return setTimeout(read, 8);
                }

                var steps = 0;

                for (var i = 1; i < readings.length; i++) {
                    var time = readings[i][0] - readings[i - 1][0];
                    var moved = readings[i][1] - readings[i - 1][1];

                    // It moved by what the device takes at once (10 ms), or not at all
                    if (Math.abs(moved - time) > 0.004) steps++;
                }

                var pace = (readings[readings.length - 1][1] - readings[0][1])
                           / (readings[readings.length - 1][0] - readings[0][0]);

                // About 55 in 500 ms, a little less on a phone
                Assert(readings.length > 40, "Only " + readings.length + " readings");
                Assert(steps <= readings.length / 20, steps + " readings of " + readings.length + " are off by more than 4 ms");
                Assert(Math.abs(pace - 1) < 0.02, "A second of sound in " + (1 / pace) + " s");
                // What is heard is behind what was read from the file, never ahead
                Assert(source.position > 0.3 && source.position < 0.9, "After 0.8 s the source is at " + source.position);

                listen.meter.assignProcessor(null);
                source.close();
                next();
            })();
        }, 300);
    });

    source.open("AV/sine-48k.flac");
}, 5000);

/*
    An analyser lets its inputs through and gives what is heard of them: a sine of 1 kHz on the
    left and one of 3 kHz at half its amplitude on the right, made by a custom source
*/
Tests.registerAsync("Graph : an analyser gives the samples heard and their spectrum", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("custom-source", 0, 2);
    var analyser = dsp.createNode("analyser", 2, 2);
    var mute = dsp.createNode("gain", 2, 2);
    var target = dsp.createNode("target", 2, 0);

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], analyser.input[i]);
        dsp.connect(analyser.output[i], mute.input[i]);
        dsp.connect(mute.output[i], target.input[i]);
    }

    mute.set("gain", 0);

    // The processor runs on the audio thread: the rate is given to it
    source.assignSetter(function(key, value) {
        this[key] = value;
    });
    source.assignProcessor(function(frames, scope) {
        var rate = this.rate;

        if (!rate) {
            return;
        }

        this.at = this.at || 0;
        for (var i = 0; i < frames.size; i++, this.at++) {
            frames.data[0][i] = Math.sin(2 * Math.PI * 1000 * this.at / rate);
            frames.data[1][i] = 0.5 * Math.sin(2 * Math.PI * 3000 * this.at / rate);
        }
    });

    var silent = new Float32Array(256);
    Assert(!analyser.getSamples(silent), "Nothing was heard yet");

    source.set("rate", dsp.sampleRate);
    source.play();

    setTimeout(function() {
        var left = new Float32Array(1024), right = new Float32Array(1024), mean = new Float32Array(1024);
        var peak = function(samples) {
            var max = 0;
            for (var i = 0; i < samples.length; i++) max = Math.max(max, Math.abs(samples[i]));
            return max;
        };
        var loudest = function(bins) {
            var at = 0;
            for (var i = 1; i < bins.length; i++) if (bins[i] > bins[at]) at = i;
            return at;
        };

        Assert(analyser.getSamples(left, 0), "The left channel was heard");
        Assert(analyser.getSamples(right, 1), "The right channel was heard");
        Assert(analyser.getSamples(mean), "Their mean was heard");
        Assert(Math.abs(peak(left) - 1) < 0.02, "The left channel goes up to " + peak(left));
        Assert(Math.abs(peak(right) - 0.5) < 0.02, "The right channel goes up to " + peak(right));

        // 512 bins of a transform of 1024 samples: a bin is rate / 1024 wide
        var bins = new Float32Array(512), width = dsp.sampleRate / 1024;

        Assert(analyser.getSpectrum(bins, { channel: 0 }), "The spectrum of the left channel");
        Assert(Math.abs(loudest(bins) * width - 1000) <= width, "The left channel is at " + loudest(bins) * width + " Hz");
        // A sine of amplitude 1 gives 1024 / 4 with the window of Hann, spread over two or three bins
        Assert(bins[loudest(bins)] > 120 && bins[loudest(bins)] < 260, "Its magnitude is " + bins[loudest(bins)]);

        Assert(analyser.getSpectrum(bins, { channel: 1, window: "none" }), "The spectrum of the right channel");
        Assert(Math.abs(loudest(bins) * width - 3000) <= width, "The right channel is at " + loudest(bins) * width + " Hz");

        Assert.throws(function() { analyser.getSamples(left, 2); });
        Assert.throws(function() { analyser.getSamples([0, 0]); });
        Assert.throws(function() { analyser.getSpectrum(new Float32Array(500)); });
        Assert.throws(function() { analyser.getSpectrum(bins, { window: "blackman" }); });
        Assert.throws(function() { dsp.createNode("analyser", 2, 1); });

        source.stop();
        source.assignProcessor(null);

        next();
    }, 600);
}, 5000);
