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
        Assert(e.message.indexOf("Unsuported buffer size") == 0);
        return;
    }

    Assert(false, "Exception was expected");
});

Tests.register("Audio.getContext() with invalid channels", function() {
    try {
        var ctx = Audio.getContext(1024, 64);
    } catch (e) {
        Assert(e.message.indexOf("Unsuported channels number") == 0);
        return;
    }

    Assert(false, "Exception was expected");
});

Tests.register("Audio.getContext() with invalid sample rate", function() {
    try {
        var ctx = Audio.getContext(1024, 32, 11025);
    } catch (e) {
        Assert(e.message.indexOf("Unsuported sample rate") == 0);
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
