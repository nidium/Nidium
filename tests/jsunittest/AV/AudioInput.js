/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The microphone, without one : "test:tone" hears a 440 Hz sine at half of what a sample holds, and
    "test:echo" what the graph plays, as a microphone in the room would (see src/AV/AudioInput.cpp), so
    nothing is asked to the user of the machine, and nobody is listened to.
*/

/* Gives |count| blocks of |mic| to |done|, as one array */
function InputListen(mic, count, done) {
    var blocks = [];

    mic.addEventListener("data", function(ev) {
        if (blocks.length < count) {
            blocks.push(ev.samples);

            if (blocks.length == count) {
                done(blocks);
            }
        }
    });
}

/* The mean power of |blocks|, in dB */
function InputPower(blocks) {
    var sum = 0, count = 0;

    for (var block of blocks) {
        for (var value of block) {
            sum += value * value;
        }
        count += block.length;
    }

    return 10 * Math.log10(sum / count + 1e-12);
}

/* The promise must be rejected with an exception that has this name */
function InputRejected(promise, name, next) {
    promise.then(function() {
        Assert(false, "It should have been rejected");
        next();
    }, function(error) {
        Assert.equal(error.name, name);
        Assert(error.message.length > 0, "It says why");
        next();
    });
}

Tests.registerAsync("Audio.openInput() : what is heard", function(next) {
    Audio.openInput({device: "test:tone", sampleRate: 16000, frames: 320}).then(function(mic) {
        Assert(mic instanceof AudioInput);
        Assert.equal(mic.device, "test:tone");
        Assert.equal(mic.channels, 1);
        Assert.equal(mic.sampleRate, 16000);
        Assert.equal(mic.frames, 320);
        Assert.equal(mic.closed, false);
        Assert(mic.latency >= 0 && mic.latency < 1, "latency " + mic.latency);

        InputListen(mic, 25, function(blocks) {
            var crossings = 0, peak = 0, last = -1, jump = 0;

            for (var block of blocks) {
                Assert(block instanceof Float32Array);
                Assert.equal(block.length, 320);

                for (var value of block) {
                    if ((last < 0) != (value < 0)) crossings++;
                    jump = Math.max(jump, last == -1 ? 0 : Math.abs(value - last));
                    peak = Math.max(peak, Math.abs(value));
                    last = value;
                }
            }

            // Half a second of 440 Hz
            Assert(Math.abs(crossings - 440) <= 2, crossings + " crossings");
            Assert(Math.abs(peak - 0.5) < 0.01, "peak " + peak);
            // Nothing is missing between two blocks : the sine never moves by more than this from a sample to the next
            Assert(jump < 0.09, "jump " + jump);
            Assert.equal(mic.dropped, 0);

            mic.close();
            Assert.equal(mic.closed, true);
            next();
        });
    });
}, 5000);

Tests.registerAsync("Audio.openInput() : two channels, and blocks of 20 ms by default", function(next) {
    Audio.openInput({device: "test:tone", channels: 2}).then(function(mic) {
        Assert.equal(mic.sampleRate, 48000);
        Assert.equal(mic.frames, 960);

        InputListen(mic, 1, function(blocks) {
            Assert.equal(blocks[0].length, 1920);
            Assert(blocks[0][100] != 0 && blocks[0][100] == blocks[0][101], "Both channels are the same");
            mic.close();
            next();
        });
    });
}, 5000);

Tests.registerAsync("AudioInput : nothing comes once it's closed, even from its own listener", function(next) {
    Audio.openInput({device: "test:tone", frames: 480}).then(function(mic) {
        var count = 0;

        mic.ondata = function() {
            count++;
            mic.close();
            mic.close();
        };

        setTimeout(function() {
            Assert.equal(count, 1);
            next();
        }, 200);
    });
}, 5000);

Tests.registerAsync("AudioInput : what came while the loop was busy isn't lost, up to some seconds", function(next) {
    Audio.openInput({device: "test:tone", sampleRate: 8000, frames: 800}).then(function(mic) {
        var frames = 0, busy = true, end = performance.now() + 500;

        mic.addEventListener("data", function(ev) {
            frames += ev.samples.length;

            if (busy) {
                busy = false;
                while (performance.now() < end);
            } else if (frames >= 4000) {
                Assert.equal(mic.dropped, 0);
                Assert(performance.now() < end + 200, "It comes at once, not at the pace it was heard");
                mic.close();
                next();
            }
        });
    });
}, 5000);

Tests.registerAsync("AudioInput : the microphone is unplugged", function(next) {
    Audio.openInput({device: "test:lost"}).then(function(mic) {
        var heard = false;

        mic.addEventListener("data", function() { heard = true; });
        mic.addEventListener("lost", function() {
            Assert(heard);
            Assert.equal(mic.closed, true);
            next();
        });
    });
}, 5000);

Tests.registerAsync("Audio.openInput() : the user doesn't want to", function(next) {
    InputRejected(Audio.openInput({device: "test:denied"}), "NotAllowedError", next);
}, 5000);

Tests.registerAsync("Audio.openInput() : no such microphone", function(next) {
    InputRejected(Audio.openInput({device: "there is no microphone called this"}), "NotFoundError", next);
}, 10000);

Tests.registerAsync("Audio.openInput() : invalid options", function(next) {
    var wrong = [12, {device: 12}, {channels: 0}, {channels: 1.5}, {channels: "two"}, {sampleRate: 100}, {sampleRate: NaN}, {frames: 1},
                 {sampleRate: 22050, echoCancellation: true}];

    Promise.allSettled(wrong.map(function(options) { return Audio.openInput(options); })).then(function(all) {
        all.forEach(function(one, i) {
            Assert.equal(one.status, "rejected", JSON.stringify(wrong[i]));
            Assert(one.reason.message.indexOf("openInput() :") == 0, one.reason.message);
        });
        next();
    });
}, 5000);

