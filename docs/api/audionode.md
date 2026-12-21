---
title: AudioNode
description: "AudioNode class"
group: Audio and video
---

# AudioNode

AudioNode class.

An `AudioNode` can be a source, a processor or a target.

* A source delivers a stream, which can be decoded and played (MP3, AAC, Ogg, FLAC, WAV...).
* A processor can change the stream of data (gain, reverb, delay, ...).
* A target is the audio system output (speakers).

```js
var dsp = Audio.getContext();
var source  = dsp.createNode("source", 0, 2);   // Source node
var delay   = dsp.createNode("delay", 2, 2);    // Processor node
var custom  = dsp.createNode("custom", 2, 2);   // Processor node
var target  = dsp.createNode("target", 2, 0);   // Target node

// Most processor and custom node allows you to set individual values for a node
delay.set("delay", 500);
delay.set("wet", 0.5);

// You can also pass an object with key/pair to set
delay.set({
    delay: 500,
    wet: 0.5
});

// Custom nodes also support the set()
// Any type of JS variables can be passed
custom.set("data", {
    name: "Hello world",
    anArray: [13, 37],
    theAnswer: 42
});

// Variables are copied to the audio context, not shared
var foo = 15;
custom.set("foo", foo);
// Changing local variable does not affect the value of "foo" in the audio context.
foo = 0;

// A setter is also called everytime a value is set
custom.assignSetter(function(key, value) {
    switch (key) {
        case "foo":
            console.log("foo variable set to ", value);
            break;
    }
});

// Values passed with set() are read with this.get()
custom.assignProcessor(function(frame, scope) {
    this.get("foo"); // 15
    this.get("data").theAnswer; // 42
    this.get("data").name; // Hello world
});
```

## Properties

### bitrate

```ts
readonly bitrate: number
```

The bitrate of the AudioNode, in bits per second.
>This property is only available on `source` node.

### duration

```ts
readonly duration: number
```

The duration of the AudioNode in seconds (not a whole number).
>This property is only available on `source` node.

### input

```ts
readonly input: AudioNodeLink[]
```

AudioNode Input array.

See also: [`Audio`](audio.md), [`AudioNodeLink`](audionodelink.md)

### metadata

```ts
readonly metadata: Record<string, any>
```

The tags of the file.

```js
var dsp = Audio.getContext();
var src = dsp.createNode("source", 0, 2);
src.onready = () => {
    for (const k in src.metadata) {
        console.log("Metadata: " + k + "=" + src.metadata[k]);
    }
};
src.open("path/to/file.mp3");
```

### output

```ts
readonly output: AudioNodeLink[]
```

AudioNode Output array.

See also: [`Audio`](audio.md), [`AudioNodeLink`](audionodelink.md)

### position

```ts
position: number
```

The current position in the AudioNode in seconds.
 Can also be used to set the position to a certain time.
>This property is only available on `source` node.

```js
var dsp = Audio.getContext();
var src = dsp.createNode("source", 0, 2);
src.onready = () => {
    src.position += 5; // seek 5 seconds forwards
};
src.open("path/to/file.mp3");
```

## Methods

### assignInit()

```ts
assignInit(callback: (scope: object) => void): void
```

Assign a function to a `custom-source` or `custom` node called when the node is initialized.

> * Nodes are initialized when they are starting to process data.
> * The thread of the audio has `nativeModule()`: what a [native module](../guide/native/native-modules.md) linked into the application exports (a decoder that gives what is played).

- `callback`: Function to execute when the node is initialized
  - `scope`: Global Object of the Audio thread

### assignProcessor()

```ts
assignProcessor(processor: (frame: {
  /** The size of each audio frame in samples per buffer */
  size: number
  /**
   * An array of `Float32Array` with the audio data. Each entry of the array represent a
   * channel of the node
   */
  data: Float32Array[]
}, scope: object) => void): void
```

Assign to the node a function to be called when the node needs to process audio data.

`frame` and its arrays are the same objects from one call to the next (nothing is allocated for a block): copy what you keep after the call. An array of `data` replaced by the processor is the node's again at the next call.

This can be used to fill the audio buffers of the node to generate sound. This callback runs in another thread than the main nidium UI. If you need to pass Variables you must explicitly set them with `AudioNode.set`.

- `processor`: Callback function for generating sound
  - `frame`: An object with audio buffers
  - `scope`: Global Object of the Audio thread

```js
var dsp = Audio.getContext();
var source = dsp.createNode("custom-source", 0, 2);
var target = dsp.createNode("target", 2, 0);

dsp.connect(source.output[0], target.input[0]);
dsp.connect(source.output[1], target.input[1]);
source.assignProcessor(function(frames, scope) {
    for (var i = 0; i < frames.data.length; i++) {
        for (var j = 0; j < frames.size; j++) {
            var t = j/frames.size;
            frames.data[i][j] = Math.sin(Math.PI * t);
        }
    }
});

source.play();
```

