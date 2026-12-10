/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

var c = new Canvas(1280, 1024);
var ctx = c.getContext("2d");
var dsp = Audio.getContext();
var target = dsp.createNode("target", 2, 0);
document.canvas.add(c);
var video = new Video(c);

Tests.registerAsync("Video.open(invalid file)", function(next) {
    video.addEventListener("error", function(ev) {
        video.removeEventListener("error");
        Assert.strictEqual(ev.errorCode, 1, "Invalid error code returned")
        next();
    });

    video.open("invalid");
}, 5000);

Tests.register("Video access to uninitialized properties", function() {
    Assert.strictEqual(video.width, -1, "Video width does not match");
    Assert.strictEqual(video.height, -1, "Video height does not match");
    Assert.strictEqual(video.duration, 0, "Video duration is incorrect");
    Assert.strictEqual(video.bitrate, 0, "Unexpected bitrate");
    Assert.strictEqual(video.metadata, undefined, "File MetaData does not match");
    Assert.strictEqual(video.getAudioNode(), null, "Node should not be defined");
});


Tests.registerAsync("Video.open", function(next) {
    video.close();

    video = new Video(c);

    video.addEventListener("ready", function() {
        video.removeEventListener("ready");
        video.removeEventListener("error");
        next();
    });
    video.addEventListener("error", function(ev) {
        video.removeEventListener("ready");
        video.removeEventListener("error");

        Assert("Failed to open video");
    });
    video.open("AV/video.ogg");
}, 5000);

Tests.register("Video.width/height", function() {
    Assert.strictEqual(video.width, 720, "Video width does not match");
    Assert.strictEqual(video.height, 400, "Video height does not match");
});

Tests.register("Video.duration", function() {
    // FFmpeg 9.1 reports this file as 7.00s starting at 0 (4.4 : 6.98s starting at 0.017)
    Assert.strictEqual(video.duration, 7, "Video duration is incorrect");
});

Tests.register("Video.bitrate", function() {
    Assert.strictEqual(video.bitrate, 669693, "Unexpected bitrate");
});

Tests.register("Video.metadata", function() {
    Assert(JSON.stringify(video.metadata) == '{"streams":[{"ENCODER":"ffmpeg2theora 0.19"},{"ENCODER":"ffmpeg2theora 0.19"}]}',
        "File MetaData does not match");
});

Tests.register("Video.getAudioNode", function() {
    var node = video.getAudioNode();
    Assert(node instanceof AudioNodeSourceVideo, "Video should have an audio node");
}, 5000);

Tests.registerAsync("Video.play", function(next) {
    video.addEventListener("play", function() {
        video.removeEventListener("play");
        next();
    });

    video.play();
}, 5000);

Tests.registerAsync("Video.addEventListener(\"frame\")", function(next) {
    video.addEventListener("frame", function() {
        video.removeEventListener("frame");
        next();
    });
}, 5000);

Tests.register("Video.shownFrames, droppedFrames", function() {
    Assert(video.shownFrames >= 1, "A picture was shown and none is counted : " + video.shownFrames);
    Assert.strictEqual(video.droppedFrames, 0, "Pictures dropped at 25 per second");
});

Tests.registerAsync("Video.pause", function(next) {
    video.addEventListener("pause", function() {
        video.removeEventListener("pause");
        next();
    });

    video.pause();
}, 5000);

/*
    The video of the file starts at 1.2 s (its sound at 0), has 25 pictures per second up to 6.96 s,
    and keyframes at 1.2, 3.2, 3.88, 5 and 6 s.
*/
function VideoShows(what, expected, next) {
    video.addEventListener("frame", function() {
        video.removeEventListener("frame");
        Assert.strictEqual(video.position, expected, "Wrong picture : " + video.position + " (expected " + expected + ")");
        next();
    });
    what();
}

Tests.registerAsync("Video.position before the first picture", function(next) {
    VideoShows(() => { video.position = 1; }, 1.2, next);
}, 5000);

Tests.registerAsync("Video.nextFrame", function(next) {
    VideoShows(() => video.nextFrame(), 1.24, next);
}, 5000);

Tests.registerAsync("Video \"seek\" event", function(next) {
    video.addEventListener("seek", function() {
        video.removeEventListener("seek");
        next();
    });

    video.position = 3;
}, 5000);

Tests.registerAsync("Video.position is the picture of that time", function(next) {
    // Between two keyframes, and between two pictures : the one that is on screen then
    VideoShows(() => { video.position = 4.51; }, 4.48, next);
}, 5000);

