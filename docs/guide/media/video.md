---
title: Video
---

# Video

The `Video` class plays a video file on a canvas: it decodes with FFmpeg (and VideoToolbox on macOS), keeps the
pictures on the GPU, shows them on the clock of the sound, and gives its sound to the audio graph. This page
covers creating a video, playing and seeking, its events and properties, its sound, how pictures are displayed and
what it costs. In a standard DOM application, `<video>` and `<audio>` are built on `Video` and on the audio graph:
see [the DOM documentation](../dom/overview.md) and use them there instead. For the audio graph itself, see
[audio](audio.md).

- [Playing a video](#playing-a-video)
- [API](#api)
- [Events](#events)
- [Seeking](#seeking)
- [Sound](#sound)
- [How pictures are displayed](#how-pictures-are-displayed)
- [Formats, decoding and colors](#formats-decoding-and-colors)
- [Memory and garbage collection](#memory-and-garbage-collection)
- [What it costs](#what-it-costs)
- [Limits](#limits)
- [Pitfalls](#pitfalls)

## Playing a video

```js
const canvas = new Canvas(640, 360);
canvas.getContext("2d");            // a Video needs a 2D context on its canvas
document.addToRootCanvas(canvas);   // keep a reference: the root doesn't keep its children alive

const video = new Video(canvas);

video.addEventListener("ready", () => {
    console.log(video.width, video.height, video.duration);

    // Its sound, if you want it: wire it to the output
    const sound = video.getAudioNode();
    if (sound) {
        const dsp = Audio.getContext();
        const target = dsp.createNode("target", 2, 0);
        dsp.connect(sound.output[0], target.input[0]);
        dsp.connect(sound.output[1], target.input[1]);
    }

    video.play();
});
video.addEventListener("end", () => console.log("done"));
video.addEventListener("error", (e) => console.log(e.errorCode, e.error));

video.open("media/clip.mp4");
```

Run such a test with `NIDIUM_HIDDEN_WINDOW=1 NIDIUM_MUTE=1`: the window is never shown and nothing reaches the
speakers.

## API

`new Video(canvas)`: `canvas` must be a `Canvas` that already has a 2D context (`getContext("2d")`), otherwise it
throws. The video draws each picture in that context: it fills the canvas with black and draws the picture,
scaled to fit and centered (letterboxed). Anything else drawn on this canvas is overwritten by the next picture;
draw overlays on another canvas above it, or in the `frame` event.

Methods:

| | |
|---|---|
| `open(src)` | a path (relative to the application), or an `ArrayBuffer` holding the whole file (it's detached afterwards). Only files the application may read: a path outside its directory fails with error 1. Not a URL: `http://` isn't supported for video. Asynchronous: wait for `ready` or `error`. Opening another file closes the current one and invalidates its audio node |
| `play()` | plays. Called before `ready`, it plays once opened |
| `pause()` | pauses (the sound too) |
| `stop()` | stops and goes back to the start (seeks to 0) |
| `close()` | closes the file, releases the decoder, the threads and the audio node. `open()` can be called again |
| `getAudioNode()` | the sound of the video as an audio node (see [Sound](#sound)). `null` before `ready` and when the file has no audio stream |
| `nextFrame()` | paused only: shows the next picture |
| `prevFrame()` | paused only: shows the picture before |
| `frameAt(time, keyframe = false)` | paused only: shows the picture at `time` (seconds), or with `keyframe` true the keyframe before it |
| `setSize(width, height)` | the size the picture is drawn at, in units of the canvas, centered. A string (any, for example `"auto"`) for either dimension means "fit the canvas", the default |

Properties (read only, but `position`):

| | |
|---|---|
| `position` | read: the time, in seconds, of the picture on screen (its timestamp in the file). Set: seeks (see [Seeking](#seeking)) |
| `duration` | seconds, with decimals. 0 before `ready` or when the container doesn't tell |
| `width`, `height` | size of the video in pixels; -1 before `ready` |
| `metadata` | the tags of the file and `streams` (an array with the tags of each stream); `undefined` before `ready` |
| `bitrate` | bits per second; 0 before `ready` |
| `shownFrames` | pictures displayed since the `Video` was created, whatever the files opened |
| `droppedFrames` | pictures dropped because they were late. With `shownFrames`, how a test tells that a video plays well |
| `canvas` | the 2D context of the canvas the video draws on (not the canvas object) |

## Events

Listen with `addEventListener(name, fn)` or an `on<name>` property.

| event | when |
|---|---|
| `ready` | the file is opened: `width`, `height`, `duration`, `metadata`, `getAudioNode()` are available |
| `play`, `pause`, `stop` | after the call that asked for it |
| `frame` | a picture was drawn on the canvas. `e.video` is the video. Fired for every picture: keep the listener cheap |
| `seek` | a seek ended (see below) |
| `end` | the last picture was shown. To play again: `position = 0` (or a time), then `play()` |
| `error` | `e.errorCode`, `e.error`. Codes: 1 failed to open (also a path the application may not read), 2 reading failed, 3 no stream information, 5 no video stream, 6 no codec, 7 out of memory, 8 no audio resampler, 9 no video converter, 10 the audio of the video failed, 11 decoding failed, 12 seek failed, 13 internal, 14 input/output error |

## Seeking

```js
video.position = 42.5;                     // asynchronous
video.addEventListener("seek", () => { /* the picture of 42.5 s is shown or about to be */ });
```

- A seek shows the picture that is on screen at the time asked: the file is read from the keyframe before it, and
  the pictures in between are decoded and dropped. A time less than a second after what was already decoded is
  reached by decoding forward. A time after the last picture shows the last one; before the first picture, the
  first one.
- `position` reads the time asked as soon as the seek is asked, then the time of the picture shown.
- A video does **one seek at a time**: setting `position` while one runs is ignored. The `seek` event tells when the
  next can be asked. A slider that is dragged should keep the last value and set it on `seek` (the `<video>`
  element of the DOM does this for you).
- While a seek runs, the sound of the video is paused; it starts again with the first picture if the video plays.
  The other sounds of the graph go on.
- Seeking far from a keyframe decodes every picture from it: 0.6 s for a 4K file at 60 pictures per second with a
  keyframe every 4 s.

## Sound

The sound of a video goes to the audio graph only if you ask for it:

```js
const sound = video.getAudioNode();   // after "ready"
```

It is an audio source node (`AudioNodeSourceVideo`) with 2 outputs and no methods: it follows the video (play,
pause, seek). Wire its outputs to a `target`, through a `gain` node for the volume (a video has no `volume`):

```js
const dsp = Audio.getContext();
const volume = dsp.createNode("gain", 2, 2);
const target = dsp.createNode("target", 2, 0);
for (let i = 0; i < 2; i++) {
    dsp.connect(sound.output[i], volume.input[i]);
    dsp.connect(volume.output[i], target.input[i]);
}
volume.set("gain", 0.8);
```

`getAudioNode()` creates the audio context if there is none (with the defaults). Only the first audio track of
the file is played. Without `getAudioNode()`, or when the node isn't wired to the target, the video is silent and
its pictures follow the time that passes.

The sound of a video never makes the graph wait: if it has nothing ready, the other sounds go on.

## How pictures are displayed

- A video has a decode thread, which keeps up to 16 decoded pictures ahead, and reads packets in advance (64 per
  stream, no more once a stream has 512 packets or 64 MB waiting).
- The main thread shows them with a timer of the loop: the next picture waits until the clock of the video reaches
  its time. Late pictures are dropped only when a later one is already due (`droppedFrames`).
- The clock is what is heard of the sound of the video (the clock of its audio source, latency included) while
  sound reaches the device; otherwise (no audio node, no sound at this place of the file, sound that ended first)
  it is the time that passed. The first picture after `play()` or a seek is shown at once and starts the sound;
  the next ones wait until that sound is heard (about 0.2 s with the speakers of a display). Lip sync follows from
  this.
- Each picture asks for a frame of the window by itself: no script needs to run for a video to play. A paused
  video draws nothing.
- Times are the timestamps of the file: a file whose first picture is at 1.2 s shows it when `position` is 1.2.

## Formats, decoding and colors

- Containers and codecs: MP4/MOV, WebM/Matroska and Ogg, with H.264, HEVC, VP8, VP9 or Theora, and the sounds
  a `source` node plays (see [Audio](audio.md)). They are decoded by FFmpeg 9 itself, without any external
  library (no dav1d, libvpx...): AV1 has no software decoder, and only plays where the hardware decodes it.
  Nothing else is built in: nidium is built with the list of what it plays, to stay small.
- On macOS, what VideoToolbox can decode (H.264 of 8 bits, HEVC of 8 and 10 bits, and more depending on the Mac)
  is decoded by the hardware, and FFmpeg falls back to the CPU by itself for the rest. `NIDIUM_NO_HW_DECODING=1`
  decodes everything with the CPU (on several threads).
- Pictures never leave the GPU: the planes of a hardware frame (an IOSurface) are textures of Metal (or of OpenGL
  in the OpenGL build), and the GPU converts YUV to RGB when the picture is drawn, with the matrix (BT.601, 709,
  2020) and the range (limited or full) of the file. Frames decoded by the CPU are uploaded as planes, without
  conversion by the CPU.
- 10-bit video (HEVC Main 10, most 4K films) is drawn from 16-bit textures. Only what is left (alpha, palettes,
  RGB formats, 4:2:2 from the hardware) is converted to RGBA by the CPU (swscale).
- HDR (PQ: HDR10, and the base layer of Dolby Vision) is converted for a display that isn't HDR, on the GPU: what
  is brighter than the display is brought into its range (BT.2390 curve; white at 203 nits; the peak of the file
  from its metadata, 1000 nits otherwise), BT.2020 becomes BT.709, gamma 2.4. Without this the picture would be
  gray and pale.
- On Linux, everything is decoded by the CPU (no VAAPI yet).

## Memory and garbage collection

- A video that plays, that is being opened, or that seeks (until its `seek` event), is a root: it lives without
  any reference from a script until it is paused, stopped, ended or closed. Then it is collected, with its canvas and its threads, when nothing refers to
  it. The video keeps its canvas alive.
- `close()` releases the decoder and the threads at once; do it when a video is done rather than waiting for the
  collector (24 videos opened and dropped kept 97 threads until the next collections).
- `open(arrayBuffer)` keeps the whole file in memory for as long as it is open.

## What it costs

Numbers measured on an Apple Silicon Mac with VideoToolbox (December 2026):

| video | CPU | memory |
|---|---|---|
| 1080p, 60 pictures per second | 17% of a core | 428 MB |
| 4K, 60 pictures per second | 20% of a core | 549 MB |
| 4K HEVC 10 bits (HDR film), 24 pictures per second | 7% of a core, none dropped | |

- Decoding with the CPU (`NIDIUM_NO_HW_DECODING=1`, codecs VideoToolbox doesn't have, Linux) costs much more.
- A seek decodes from the keyframe before the time asked: files with sparse keyframes seek slowly.
- The `frame` event fires on the main thread for each picture: heavy work there delays the loop and can drop
  pictures.
- Pictures are shown by a millisecond timer, not at each refresh of the display: 24 pictures per second on a 60 or
  120 Hz display aren't evenly spaced (rarely visible).

## Limits

- No video over HTTP: `open()` takes a path or an `ArrayBuffer` (download the file into an `ArrayBuffer` first).
- Only the first audio track; no track selection, no subtitles.
- No playback rate, no loop option (seek back on `end`), no volume on the video (use a gain node).
- HLG HDR isn't converted, BT.2020 video that isn't HDR keeps BT.2020 colors (only the matrix is applied), and
  per-scene HDR metadata (Dolby Vision, HDR10+) is ignored. HDR is always drawn for a display that isn't HDR.
- A file without a video stream fails with error 5: play audio files with a `source` node ([audio](audio.md)).
- A file whose sound starts after its pictures makes the pictures wait for it.

## Pitfalls

- The canvas needs `getContext("2d")` before `new Video(canvas)`.
- A `Video` made before its canvas is laid out draws with the size of the file (a 4K file shows a corner) until the
  canvas gets its size. Give the canvas a size and add it to the document first, or call `setSize()` later.
- Drawing on the canvas of a video is overwritten by the next picture.
- `getAudioNode()` returns `null` before `ready`. Calling `open()` again invalidates the node: get it again on the
  next `ready`. The node has no `position`; read `video.position`.
- No sound unless the audio node is wired to a `target`.
- `position` set during a seek is ignored: wait for `seek`.
- `nextFrame()`, `prevFrame()` and `frameAt()` do nothing while the video plays.
- `video.canvas` is the 2D context, not the canvas.
- Run tests with `NIDIUM_MUTE=1 NIDIUM_HIDDEN_WINDOW=1`, and never autoplay a video with sound in an application
  started for someone without asking.