```js
//**Sharing data from/to the audio context and the main thread**
var dsp = Audio.getContext();
var source = dsp.createNode("custom-source", 0, 2);
var target = dsp.createNode("target", 2, 0);

dsp.connect(source.output[0], target.input[0]);
dsp.connect(source.output[1], target.input[1]);

source.assignInit(function(scope) {
    this.coef = 1;
});

source.assignProcessor(function(frames, scope) {
    this.send("processing");
    for (var i = 0; i < frames.data.length; i++) {
        for (var j = 0; j < frames.size; j++) {
            var t = j/frames.size;
            frames.data[i][j] = Math.sin(Math.PI * t * this.coef);
        }
    }
});

source.assignSetter(function(key, value) {
    this[key] = value;
    console.log("Setting " + key + " to " + value);
});

source.addEventListener("message", function(ev) {
    console.log("received message", ev.data);
});

setTimeout(function() {
    source.set("coef", 5);
}, 1500);

source.play();
```

### assignSeek()

```ts
assignSeek(callback: (position: number, scope: object) => void): void
```

Assign to the node a function to be called when the `AudioNode.position` is changed on a `custom-source` node.

- `callback`: Function to execute when the node position is changed
  - `position`: The new position in seconds.
  - `scope`: Global Object of the Audio thread

### assignSetter()

```ts
assignSetter(callback: (key: string, value: any, scope: object) => void): void
```

Assign a function to the node called when a variable has been set on the node with `AudioNode.set`.
This is useful if you need to do some extra processing on the variable being set.

- `callback`: Function to execute when a variable is set on the `AudioNode`
  - `key`: The key name
  - `value`: The value that has been set
  - `scope`: Global Object of the Audio thread

```js
var dsp = Audio.getContext();
var custom = dsp.createNode("custom", 2, 2);

custom.assignSetter(function(key, value) {
    switch (key) {
        case "foo":
        console.log("foo variable set to ", value);
        break;
    }
});

var foo = 15;
custom.set("foo", foo);

// Changing local variable does not affect the value of "foo" in the audio context.
foo = 0;
```

See also: [`Audio`](audio.md)

### close()

```ts
close(): void
```

Close a stream.
This method will free all associated resource with the node. You'll have to call `AudioNode.open` if you want to play a new file
>This method is only available on source node.

See also: [`Audio`](audio.md)

### getSamples()

```ts
getSamples(out: Float32Array, channel?: number): boolean
```

Fill `out` with the last samples of an `analyser` node that are heard now: the latency of the output is
already counted, what the graph made in advance isn't given yet. For what draws the sound (a scope, a
visualizer) at each frame.

- `out`: Where the samples go, the last one at the end (16384 of them at most)
- `channel`: An input of the node; the mean of the inputs when left out
- Returns: `false` when they are all silence

```js
const analyser = dsp.createNode("analyser", 2, 2);   // between the source and the target
const left = new Float32Array(1024);

requestAnimationFrame(function draw() {
    if (analyser.getSamples(left, 0)) {
        // draw them
    }
    requestAnimationFrame(draw);
});
```

### getSpectrum()

```ts
getSpectrum(out: Float32Array, options?: { channel?: number, window?: "hann" | "none" }): boolean
```

Fill `out` with the spectrum of an `analyser` node: the magnitudes of the `out.length` first bins of the
Fourier transform of the last `2 × out.length` samples heard. Bin `i` is the frequency `i × sampleRate /
(2 × out.length)`. The magnitudes aren't scaled: a sine of amplitude 1 on a bin gives `out.length`, half
as much with the window of Hann (its peak spreads over the bins around).

- `out`: Where the magnitudes go: a power of two of them, 8192 at most
- `options.channel`: An input of the node; the mean of the inputs when left out
- `options.window`: `"hann"` (the default) or `"none"`
- Returns: `false` when the samples are all silence

```js
const bins = new Float32Array(512);    // 1024 samples, from 0 to 24 kHz at 48 kHz

analyser.getSpectrum(bins);
```

### get()

```ts
get(key: string): any
```

Get a value of a custom node, from the functions of the node on the audio thread (`this.get()`).
> Variables passed to custom nodes are *copied* to the audio context (thread).

- `key`: Key to find the value for
- Returns: the value belonging to 'key'

See also: [`Audio`](audio.md)

### open()

```ts
open(src: string | ArrayBuffer): void
```

Opens an audio file. You can use any stream supported by Nidium.