Tests.registerAsync("Video.position shortly after", function(next) {
    VideoShows(() => { video.position = 4.72; }, 4.72, next);
}, 5000);

Tests.registerAsync("Video.position before", function(next) {
    VideoShows(() => { video.position = 2; }, 2, next);
}, 5000);

Tests.registerAsync("Video.prevFrame", function(next) {
    VideoShows(() => video.prevFrame(), 1.96, next);
}, 5000);

Tests.registerAsync("Video.frameAt, keyframe", function(next) {
    VideoShows(() => video.frameAt(4.5, true), 3.88, next);
}, 5000);

Tests.registerAsync("Video.position after the last picture", function(next) {
    VideoShows(() => { video.position = 6.99; }, 6.96, next);
}, 5000);

Tests.registerAsync("Video.position back from the end", function(next) {
    VideoShows(() => { video.position = 5.2; }, 5.2, next);
}, 5000);

Tests.registerAsync("Video.stop", function(next) {
    video.addEventListener("stop", function() {
        video.removeEventListener("stop");
        next();
    });

    video.stop();
}, 5000);

Tests.registerAsync("Video.close", function(next) {
    video.close();
    setTimeout(function() {
        next();
    }, 1000);
}, 5000);

/*
    The colors of a frame. The files are 4 quadrants (red, green, blue and gray) of 2 seconds without sound, made with :

    ffmpeg -f lavfi -i "color=c=0xFF0000:s=160x120,format=rgb24[a];color=c=0x00FF00:s=160x120,format=rgb24[b];
        color=c=0x0000FF:s=160x120,format=rgb24[c];color=c=0x808080:s=160x120,format=rgb24[d];
        [a][b]hstack[t];[c][d]hstack[u];[t][u]vstack,scale=out_color_matrix=bt709:out_range=tv,format=yuv420p"
        -t 2 -r 25 -c:v libx264 -crf 10 -colorspace bt709 -color_range tv -an colors-709.mp4

    They are converted to RGB by the GPU, with the matrix and the range of the file (a wrong one is off by 20 or more),
    or by the CPU when the GPU can't draw the format (10 bits). On macOS the H.264 ones are decoded by VideoToolbox.
*/
function testVideoColors(name, file) {
    Tests.registerAsync("Video colors (" + name + ")", function(next) {
        var canvas = new Canvas(320, 240);
        var context = canvas.getContext("2d");
        var player = new Video(canvas);
        var checked = false;

        // Pixels are read in device pixels
        var probe = new Canvas(10, 10).getContext("2d");
        probe.fillRect(0, 0, 10, 10);
        var ratio = probe.getImageData(15, 15, 1, 1).data[3] ? 2 : 1;

        function check(x, y, expected) {
            var color = Array.from(context.getImageData(x * ratio, y * ratio, 1, 1).data);
            for (var i = 0; i < 3; i++) {
                Assert(Math.abs(color[i] - expected[i]) <= 6,
                    file + " at " + x + "x" + y + " : expected " + expected + " but got " + color);
            }
        }

        document.canvas.add(canvas);

        player.addEventListener("error", function(ev) {
            Assert(false, "Failed to open " + file + " : " + ev.error);
        });

        player.addEventListener("ready", function() {
            Assert.strictEqual(player.width, 320, "Video width does not match");
            Assert.strictEqual(player.height, 240, "Video height does not match");
            player.play();
        });

        player.addEventListener("frame", function() {
            if (checked) return;
            checked = true;

            check(80, 60, [255, 0, 0]);
            check(240, 60, [0, 255, 0]);
            check(80, 180, [0, 0, 255]);
            check(240, 180, [128, 128, 128]);
            // The borders : the planes of the decoder can be bigger than the picture
            check(2, 2, [255, 0, 0]);
            check(317, 2, [0, 255, 0]);
            check(2, 237, [0, 0, 255]);
            check(317, 237, [128, 128, 128]);

            setTimeout(function() {
                player.close();
                canvas.removeFromParent();
                next();
            }, 0);
        });

        player.open(file);
    }, 5000);
}

testVideoColors("H.264, BT.709", "AV/colors-709.mp4");
testVideoColors("H.264, BT.709 full range", "AV/colors-709-full.mp4");
testVideoColors("H.264 10 bits, BT.709", "AV/colors-709-10bit.mp4");
testVideoColors("VP9, BT.601", "AV/colors-601.webm");
