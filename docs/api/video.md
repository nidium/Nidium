---
title: Video
description: "Plays a video in a canvas"
group: Audio and video
---

# Video

Plays a video in a canvas.

```js
// Videos are drawn in a Canvas,
// so create one first
var c = new Canvas(640, 360);

// The Canvas needs a 2d context
c.getContext("2d");

// Add it to the root canvas, to see it
document.canvas.add(c);

// Then create the video with a reference to the Canvas
var video = new Video(c);

// Open the video file
video.open("big_buck_bunny_480p_h264.mov");

// And play it
video.play();
```

```js
var c = new Canvas(640, 360);
c.getContext("2d");
document.canvas.add(c);

var video = new Video(c);
video.open("big_buck_bunny_480p_h264.mov");

video.addEventListener("ready", function() {
    var dsp = Audio.getContext();

    var source = video.getAudioNode();
    if (!source) {
        console.log("Video does not have an audio channel");
        return;
    }

    var target = dsp.createNode("target", 2, 0);

    dsp.connect(source.output[0], target.input[0]);
    dsp.connect(source.output[1], target.input[1]);
});

video.play();
```

## Constructor

### new Video()

```ts
new Video(canvas: Canvas)
```

Creates a video.

A video that is playing or being opened stays alive until it's paused, stopped or closed. Otherwise it's released, along with its canvas, once nothing references it.

- `canvas`: The canvas to draw in, which must have a 2d context

```js
var c = new Canvas(720, 400);
var ctx = c.getContext("2d");
document.canvas.add(c);

var video = new Video(c);
video.open("test.ogg");
video.play();

video.addEventListener("ready", function() {
    var audioNode = video.getAudioNode();
    if (!audioNode) return;

    var dsp = Audio.getContext();
    var target = dsp.createNode("target", 2, 0);

    dsp.connect(audioNode.output[0], target.input[0]);
    dsp.connect(audioNode.output[1], target.input[1]);
});
```

See also: [`Image`](image.md), [`Audio`](audio.md)

## Properties

### bitrate

```ts
readonly bitrate: number
```

The bitrate of the video, in bits per second.

### canvas

```ts
readonly canvas: CanvasRenderingContext2D
```

The 2D context the video draws on.

### droppedFrames

```ts
readonly droppedFrames: number
```

The number of frames that were decoded but not displayed during playback, because their time had passed.

Frames skipped by a seek aren't counted.

### duration

```ts
readonly duration: number
```

The duration of the video in seconds, with decimals.

### height

```ts
readonly height: number
```

The height of the video in pixels, -1 before `ready`.

See also: [`Canvas`](canvas.md), [`Image`](image.md)

### metadata

```ts
readonly metadata: Record<string, any> | undefined
```

The metadata tags of the file.

```js
var src = new Video(c);
src.addEventListener("ready", () => {
    for (const k in src.metadata) {
        console.log("Metadata: " + k + "=" + src.metadata[k]);
    }
});
src.open("test.ogg");
```

### position

```ts
position: number
```

The playback position, in seconds. Set it to seek.

```js
var src = new Video(c);
src.addEventListener("ready", () => {
    src.position += 5; // seek 5 seconds forwards
});
src.open("test.ogg");
```

### shownFrames

```ts
readonly shownFrames: number
```

The number of frames displayed since the video was created.

Compare it with `Video.droppedFrames` to see how smoothly a video plays. Out of 10 seconds at 60 frames per second, each of the 600 frames is either shown or dropped.

### width

```ts
readonly width: number
```

The width of the video in pixels, -1 before `ready`.

See also: [`Canvas`](canvas.md), [`Image`](image.md)

## Methods

### close()

```ts
close(): void
```

Closes the file and releases its resources. You can call `open()` again.

### frameAt()

```ts
frameAt(time: number, keyframe?: boolean): void
```

Shows the frame at a given time, in a paused video.

- `time`: The time in seconds
- `keyframe`: Shows the keyframe before this time, which is faster. Default: `false`

### getAudioNode()

```ts
getAudioNode(): AudioNode | null
```

Returns the audio node of the video, or `null` before the `ready` event.

See also: [`Audio`](audio.md)

### nextFrame()

```ts
nextFrame(): void
```

Shows the next frame of a paused video.

### open()

```ts
open(src: string | ArrayBuffer): void
```

Opens a file. The `ready` event is fired once its size, duration and sound are known, or the `error` event if it can't be played.

Opening another file closes the previous one.

- `src`: A path in the application's directory (not a URL), or the contents of a file

### pause()

```ts
pause(): void
```

Pauses the video and its sound.

### play()

```ts
play(): void
```

Plays the video. If you call it before `ready`, playback starts once the video is opened.

### prevFrame()

```ts
prevFrame(): void
```

Shows the previous frame of a paused video.

### setSize()

```ts
setSize(width: number | "auto", height: number | "auto"): void
```

Sets the size of the frames, which are drawn in the middle of the canvas. By default they fit the canvas.

- `width`: The width, or `"auto"` to fit the canvas
- `height`: The height, or `"auto"` to fit the canvas

### stop()

```ts
stop(): void
```

Stops the video and goes back to its start.

## Events


### end

```ts
addEventListener("end", () => void)
```

Fired when playback reaches the end of the file.

### error

```ts
addEventListener("error", (event: {
  /** The error code */
  errorCode: number
  /** Description of the error */
  error: string
}) => void)
```

Fired when the file can't be opened, or can't be read during playback.

```js
var video = new Video(c);
video.open("invalid_file.mp4");
video.addEventListener("error", function(ev) {
    console.log("Error : " + ev.error + ". Code=" + ev.errorCode);
});
```

### frame

```ts
addEventListener("frame", (event: { video: Video }) => void)
```

Fired when a new frame is drawn.

```js
var c = new Canvas(720, 400);
var ctx = c.getContext("2d");
document.canvas.add(c);

var video = new Video(c);
video.open("test.ogg");
video.play();

video.addEventListener("frame", function() {
    console.log("drawing frame");
});
```

### pause

```ts
addEventListener("pause", () => void)
```

Fired when the video is paused.

### play

```ts
addEventListener("play", () => void)
```

Fired when the video starts playing.

### ready

```ts
addEventListener("ready", () => void)
```

Fired when the video is opened and ready to play.

```js
var video = new Video(c);
video.open("test.mp4");
video.addEventListener("ready", function() {
    console.log("The video is ready to be played");
});
```

### stop

```ts
addEventListener("stop", () => void)
```

Fired after `stop()`.

### seek

```ts
addEventListener("seek", () => void)
```

Fired when a seek ends. A video does one seek at a time: setting `position` during a seek is ignored.
