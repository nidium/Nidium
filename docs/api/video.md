---
title: Video
description: "Video playing"
group: Audio and video
products: [frontend]
---

# Video

Video playing.

```js
// Video are rendered inside a Canvas,
// so first, you need to create a Canvas
var c = new Canvas(640, 360);

// The Canvas must be initialized with a 2d context
c.getContext("2d");

// And added to the root canvas, so we can see it
document.canvas.add(c);

// Then create the video with a reference to the Canvas
var video = new Video(c);

// Open the video file
video.open("big_buck_bunny_480p_h264.mov");

// And play it !
video.play();
```

```js
var c = new Canvas(640, 360);
c.getContext("2d");
document.canvas.add(c);

var video = new Video(c);
video.open("big_buck_bunny_480p_h264.mov");

video.on("ready", function() {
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

Create a new Video instance.

A video that plays, or that is being opened, lives until it's paused, stopped or closed. Otherwise it's released, with its canvas, once nothing refers to it.

- `canvas`: The canvas parent. This must be a 2d Canvas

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

The bitrate of the Video, in bits per second.

See also: [`position`](#position), [`metadata`](#metadata), [`duration`](#duration)

### canvas

```ts
readonly canvas: CanvasRenderingContext2D
```

The 2D context the video draws on.

### droppedFrames

```ts
readonly droppedFrames: number
```

The number of pictures of the video that were decoded but not displayed while it played, because their time had passed.

The pictures left out by a seek aren't counted.

See also: [`shownFrames`](#shownframes), [`position`](#position)

### duration

```ts
readonly duration: number
```

The duration of the Video in seconds (not a whole number).

See also: [`position`](#position), [`metadata`](#metadata), [`bitrate`](#bitrate)

### height

```ts
readonly height: number
```

The height of the video in pixels, -1 before `ready`.

See also: [`Canvas`](canvas.md), [`Image`](image.md), [`width`](#width), [`position`](#position), [`duration`](#duration)

### metadata

```ts
readonly metadata: Record<string, any> | undefined
```

The tags of the file.

```js
var src = new Video(c);
src.open("test.ogg");
        for (var k in src.metadata) {
    console.log("Metadata : " + k + "=" + src.metadata[k]);
}
```

See also: [`position`](#position), [`duration`](#duration), [`bitrate`](#bitrate)

### position

```ts
position: number
```

The current position in the Video in seconds.
 Can also be used to set the position to a certain time.

```js
var src = new Video(c);
src.open("test.ogg");
        console.log(src.position); // display the current position in the source
