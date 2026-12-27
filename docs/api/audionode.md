---
title: AudioNode
description: "A node of the audio graph: a source, a processor or the output"
group: Audio and video
---

# AudioNode

A node of the audio graph, created with `AudioContext.createNode()`. There are three kinds:

* A source produces sound, for example by decoding a file (MP3, AAC, Ogg, FLAC, WAV...).
* A processor changes the sound that goes through it (gain, reverb, delay...).
* A target is the system's audio output (the speakers).

```js
var dsp = Audio.getContext();
var source  = dsp.createNode("source", 0, 2);   // Source node
var delay   = dsp.createNode("delay", 2, 2);    // Processor node
var custom  = dsp.createNode("custom", 2, 2);   // Processor node
var target  = dsp.createNode("target", 2, 0);   // Target node

// Set the values of a node one by one
delay.set("delay", 500);
delay.set("wet", 0.5);

// Or several values at once, with an object
delay.set({
    delay: 500,
    wet: 0.5
});

// Custom nodes accept values of any type
custom.set("data", {
    name: "Hello world",
    anArray: [13, 37],
    theAnswer: 42
});

// Values are copied to the audio thread, not shared
var foo = 15;
custom.set("foo", foo);
// Changing the local variable doesn't change "foo" on the audio thread
foo = 0;

// The setter is called each time a value is set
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

The bitrate of the file, in bits per second.
> Only on `source` nodes.

### duration

```ts
readonly duration: number
```

The duration of the file in seconds, with decimals.
> Only on `source` nodes.

### input

```ts
readonly input: AudioNodeLink[]
```

The input channels of the node, to pass to `AudioContext.connect()`.

See also: [`Audio`](audio.md), [`AudioNodeLink`](audionodelink.md)

### metadata

```ts
readonly metadata: Record<string, any>
```

The metadata tags of the file.

```js
var dsp = Audio.getContext();
var src = dsp.createNode("source", 0, 2);
src.addEventListener("ready", () => {
    for (const k in src.metadata) {
        console.log("Metadata: " + k + "=" + src.metadata[k]);
    }
});
src.open("path/to/file.mp3");
```

### output

```ts
readonly output: AudioNodeLink[]
```

The output channels of the node, to pass to `AudioContext.connect()`.

See also: [`Audio`](audio.md), [`AudioNodeLink`](audionodelink.md)

### position

```ts
position: number
```

The playback position, in seconds. Set it to seek.
> Only on `source` and `custom-source` nodes. On a `custom-source`, setting it calls the function of `assignSeek()`, and it always reads 0.

```js
var dsp = Audio.getContext();
var src = dsp.createNode("source", 0, 2);
src.addEventListener("ready", () => {
    src.position += 5; // seek 5 seconds forwards
});
src.open("path/to/file.mp3");
```

## Methods

### assignInit()

```ts
assignInit(callback: (scope: object) => void): void
```

Sets the function that initializes a `custom-source` or `custom` node. It's called once, on the audio thread. Call `assignInit()` before `set()` or `play()`: after that, the function never runs.

> The audio thread has `nativeModule()`, which returns the exports of a [native module](../guide/native/native-modules.md) linked into the application. You can use it to play sound from a native decoder, for example.

- `callback`: The function to call when the node is initialized
  - `scope`: The global object of the audio thread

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

Sets the function that processes the audio data of a `custom-source` or `custom` node. It's called for each block, and fills or changes the buffers of the node.

The function runs on the audio thread, so it can't access the variables of the main thread. Pass them with `AudioNode.set`.

`frame` and its arrays are the same objects from one call to the next, so that no memory is allocated for a block. Copy any data you want to keep after the call. If the processor replaces an array of `data`, the node's own array is back at the next call.

- `processor`: The function to call for each block
  - `frame`: The audio buffers
  - `scope`: The global object of the audio thread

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
// Exchanging data between the main thread and the audio thread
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

Sets the function called on the audio thread when you set the `AudioNode.position` of a `custom-source` node.

- `callback`: The function to call when the position is set
  - `position`: The new position, in seconds
  - `scope`: The global object of the audio thread

### assignSetter()

```ts
assignSetter(callback: (key: string, value: any, scope: object) => void): void
```

Sets the function called on the audio thread each time a value is set with `AudioNode.set`. Use it to process the values as they arrive.

- `callback`: The function to call when a value is set on the `AudioNode`
  - `key`: The name of the value
  - `value`: The new value
  - `scope`: The global object of the audio thread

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

// Changing the local variable doesn't change "foo" on the audio thread
foo = 0;
```

See also: [`Audio`](audio.md)

### close()

```ts
close(): void
```

