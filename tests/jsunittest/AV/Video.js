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

Tests.registerAsync("Video.position back from the end, a while after", function(next) {
    // Once the end was reached and nothing is left to decode
    VideoShows(() => { video.position = 6.99; }, 6.96, () => {
        setTimeout(() => VideoShows(() => { video.position = 5.2; }, 5.2, next), 100);
    });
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

    They are converted to RGB by the GPU, with the matrix and the range of the file (a wrong one is off by 20 or more).
    On macOS H.264 of 8 bits and HEVC are decoded by VideoToolbox, the others by the CPU : the planes of 10 bits it
    gives are drawn as planes of 16 bits.

    The HEVC ones, 10 bits : the same with "format=yuv420p10le" and
        -c:v libx265 -crf 10 -x265-params colorprim=bt709:transfer=bt709:colormatrix=bt709:range=limited -tag:v hvc1

    colors-pq.mp4 is HDR (out_color_matrix=bt2020, colorprim=bt2020:transfer=smpte2084:colormatrix=bt2020nc). Its
    quadrants are 0x794D3C, 0x62794A, 0x6A6A6A and 0xC0C0C0 : the values of PQ, in the colors of BT.2020, of what a
    video that isn't HDR has as (200, 40, 40), (40, 170, 40) and (128, 128, 128) when its white is 203 nits, and a
    white of 1000 nits, the brightest such a file has unless it says otherwise, which becomes the white of the display.
    Drawn without the conversion they are what the file has : (121, 77, 60), (98, 121, 74), (106, 106, 106), (192, 192, 192).
*/
function testVideoColors(name, file, expected) {
    expected = expected || [[255, 0, 0], [0, 255, 0], [0, 0, 255], [128, 128, 128]];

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

            check(80, 60, expected[0]);
            check(240, 60, expected[1]);
            check(80, 180, expected[2]);
            check(240, 180, expected[3]);
            // The borders : the planes of the decoder can be bigger than the picture
            check(2, 2, expected[0]);
            check(317, 2, expected[1]);
            check(2, 237, expected[2]);
            check(317, 237, expected[3]);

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
testVideoColors("HEVC 10 bits, BT.709", "AV/colors-709-10bit-hevc.mp4");
testVideoColors("HEVC 10 bits, HDR", "AV/colors-pq.mp4",
                [[200, 40, 40], [40, 170, 40], [128, 128, 128], [255, 255, 255]]);
testVideoColors("VP9, BT.601", "AV/colors-601.webm");

/*
    A video with its sound, that nobody hears : it goes through a gain of 0. The files, made with :

    ffmpeg -f lavfi -i "testsrc2=s=160x120:r=2:d=4" -f lavfi -i "sine=frequency=440:duration=4"
        -c:v libx264 -preset veryslow -crf 30 -g 4 -c:a aac -b:a 32k -ac 1 -pix_fmt yuv420p slow.mp4
    ffmpeg -f lavfi -i "testsrc2=s=160x120:r=25:d=4" -f lavfi -i "sine=frequency=440:duration=0.5"
        -c:v libx264 -preset veryslow -crf 30 -g 50 -c:a aac -b:a 32k -ac 1 -pix_fmt yuv420p short-sound.mp4
*/
function VideoWithSound(file, onready) {
    var dsp = Audio.getContext();
    var canvas = new Canvas(160, 120);
    var context = canvas.getContext("2d");
    var player = new Video(canvas);
    var mute = dsp.createNode("gain", 2, 2);
    var out = dsp.createNode("target", 2, 0);
    var self = {
        player: player,
        mute: mute,
        close: function() {
            player.close();
            canvas.removeFromParent();
        }
    };

    document.canvas.add(canvas);
    mute.set("gain", 0);

    for (var i = 0; i < 2; i++) {
        dsp.connect(mute.output[i], out.input[i]);
    }

    player.addEventListener("error", function(ev) {
        Assert(false, "Failed to open " + file + " : " + ev.error);
    });

    player.addEventListener("ready", function() {
        var node = player.getAudioNode();

        Assert(node, "The video has no sound");

        for (var i = 0; i < 2; i++) {
            dsp.connect(node.output[i], mute.input[i]);
        }

        onready();
    });

    player.open(file);

    return self;
}

Tests.registerAsync("Video : the sound of a video with few pictures has no gap", function(next) {
    var dsp = Audio.getContext();
    var underruns;

    // 2 pictures per second : its sound was only decoded when one was displayed
    var video = VideoWithSound("AV/slow.mp4", function() {
        underruns = dsp.underruns;
        video.player.play();

        setTimeout(function() {
            Assert.strictEqual(dsp.underruns - underruns, 0, "The device was left without sound");
            Assert(video.player.position >= 0.5 && video.player.position <= 1.5,
                   "After 1.5 s the video is at " + video.player.position);
            Assert(video.player.shownFrames >= 2 && video.player.shownFrames <= 4,
                   video.player.shownFrames + " pictures shown in 1.5 s at 2 per second");

            video.close();
            next();
        }, 1500);
    });
}, 5000);

Tests.registerAsync("Video : the pictures go on when the sound is over", function(next) {
    var dsp = Audio.getContext();
    var underruns;

    // Half a second of sound for 4 seconds of pictures : they were shown at half the pace, and nothing else was heard
    var video = VideoWithSound("AV/short-sound.mp4", function() {
        underruns = dsp.underruns;
        video.player.play();

        setTimeout(function() {
            Assert.strictEqual(dsp.underruns - underruns, 0, "The device was left without sound");
            Assert(video.player.position >= 1.5 && video.player.position <= 2.05,
                   "After 2 s the video is at " + video.player.position);
            Assert.strictEqual(video.player.droppedFrames, 0, "Pictures dropped");

            video.close();
            next();
        }, 2000);
    });
}, 5000);

Tests.registerAsync("Video : the other sounds go on while a paused video seeks", function(next) {
    var dsp = Audio.getContext();
    var song = dsp.createNode("source", 0, 2);

    // The sound of the video was started by the picture of the seek, then had nothing to play : the graph waited for it
    var video = VideoWithSound("AV/video.ogg", function() {
        for (var i = 0; i < 2; i++) {
            dsp.connect(song.output[i], video.mute.input[i]);
        }

        song.addEventListener("ready", function() {
            song.play();

            video.player.addEventListener("seek", function() {
                // The song just started : what is heard of it only moves once the device plays it
                setTimeout(function() {
                    var before = song.position;

                    setTimeout(function() {
                        var moved = song.position - before;

                        Assert(moved > 0.4 && moved < 0.7, "In half a second the other sound moved by " + moved + " s");

                        song.close();
                        video.close();
                        next();
                    }, 500);
                }, 300);
            });

            video.player.position = 3;
        });

        song.open("AV/test.mp3");
    });
}, 5000);

Tests.registerAsync("Video : plays from a place where the file has no sound", function(next) {
    // The sound is over at 0.5 s : the pictures waited for a sound that never came
    var video = VideoWithSound("AV/short-sound.mp4", function() {
        video.player.addEventListener("seek", function() {
            video.player.removeEventListener("seek");
            video.player.play();

            setTimeout(function() {
                Assert(video.player.position >= 3.1 && video.player.position <= 3.55,
                       "Half a second after 3 s the video is at " + video.player.position);
            }, 500);
        });

        video.player.addEventListener("end", function() {
            video.close();
            next();
        });

        video.player.position = 3;
    });
}, 5000);