src.position += 5; // seek 5 seconds forwards
```

See also: [`duration`](#duration), [`metadata`](#metadata), [`bitrate`](#bitrate)

### shownFrames

```ts
readonly shownFrames: number
```

The number of pictures of the video that were displayed since it was created.

With `Video.droppedFrames` it tells how well a video plays: a video of 60 pictures per second that plays for 10 seconds shows 600 of them, or drops the ones it doesn't.

See also: [`droppedFrames`](#droppedframes), [`position`](#position)

### width

```ts
readonly width: number
```

The width of the video in pixels, -1 before `ready`.

See also: [`Canvas`](canvas.md), [`Image`](image.md), [`height`](#height), [`position`](#position), [`duration`](#duration)

## Methods

### close()

```ts
close(): void
```

Closes the file and releases what it uses. `open()` can be called again.

See also: [`open()`](#open), [`play`](#play), [`pause`](#pause), [`stop()`](#stop), [`position`](#position)

### frameAt()

```ts
frameAt(time: number, keyframe?: boolean): void
```

Shows the picture at a time of a video that is paused.

- `time`: The time in seconds
- `keyframe`: Shows the keyframe before this time, which is faster. Default: `false`

See also: [`nextFrame()`](#nextframe), [`prevFrame()`](#prevframe), [`position`](#position)

### getAudioNode()

```ts
getAudioNode(): AudioNode | null
```

Get the audio node associated to the video.

This method will return `null` if it's called before the `ready` event of the video.

See also: [`Audio`](audio.md)

### nextFrame()

```ts
nextFrame(): void
```

Shows the next picture of a video that is paused.

See also: [`prevFrame()`](#prevframe), [`frameAt()`](#frameat), [`position`](#position)

### open()

```ts
open(src: string | ArrayBuffer): void
```

Opens a file. The `ready` event tells when its size, its duration and its sound are known, or the `error` one that it can't be played.

Opening another file closes the one there was.

- `src`: A path in the directory of the application (not a URL), or the bytes of a file

See also: [`play`](#play), [`pause`](#pause), [`stop()`](#stop), [`close()`](#close), [`position`](#position)

### pause()

```ts
pause(): void
```

Pauses the video and its sound.

See also: [`open()`](#open), [`play`](#play), [`stop()`](#stop), [`close()`](#close), [`position`](#position)

### play()

```ts
play(): void
```

Plays the video. Called before `ready`, it plays once it's opened.

See also: [`open()`](#open), [`pause`](#pause), [`stop()`](#stop), [`close()`](#close), [`position`](#position)

### prevFrame()

```ts
prevFrame(): void
```

Shows the previous picture of a video that is paused.

See also: [`nextFrame()`](#nextframe), [`frameAt()`](#frameat), [`position`](#position)

### setSize()

```ts
setSize(width: number | "auto", height: number | "auto"): void
```

The size the pictures are drawn at, in the middle of the canvas. By default they fit it.

- `width`: The width, or `"auto"` to fit the canvas
- `height`: The height, or `"auto"` to fit the canvas

See also: [`width`](#width), [`height`](#height)

### stop()

```ts
stop(): void
```

Stops the video and goes back to its start.

See also: [`open()`](#open), [`play`](#play), [`pause`](#pause), [`close()`](#close), [`position`](#position)

## Events

### buffering

```ts
addEventListener("buffering", (event: {
  /** The size of the file in bytes */
  filesize: number
  /** The start position of the buffered data */
  startByte: number
  /** The number of bytes buffered */
  bufferedBytes: number
}) => void)
```

Event fired when the source is buffering data.

```js
var dsp = Audio.getContext();
var node = dsp.createNode("source", 0, 2);
node.open("test.wav");
node.addEventListener("buffering", function(ev) {
    console.log("Buffering : " + ev.bufferedByes + "/" + ev.filesize + " starting at " + ev.startByte);
});
```

See also: [`pause`](#pause), [`play`](#play), [`stop()`](#stop), [`error`](#error), [`ready`](#ready)

### end

```ts
addEventListener("end", () => void)
```

Event fired when the source reached the end of the file.

See also: [`pause`](#pause), [`play`](#play), [`stop()`](#stop), [`error`](#error), [`buffering`](#buffering)

### error

```ts
addEventListener("error", (event: {
  /** The error code */
  code: number
  /** Description of the errorcode */
  error: string
}) => void)
```

Event fired when the source fails to be opened or if a read error happens while playing the media file.

```js
var dsp = Audio.getContext();
var node = dsp.createNode("source", 0, 2);
node.open("invalid_file.wav");
node.addEventListener("error", function(ev) {
    console.log("Error : " + ev.error + ". Code=" + ev.code);
});
```

See also: [`pause`](#pause), [`play`](#play), [`stop()`](#stop), [`buffering`](#buffering), [`ready`](#ready)

### frame

```ts
addEventListener("frame", (video: Video) => void)
```

Event fired when a new video frame is drawn.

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

Event fired when the source is put on pause.

See also: [`play`](#play), [`stop()`](#stop), [`error`](#error), [`buffering`](#buffering), [`ready`](#ready)

### play

```ts
addEventListener("play", () => void)
```

Event fired when the source is put on play.

See also: [`pause`](#pause), [`stop()`](#stop), [`error`](#error), [`buffering`](#buffering), [`ready`](#ready)

### ready

```ts
addEventListener("ready", () => void)
```

Event fired when the source is opened and ready to be played.

```js
var dsp = Audio.getContext();
var node = dsp.createNode("source", 0, 2);
node.open("test.wav");
node.addEventListener("ready", function() {
    console.log("Source is ready to be played");
});
```

See also: [`pause`](#pause), [`play`](#play), [`stop()`](#stop), [`error`](#error), [`buffering`](#buffering)

### seek

```ts
addEventListener("seek", () => void)
```

Event fired when a seek ended. A video does one at a time: `position` set meanwhile is ignored.

See also: [`position`](#position)
