---
title: Video
---

# Video

The `Video` class plays a video file on a canvas: it decodes with FFmpeg (and VideoToolbox on macOS, Direct3D 11 on Windows), keeps the
frames on the GPU, synchronizes them with the sound, and sends its sound to the audio graph. This page covers
creating a video, playing and seeking, its events and properties, its sound, how frames are displayed and
performance costs. In a standard DOM application, `<video>` and `<audio>` are built on `Video` and on the audio
graph: see [the DOM documentation](../dom/overview.md) and use them there instead. For the audio graph itself, see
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
throws. The video draws in that context: for each frame, it fills the canvas with black and draws the frame, scaled
to fit and centered (letterboxed). Anything else drawn on this canvas is overwritten by the next frame; draw
overlays on another canvas above it, or in the `frame` event.

Methods:

| | |
|---|---|
| `open(src)` | a path (relative to the application), or an `ArrayBuffer` holding the whole file (it's detached afterwards). Only files the application may read: a path outside its directory fails with error 1. URLs don't work: `http://` isn't supported for video. Asynchronous: wait for `ready` or `error`. Opening another file closes the current one and invalidates its audio node |
| `play()` | plays. Called before `ready`, it plays once opened |
| `pause()` | pauses (the sound too) |
| `stop()` | stops and goes back to the start (seeks to 0) |
| `close()` | closes the file, releases the decoder, the threads and the audio node. `open()` can be called again |
| `getAudioNode()` | returns the sound of the video as an audio node (see [Sound](#sound)). `null` before `ready` and when the file has no audio stream |
| `nextFrame()` | paused only: shows the next frame |
| `prevFrame()` | paused only: shows the previous frame |
| `frameAt(time, keyframe = false)` | paused only: shows the frame at `time` (seconds), or with `keyframe` true the keyframe before it |
| `setSize(width, height)` | sets the size of the drawn frame, in canvas units, centered. A string (any, for example `"auto"`) for either dimension means "fit the canvas", the default |

Properties (read only, except `position`):

| | |
|---|---|
| `position` | read: the time, in seconds, of the frame on screen (its timestamp in the file). Set: seeks (see [Seeking](#seeking)) |
| `duration` | seconds, with decimals. 0 before `ready` or when the container has no duration |
| `width`, `height` | size of the video in pixels; -1 before `ready` |
| `metadata` | the file's tags and `streams` (an array with the tags of each stream); `undefined` before `ready` |
| `bitrate` | bits per second; 0 before `ready` |
| `shownFrames` | frames displayed since the `Video` was created, across all the files opened |
| `droppedFrames` | frames dropped because they were late. Use it with `shownFrames` to test that a video plays well |
| `canvas` | the 2D context of the canvas the video draws on (not the canvas object) |

## Events

Listen with `addEventListener(name, fn)` or an `on<name>` property.

| event | when |
|---|---|
| `ready` | the file is opened: `width`, `height`, `duration`, `metadata`, `getAudioNode()` are available |
| `play`, `pause`, `stop` | after the call that asked for it |
| `frame` | a frame was drawn on the canvas. `e.video` is the video. Fired for every frame: keep the listener cheap |
| `seek` | a seek ended (see below) |
| `end` | the last frame was shown. To play again: `position = 0` (or a time), then `play()` |
| `error` | `e.errorCode`, `e.error`. Codes: 1 failed to open (also a path the application may not read), 2 reading failed, 3 no stream information, 5 no video stream, 6 no codec, 7 out of memory, 8 no audio resampler, 9 no video converter, 10 the audio of the video failed, 11 decoding failed, 12 seek failed, 13 internal, 14 input/output error |

## Seeking

```js
video.position = 42.5;                     // asynchronous
video.addEventListener("seek", () => { /* the picture of 42.5 s is shown or about to be */ });
```

- A seek shows the frame for the time you asked for: the file is read from the keyframe before it, and the frames
  in between are decoded and dropped. A time less than a second after the last decoded frame is reached by decoding
  forward. A time after the last frame shows the last frame; a time before the first frame shows the first.
- As soon as you set it, `position` reads the time you asked for, then the time of the frame shown.
- A video does **one seek at a time**: setting `position` while a seek is running is ignored. Wait for the `seek`
  event before you seek again. For a slider, keep the last value while it's dragged and set it on `seek` (the DOM's
  `<video>` element does this for you).
- During a seek, the sound of the video is paused; it starts again with the first frame if the video plays. The
  other sounds of the graph go on.
- Seeking far from a keyframe decodes every frame from it: 0.6 s for a 4K file at 60 frames per second with a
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

`getAudioNode()` creates the audio context if there is none (with the defaults). Only the first audio track of the
file is played. Without `getAudioNode()`, or when the node isn't wired to the target, the video is silent and its
frames follow real time.

The sound of a video never makes the graph wait: if it has nothing ready, the other sounds go on.

## How pictures are displayed

- A video has a decode thread, which keeps up to 16 decoded frames ahead, and reads packets in advance (64 per
  stream, no more once a stream has 512 packets or 64 MB waiting).
- The main thread shows them with a timer of the loop: the next frame waits until the video's clock reaches its
  time. Late frames are dropped only when a later one is already due (`droppedFrames`).
- While the video has sound playing, its clock follows the sound you hear, latency included. Otherwise (no audio
  node, no sound at this point, sound that ended first), it follows real time. The first frame after `play()` or a
  seek is shown at once and starts the sound; the next ones wait until you can hear that sound (about 0.2 s with
  the speakers of a display). This keeps speech and lips in sync.
- Each new video frame makes the window redraw by itself: no script needs to run for a video to play. A paused
  video draws nothing.
- Times are the timestamps of the file: a file whose first frame is at 1.2 s shows it when `position` is 1.2.

## Formats, decoding and colors

- Containers and codecs: MP4/MOV, WebM/Matroska and Ogg, with H.264, HEVC, VP8, VP9 or Theora, and the audio
  formats a `source` node plays (see [Audio](audio.md)). They are decoded by FFmpeg 9 itself, without any external
  library (no dav1d, libvpx...): AV1 has no software decoder, and only plays where the hardware decodes it. To stay
  small, nidium is built without support for any other format.
- On macOS, the hardware decodes the formats VideoToolbox supports (H.264 of 8 bits, HEVC of 8 and 10 bits, and
  more depending on the Mac), and FFmpeg falls back to the CPU by itself for the rest. `NIDIUM_NO_HW_DECODING=1`
  decodes everything with the CPU (on several threads).
- On macOS, frames never leave the GPU: the planes of a hardware frame (an IOSurface) are Metal textures (or OpenGL textures
  in the OpenGL build), and the GPU converts YUV to RGB when the frame is drawn, with the matrix (BT.601, 709,
  2020) and the range (limited or full) of the file. Frames decoded by the CPU are uploaded as planes, without
  conversion by the CPU.
- 10-bit video (HEVC Main 10, most 4K films) is drawn from 16-bit textures. Only the remaining formats (alpha,
  palettes, RGB formats, 4:2:2 from the hardware) are converted to RGBA by the CPU (swscale).
- On a display that isn't HDR, HDR video (PQ: HDR10, and the base layer of Dolby Vision) is tone-mapped on the GPU
  (BT.2390 curve; white at 203 nits; the peak of the file from its metadata, 1000 nits otherwise), BT.2020 becomes
  BT.709, gamma 2.4. Without this the video would look gray and pale.
- On Windows, Direct3D 11 decodes H.264, HEVC, VP9 and AV1 when the GPU can, and the frames stay on the GPU. FFmpeg falls back to
  the CPU for the rest.
- On Linux, everything is decoded by the CPU (no VAAPI yet).

## Memory and garbage collection

- A video is a root while it plays, opens a file or seeks (until its `seek` event): it stays alive without any
  reference from a script until it is paused, stopped, ended or closed. Then it is collected, with its canvas and
  its threads, when nothing refers to it. The video keeps its canvas alive.
- `close()` releases the decoder and the threads at once. Call it when you are done with a video rather than
  waiting for the collector (24 videos opened and dropped kept 97 threads until the next collections).
- `open(arrayBuffer)` keeps the whole file in memory for as long as it is open.

## What it costs

These numbers were measured on an Apple Silicon Mac with VideoToolbox (December 2026):

| video | CPU | memory |
|---|---|---|
| 1080p, 60 frames per second | 10% of a core | 415 MB |
| 4K, 60 frames per second | 12% of a core | 632 MB |
| 4K HEVC 10 bits (HDR film), 24 frames per second | 7% of a core, none dropped | |

- Decoding with the CPU (`NIDIUM_NO_HW_DECODING=1`, codecs the hardware doesn't have, Linux) costs much more.
- A seek decodes from the keyframe before the time you asked for, so files with sparse keyframes seek slowly.
- The `frame` event fires on the main thread for each frame: heavy work there delays the loop and can drop frames.
- Frames are shown by a millisecond timer, not at each display refresh: 24 frames per second on a 60 or 120 Hz
  display aren't evenly spaced (rarely visible).

## Limits

- No video over HTTP: `open()` takes a path or an `ArrayBuffer` (download the file into an `ArrayBuffer` first).
- Only the first audio track; no track selection, no subtitles.
- No playback rate, no loop option (seek back on `end`), no volume on the video (use a gain node).
- HLG HDR isn't converted, BT.2020 video that isn't HDR keeps BT.2020 colors (only the matrix is applied), and
  per-scene HDR metadata (Dolby Vision, HDR10+) is ignored. HDR is always drawn for a display that isn't HDR.
- A file without a video stream fails with error 5: play audio files with a `source` node ([audio](audio.md)).
- If a file's sound starts after its first frame, the frames wait for it.

## Pitfalls

- The canvas needs `getContext("2d")` before `new Video(canvas)`.
- A `Video` made before its canvas is laid out draws at the file's own size (a 4K file shows a corner) until the
  canvas gets its size. Set the canvas size and add it to the document first, or call `setSize()` later.
- Anything you draw on a video's canvas is overwritten by the next frame.
- `getAudioNode()` returns `null` before `ready`. Calling `open()` again invalidates the node: get it again on the
  next `ready`. The node has no `position`; read `video.position`.
- There is no sound unless the audio node is wired to a `target`.
- `position` set during a seek is ignored: wait for `seek`.
- `nextFrame()`, `prevFrame()` and `frameAt()` do nothing while the video plays.
- `video.canvas` is the 2D context, not the canvas.
- Run tests with `NIDIUM_MUTE=1 NIDIUM_HIDDEN_WINDOW=1`, and never autoplay a video with sound in an application
  started for someone without asking.