Tests.registerAsync("Audio.getInputs() and getOutputs()", function(next) {
    Promise.all([Audio.getInputs(), Audio.getOutputs()]).then(function(lists) {
        // A machine can have neither
        for (var list of lists) {
            Assert(Array.isArray(list));

            for (var device of list) {
                Assert(typeof device.id == "string" && device.id != "");
                Assert(typeof device.name == "string" && device.name != "");
                Assert.equal(typeof device.default, "boolean");
                Assert(device.channels > 0, "channels " + device.channels);
                Assert(device.sampleRate > 0, "sample rate " + device.sampleRate);
            }
        }

        next();
    });
}, 10000);

Tests.registerAsync("AudioContext.setSinkId()", function(next) {
    var dsp = Audio.getContext();

    Assert.equal(dsp.sinkId, "");

    InputRejected(dsp.setSinkId("there is no output called this"), "NotFoundError", function() {
        Assert.equal(dsp.sinkId, "");

        Audio.getOutputs().then(function(list) {
            if (list.length == 0) {
                next();
                return;
            }

            // The graph goes on with the other device : what is played is heard by a node, at a volume of 0
            var source = dsp.createNode("custom-source", 0, 2), target = dsp.createNode("target", 2, 0), gain = dsp.createNode("gain", 2, 2);
            var blocks = 0;

            for (var i = 0; i < 2; i++) {
                dsp.connect(source.output[i], gain.input[i]);
                dsp.connect(gain.output[i], target.input[i]);
            }

            gain.set("gain", 0);
            source.assignProcessor(function(frames) { this.send(frames.size); });
            source.addEventListener("message", function() { blocks++; });
            source.play();

            setTimeout(function() {
                Assert(blocks > 0, "It plays on the default output");

                dsp.setSinkId(list[0].id).then(function() {
                    var before = blocks;

                    Assert.equal(dsp.sinkId, list[0].id);

                    setTimeout(function() {
                        Assert(blocks > before + 5, (blocks - before) + " blocks on the other one");

                        dsp.setSinkId("").then(function() {
                            Assert.equal(dsp.sinkId, "");
                            source.stop();
                            dsp.disconnect(source.output[0], gain.input[0]);
                            dsp.disconnect(source.output[1], gain.input[1]);
                            next();
                        });
                    }, 500);
                });
            }, 500);
        });
    });
}, 15000);

/*
    The music the graph plays, heard by "test:echo", is removed when it's asked : the tests run with
    NIDIUM_MUTE=1, the speakers get silence and what would be played is still what is removed.
*/
Tests.registerAsync("Audio.openInput() : the echo of what is played is removed", function(next) {
    var dsp = Audio.getContext();
    var source = dsp.createNode("source", 0, 2), target = dsp.createNode("target", 2, 0);
    var rate = dsp.sampleRate % 100 == 0 ? dsp.sampleRate : 48000;

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], target.input[i]);
    }

    source.addEventListener("error", function(ev) {
        Assert(false, "Failed to play the file : " + ev.error);
    });

    source.addEventListener("ready", function() {
        source.play();

        var options = {device: "test:echo", sampleRate: rate, frames: rate / 10};

        Promise.all([Audio.openInput(options), Audio.openInput(Object.assign({echoCancellation: true}, options))]).then(function(mics) {
            var raw = mics[0], clean = mics[1];
            var heard = [];

            Assert.equal(raw.echoCancellation, false);
            Assert.equal(clean.echoCancellation, true);
            Assert.equal(clean.noiseSuppression, false);
            Assert.equal(clean.autoGainControl, false);

            // 4 seconds : 2 to learn the room, 2 to measure
            mics.forEach(function(mic, i) {
                InputListen(mic, 40, function(blocks) {
                    heard[i] = blocks.slice(20);

                    if (heard[0] && heard[1]) {
                        var before = InputPower(heard[0]), after = InputPower(heard[1]);

                        Assert(before > -45, "The microphone hears the music : " + before.toFixed(1) + " dB");
                        Assert(before - after > 15, "Removed : " + (before - after).toFixed(1) + " dB");

                        raw.close();
                        clean.close();
                        source.stop();
                        source.close();
                        for (var c = 0; c < 2; c++) {
                            dsp.disconnect(source.output[c], target.input[c]);
                        }
                        next();
                    }
                });
            });
        });
    });

    source.open("AV/358232_j_s_song.mp3");
}, 15000);

Tests.registerAsync("Audio.openInput() : noise suppression and level, in blocks of the size asked", function(next) {
    var options = {device: "test:tone", sampleRate: 16000, frames: 256, noiseSuppression: true, autoGainControl: true};

    Audio.openInput(options).then(function(mic) {
        Assert.equal(mic.echoCancellation, false);
        Assert.equal(mic.noiseSuppression, true);
        Assert.equal(mic.autoGainControl, true);
        // A block of 10 ms waits to be whole
        Assert(mic.latency >= 0.01, "latency " + mic.latency);

        InputListen(mic, 20, function(blocks) {
            for (var block of blocks) {
                Assert.equal(block.length, 256);

                for (var value of block) {
                    Assert(Math.abs(value) <= 1, "A sample is " + value);
                }
            }

            mic.close();
            next();
        });
    });
}, 5000);

