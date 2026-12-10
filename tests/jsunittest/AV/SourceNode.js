/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

var dsp;
var node;

Tests.register("SourceNode create", function() {
    dsp = Audio.getContext();
    node = dsp.createNode("source", 0, 2);
    Assert(node instanceof AudioNodeSource);
});

Tests.register("SourceNode with invalid input", function() {
    Assert.throws(function() {
        dsp.createNode("source", "foobar", "foobar");
    });
});

Tests.registerAsync("SourceNode open inexistent file", function(next) {
    node.addEventListener("error", function(ev) {
        // Remove ready event otherwise it will be fired by the next test
        node.removeEventListener("error");
        node.removeEventListener("ready");

        // ERR_FAILED_OPEN
        Assert.strictEqual(ev.errorCode, 1, "Invalid error code returned")

        next();
    });

    node.addEventListener("ready", function() {
        node.removeEventListener("error");
        node.removeEventListener("ready");

        throw new Error("Node fired onready callback oO");

        next();
    });

    node.open("invalidfile")
}, 5000);

Tests.registerAsync("SourceNode open invalid file", function(next) {
    node.addEventListener("error", function(ev) {
        node.removeEventListener("error");
        node.removeEventListener("ready");

        // ERR_FAILED_OPEN
        Assert.strictEqual(ev.errorCode, 1, "Invalid error code returned")

        next();
    });

    node.addEventListener("ready", function() {
        node.removeEventListener("error");
        node.removeEventListener("ready");

        throw new Error("Node fired onready callback oO");

        next();
    });

    node.open("/tmp/foo.mp3")
}, 5000);

Tests.registerAsync("SourceNode open file", function(next) {
    node.open("AV/test.mp3")
    node.addEventListener("error", function(e) {
        node.removeEventListener("error");
        throw new Error("Failed to open media file : " + JSON.stringify(e));
        next();
    });

    node.addEventListener("ready", function() {
        next();
    });
}, 5000);

Tests.register("SourceNode MetaData", function() {
    Assert.equal(JSON.stringify(node.metadata), 
                '{"title":"The Sound of Epicness (ID: 358232)","artist":"larrylarrybb","comment-eng":"This track can be found at: http://www.newgrounds.com/audio/listen/358232","album":"Newgrounds Audio Portal - http://www.newgrounds.com/audio","track":"01/01","streams":[{}]}',
                "File MetaData does not match");
});

Tests.registerAsync("SourceNode play event", function(next) {
    node.addEventListener("play", function() {
        next();
    });

    node.play();
}, 5000);

Tests.registerAsync("SourceNode pause event", function(next) {
    node.addEventListener("pause", function() {
        next();
    });

    node.pause();
}, 5000);

Tests.registerAsync("SourceNode seek", function(next) {
    node.position = 20;

    // Seeking is async
    setTimeout(function() {
        // Truncate the position, because node.position returns a float
        // and seek is not accurate to the milisecond
        Assert.strictEqual((node.position | 0), 20, "Source position is invalid. Position : " + node.position + " (was expecting 20)");
        next();
    }, 500);
}, 5000);

Tests.registerAsync("SourceNode stop", function(next) {
    node.addEventListener("stop", function() {
        next();
    });

    node.stop();
}, 5000);

Tests.registerAsync("SourceNode close", function(next) {
    node.close();
    setTimeout(function() {
        next();
    }, 1000);
}, 5000);

