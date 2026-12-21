/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.register("Audio.getContext()", function() {
    var ctx = Audio.getContext();
    Assert(ctx instanceof AudioContext);
});

Tests.register("AudioContext defaults", function() {
    var ctx = Audio.getContext();

    Assert.equal(ctx.bufferSize, 1024);
    Assert.equal(ctx.channels, 2);
    // The rate of the output device
    Assert(ctx.sampleRate >= 22050 && ctx.sampleRate <= 96000, "sample rate " + ctx.sampleRate);
    Assert(ctx.backend.indexOf("cubeb/") == 0 || ctx.backend == "portaudio" || ctx.backend == "audiounit", "backend " + ctx.backend);
    // Nothing waits, only what the device takes if it's opened
    Assert(ctx.latency >= 0 && ctx.latency < 1, "latency " + ctx.latency);
    Assert.equal(ctx.underruns, 0);
});

Tests.register("Audio.getContext() with params", function() {
    var ctx = Audio.getContext(1024, 2, 22050);

    Assert(ctx instanceof AudioContext);

    Assert.equal(ctx.bufferSize, 1024);
    Assert.equal(ctx.channels, 2);
    Assert.equal(ctx.sampleRate, 22050);
});

Tests.register("Audio.getContext() without arguments gives the one there is", function() {
    var ctx = Audio.getContext(512, 2, 22050);

    Assert.strictEqual(Audio.getContext(), ctx, "A buffer size that isn't given is the one it has");
    Assert.equal(Audio.getContext().bufferSize, 512);
});

Tests.register("Audio.getContext() with invalid buffer size", function() {
    try {
        var ctx = Audio.getContext(-1024);
    } catch (e) {
        Assert(e.message.indexOf("Unsupported buffer size") == 0);
        return;
    }

    Assert(false, "Exception was expected");
});

Tests.register("Audio.getContext() with invalid channels", function() {
    try {
        var ctx = Audio.getContext(1024, 64);
    } catch (e) {
        Assert(e.message.indexOf("Unsupported channels number") == 0);
        return;
    }

    Assert(false, "Exception was expected");
});

Tests.register("Audio.getContext() with invalid sample rate", function() {
    try {
        var ctx = Audio.getContext(1024, 32, 11025);
    } catch (e) {
        Assert(e.message.indexOf("Unsupported sample rate") == 0);
        return;
    }

    Assert(false, "Exception was expected");
});

Tests.register("AudioContext.disconnect (invalid arguments)", function() {
    var ctx = Audio.getContext();

    Assert.throws(function() { ctx.disconnect({}, {}); });
    Assert.throws(function() { ctx.disconnect(1, 2); });
});

Tests.register("AudioNode.set (index as name)", function() {
    var node = Audio.getContext().createNode("gain", 2, 2);

    Assert.throws(function() { node.set({1: 2}); });
});

Tests.registerAsync("AudioContext: the latency and the underruns of a sound that starts", function(next) {
    var ctx = Audio.getContext(256, 2, 48000), target = ctx.createNode("target", 2, 0);
    var source = ctx.createNode("custom-source", 0, 2), playing = false, starts = 0;

    Assert(ctx.latency > 0, "The latency is known once the output is opened");

    source.assignProcessor(function(frame) {
        for (var i = 0; i < frame.size; i++) {
            frame.data[0][i] = frame.data[1][i] = 0.01;
        }
    });
    ctx.connect(source.output[0], target.input[0]);
    ctx.connect(source.output[1], target.input[1]);

    var before = ctx.underruns, timer = setInterval(function() {
        playing = !playing;

        if (playing) {
            source.play();
            starts++;
            return;
        }

        source.stop();

        if (starts == 40) {
            clearInterval(timer);
            Assert.equal(ctx.underruns - before, 0, "The first blocks being made isn't a gap");
            next();
        }
    }, 37);
}, 10000);