Supported audio formats: MP3, AAC (alone or in MP4/M4A), Vorbis and Opus (in Ogg or WebM), FLAC, ALAC, AC-3, WAV and AIFF.
>This method is only available on source node.

- `src`: The file or stream to open. An `ArrayBuffer` holds the whole file, and is detached

See also: [`Audio`](audio.md)

### pause()

```ts
pause(): void
```

Pauses playback.
>Only on `source` and `custom-source` nodes.

See also: [`Audio`](audio.md)

### play()

```ts
play(): void
```

Starts playback.
>Only on `source` and `custom-source` nodes.

See also: [`Audio`](audio.md)

### send()

```ts
send(data: any): void
```

Send a message to the main thread, from the functions of a `custom-source` or a `custom` node on the audio thread (`this.send()`).

The values are copied and can be accessed with the `message` event.

- `data`: What to send

See also: [`Audio`](audio.md)

### set()

```ts
set(key: string, value: any): void
set(values: Record<string, any>): void
```

Set a value on an `AudioNode` from the main thread.

For native processor node an error will be thrown if the name of the property is unknown.
If the value has been set correctly, the function that was defined with `assignSetter` will be called.
Variables passed to custom nodes are *copied* to the audio context. Audio context runs in a different thread.
On the audio thread, read them with `this.get(key)`.

- `value`: Value belonging to Key

```js
var dsp = Audio.getContext();
var delay = dsp.createNode("delay", 2, 2);
var custom = dsp.createNode("custom", 2, 2);

// Set individual values for a node
delay.set("delay", 500);
delay.set("wet", 0.5);

// You can also pass an object with key/pair to set
delay.set({
    delay: 500,
    wet: 0.5
});

// Custom nodes also support the set()
// Any type of JS variables can be passed
custom.set("data", {
    name: "Hello world",
    anArray: [13, 37],
    theAnswer: 42
});

// Variables are copied to the audio context, not shared
var foo = 15;
custom.set("foo", foo);
// Changing local variable does not affect the value of "foo" in the audio context.
foo = 0;

// A setter is also called everytime a value is set
custom.assignSetter(function(key, value) {
    switch (key) {
        case "foo":
            console.log("foo variable set to ", value);
            break;
    }
});
custom.assignProcessor(function(frame, scope) {
    // Values passed with set() are read with this.get()
    this.get("foo"); // 15
    this.get("data").theAnswer; // 42
    this.get("data").name; // Hello world
});
```

See also: [`Audio`](audio.md)

### stop()

```ts
stop(): void
```

Stops playback.
>Only on `source` and `custom-source` nodes.

See also: [`Audio`](audio.md)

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
    console.log("Buffering : " + ev.bufferedBytes + "/" + ev.filesize + " starting at " + ev.startByte);
});
```

### end

```ts
addEventListener("end", () => void)
```

Event fired when the source reached the end of the file.

### error

```ts
addEventListener("error", (event: {
  /** The error code */
  errorCode: number
  /** Description of the error */
  error: string
}) => void)
```

Event fired when the source fails to be opened or if a read error happens while playing the media file.

```js
var dsp = Audio.getContext();
var node = dsp.createNode("source", 0, 2);
node.open("invalid_file.wav");
node.addEventListener("error", function(ev) {
    console.log("Error : " + ev.error + ". Code=" + ev.errorCode);
});
```

### message

```ts
addEventListener("message", (event: {
  /** Data of the message */
  data: any
}) => void)
```

Event fired when a custom node or custom-source node is sending a message from the audio thread to the main thread.

As the `AudioContext` has it's own thread, communication between threads must be done via messages.

### pause

```ts
addEventListener("pause", () => void)
```

Event fired when the source is put on pause.

### play

```ts
addEventListener("play", () => void)
```

Event fired when the source is put on play.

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

### seek

```ts
addEventListener("seek", () => void)
```

Event fired when a seek is done (`position` was set, or the source was stopped).

A source does one seek at a time: `position` set before this event is ignored.

```js
var dsp = Audio.getContext();
var node = dsp.createNode("source", 0, 2);
node.open("test.wav");
node.addEventListener("ready", function() {
    node.position = 10;
});
node.addEventListener("seek", function() {
    console.log("Now at " + node.position);
});
```

### stop

```ts
addEventListener("stop", () => void)
```

Event fired after `stop()`.

## On the audio thread

The global object for the audio thread. This thread is separated from the UI/Network thread. This object is shared between all the `AudioNode` you can use it to share variables between the nodes.

### console

```ts
console: Console
```

The console, on the audio thread.

```js
var dsp = Audio.getContext();
dsp.run(function() {
    console.log("Hello Audio");
});
```

See also: [`console`](console.md)