/*
    A file that doesn't have the sample rate of the output : 1.2 seconds of a 440 Hz sine at 48 kHz, made with

    ffmpeg -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=1.2" -ac 1 -c:a flac sine-48k.flac

    A custom node measures what the source gives (it's still 440 Hz once converted), a gain node silences it.
*/
Tests.registerAsync("SourceNode sample rate conversion", function(next) {
    var source = dsp.createNode("source", 0, 2);
    var meter = dsp.createNode("custom", 2, 2);
    var gain = dsp.createNode("gain", 2, 2);
    var target = dsp.createNode("target", 2, 0);
    var measured = null;

    for (var i = 0; i < 2; i++) {
        dsp.connect(source.output[i], meter.input[i]);
        dsp.connect(meter.output[i], gain.input[i]);
        dsp.connect(gain.output[i], target.input[i]);
    }

    gain.set("gain", 0);

    // Runs in the audio thread : counts the sign changes of the first channel
    meter.assignProcessor(function(frames, scope) {
        var data = frames.data[0];
        var state = this.state || (this.state = {last: 0, crossings: 0, samples: 0, sent: false});

        for (var i = 0; i < frames.size; i++) {
            var value = data[i];
            if (value == 0 && state.last == 0) continue; // Nothing decoded yet
            if ((state.last < 0) != (value < 0)) state.crossings++;
            state.last = value;
            state.samples++;
        }

        if (!state.sent && state.samples >= 16384) {
            state.sent = true;
            this.send({crossings: state.crossings, samples: state.samples});
        }
    });

    meter.addEventListener("message", function(msg) {
        measured = msg.data;
    });

    source.addEventListener("error", function(ev) {
        Assert(false, "Failed to play the file : " + ev.error);
    });

    source.addEventListener("ready", function() {
        source.play();
    });

    // The end of the file : everything was decoded and played
    source.addEventListener("end", function() {
        Assert(measured !== null, "Nothing was decoded");

        var frequency = (measured.crossings / 2) / (measured.samples / dsp.sampleRate);
        Assert(Math.abs(frequency - 440) < 3, "Expected 440 Hz but measured " + frequency.toFixed(1) + " Hz");

        meter.assignProcessor(null);
        source.close();

        next();
    });

    source.open("AV/sine-48k.flac");
}, 5000);

/*
    Two sources mixed by the same node, one of them doesn't play : the other one must still be heard
    (a source that had nothing to give used to stop every node it shared with others).
*/
Tests.registerAsync("SourceNode mixed with a source that doesn't play", function(next) {
    var playing = dsp.createNode("source", 0, 2);
    var paused = dsp.createNode("source", 0, 2);
    var gains = [dsp.createNode("gain", 2, 2), dsp.createNode("gain", 2, 2)];
    var meter = dsp.createNode("custom", 2, 2);
    var mute = dsp.createNode("gain", 2, 2);
    var target = dsp.createNode("target", 2, 0);
    var measured = null;

    for (var i = 0; i < 2; i++) {
        dsp.connect(playing.output[i], gains[0].input[i]);
        dsp.connect(paused.output[i], gains[1].input[i]);
        dsp.connect(gains[0].output[i], meter.input[i]);
        dsp.connect(gains[1].output[i], meter.input[i]);
        dsp.connect(meter.output[i], mute.input[i]);
        dsp.connect(mute.output[i], target.input[i]);
    }

    mute.set("gain", 0);

    meter.assignProcessor(function(frames, scope) {
        var data = frames.data[0];
        var state = this.state || (this.state = {last: 0, crossings: 0, samples: 0, sent: false});

        for (var i = 0; i < frames.size; i++) {
            var value = data[i];
            if (value == 0 && state.last == 0) continue;
            if ((state.last < 0) != (value < 0)) state.crossings++;
            state.last = value;
            state.samples++;
        }

        if (!state.sent && state.samples >= 16384) {
            state.sent = true;
            this.send({crossings: state.crossings, samples: state.samples});
        }
    });

    meter.addEventListener("message", function(msg) {
        measured = msg.data;
    });

    var ready = 0;
    var onReady = function() {
        // Both are opened, only one plays
        if (++ready == 2) playing.play();
    };

    playing.addEventListener("ready", onReady);
    paused.addEventListener("ready", onReady);

    playing.addEventListener("end", function() {
        Assert(measured !== null, "The source that plays wasn't heard");

        var frequency = (measured.crossings / 2) / (measured.samples / dsp.sampleRate);
        Assert(Math.abs(frequency - 440) < 3, "Expected 440 Hz but measured " + frequency.toFixed(1) + " Hz");

        meter.assignProcessor(null);
        playing.close();
        paused.close();

        next();
    });

    playing.open("AV/sine-48k.flac");
    paused.open("AV/sine-48k.flac");
}, 5000);