Closes the file and releases its resources. To play another file, call `AudioNode.open` again.
> Only on `source` nodes.

See also: [`Audio`](audio.md)

### getSamples()

```ts
getSamples(out: Float32Array, channel?: number): boolean
```

Fills `out` with the latest samples of an `analyser` node, up to the one you hear now. The output latency is already taken into account, so samples the graph produced in advance aren't included. Use it to draw the sound at each frame, in an oscilloscope or a visualizer.

- `out`: The array to fill, with the most recent sample at the end (16384 samples at most)
- `channel`: An input of the node. Without it, the mean of all the inputs
- Returns: `false` if all the samples are silent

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

Fills `out` with the spectrum of an `analyser` node: the magnitudes of the first `out.length` bins of the Fourier transform of the last `2 × out.length` samples heard. Bin `i` is the frequency `i × sampleRate / (2 × out.length)`. The magnitudes aren't scaled. A sine wave of amplitude 1 that falls on a bin produces `out.length`, or half of that with the Hann window, which spreads its peak over the neighboring bins.

- `out`: The array to fill. Its length must be a power of two, 8192 at most
- `options.channel`: An input of the node. Without it, the mean of all the inputs
- `options.window`: `"hann"` (the default) or `"none"`
- Returns: `false` if all the samples are silent

```js
const bins = new Float32Array(512);    // 1024 samples, from 0 to 24 kHz at 48 kHz

analyser.getSpectrum(bins);
```

### get()

```ts
get(key: string): any
```

Returns a value stored on a custom node with `set()`. Call it as `this.get()` in the functions of the node, on the audio thread.
> Values passed to custom nodes are *copied* to the audio thread.

- `key`: The name of the value
- Returns: the value

See also: [`Audio`](audio.md)

### open()

```ts
open(src: string | ArrayBuffer): void
```

Opens an audio file, from any location a nidium stream can read.

Supported audio formats: MP3, AAC (alone or in MP4/M4A), Vorbis and Opus (in Ogg or WebM), FLAC, ALAC, AC-3, WAV and AIFF.
> Only on `source` nodes.

- `src`: The location of the file, or an `ArrayBuffer` with the whole file, which is then detached

See also: [`Audio`](audio.md)

### pause()

```ts
pause(): void
```

Pauses playback.
> Only on `source` and `custom-source` nodes.

See also: [`Audio`](audio.md)

### play()

```ts
play(): void
```

Starts playback.
> Only on `source` and `custom-source` nodes.

See also: [`Audio`](audio.md)

### send()

```ts
send(data: any): void
```

Sends a message to the main thread. Call it as `this.send()` in the functions of a `custom-source` or `custom` node, on the audio thread.

The data is copied, and received in the `message` event.

- `data`: The data to send

See also: [`Audio`](audio.md)

### set()

```ts
set(key: string, value: any): void
set(values: Record<string, any>): void
```

Sets one or more values on an `AudioNode`, from the main thread.

Built-in processors throw for an unknown name. On custom nodes, the values are *copied* to the audio thread, where you read them with `this.get(key)`. The function set with `assignSetter` is called for each of them.

- `key`: The name of the value
- `value`: The value to set
- `values`: An object with several names and values

```js
var dsp = Audio.getContext();
var delay = dsp.createNode("delay", 2, 2);
var custom = dsp.createNode("custom", 2, 2);

// Set the values of a node one by one
delay.set("delay", 500);
delay.set("wet", 0.5);

// Or several values at once, with an object
delay.set({
    delay: 500,
    wet: 0.5
});

// Custom nodes accept values of any type
custom.set("data", {
    name: "Hello world",
    anArray: [13, 37],
    theAnswer: 42
});

// Values are copied to the audio thread, not shared
var foo = 15;
custom.set("foo", foo);
// Changing the local variable doesn't change "foo" on the audio thread
foo = 0;

// The setter is called each time a value is set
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
> Only on `source` and `custom-source` nodes.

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

Fired when the source is buffering data.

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

Fired when a custom or custom-source node sends a message from the audio thread with `send()`.

The `AudioContext` runs on its own thread, so the threads can only communicate through messages.

### pause

```ts
addEventListener("pause", () => void)
```

Fired when the source is paused.

### play

```ts
addEventListener("play", () => void)
```

Fired when the source starts playing.

### ready

```ts
addEventListener("ready", () => void)
```

Fired when the source is opened and ready to play.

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

Fired when a seek ends, after you set `position` or stop the source.

A source does one seek at a time: setting `position` again before this event is ignored.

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

Fired after `stop()`.

## On the audio thread

The audio thread is separate from the main thread, and has its own global object. Every `AudioNode` shares this object, so you can use it to share variables between nodes.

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
