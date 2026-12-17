---
title: AudioContext
description: "The AudioContext represents a set of AudioNode linked together along with audio parameters (buffer size, number of channel, sample rate)"
group: Audio and video
products: [frontend]
---

# AudioContext

The AudioContext represents a set of `AudioNode` linked together along with audio parameters (buffer size, number of channel, sample rate).

An audio context controls both the creation of the nodes it contains and the execution of the audio processing, or decoding. You need to create an AudioContext before you do anything else, as everything happens inside a context.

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

## Properties

### backend

```ts
readonly backend: string
```

What plays the sound: the library nidium was built with, `"portaudio"` or `"cubeb"`, the latter followed by the backend it picked on this machine (`"cubeb/audiounit-rust"` on macOS, `"cubeb/pulse"`, `"cubeb/alsa"`...).

See also: [`Audio`](audio.md), [`volume`](#volume), [`bufferSize`](#buffersize), [`channels`](#channels), [`sampleRate`](#samplerate)

### bufferSize

```ts
readonly bufferSize: number
```

How many samples a block has, per channel.

See also: [`Audio`](audio.md), [`volume`](#volume), [`channels`](#channels), [`sampleRate`](#samplerate)

### channels

```ts
readonly channels: number
```

How many channels the output has.

See also: [`Audio`](audio.md), [`volume`](#volume), [`bufferSize`](#buffersize), [`sampleRate`](#samplerate)

### latency

```ts
readonly latency: number
```

The time, in seconds, between a block of samples leaving the graph and its sound: what waits for the output device, and what the device says it takes.

It's 0 until the output is opened (the `target` node is created), and it moves while sound plays.

See also: [`Audio`](audio.md), [`volume`](#volume), [`bufferSize`](#buffersize), [`channels`](#channels), [`sampleRate`](#samplerate)

### sampleRate

```ts
readonly sampleRate: number
```

The sample rate of the graph.

See also: [`Audio`](audio.md), [`volume`](#volume), [`bufferSize`](#buffersize), [`channels`](#channels)

### sinkId

```ts
readonly sinkId: string
```

The id of the output chosen with `setSinkId()`, an empty string for the one of the system.

See also: [`setSinkId()`](#setsinkid)

### underruns

```ts
readonly underruns: number
```

How many times the output device asked for sound and got less than it wanted while a source was playing, since the context exists. Each one is a gap that was heard: the audio thread was late (a custom node that takes too long, a machine that is too busy).

See also: [`Audio`](audio.md), [`volume`](#volume), [`bufferSize`](#buffersize), [`channels`](#channels), [`sampleRate`](#samplerate)

### volume

```ts
volume: number
```

Set or Get volume on the `AudioContext`.

```js
var dsp = Audio.getContext();
console.log("Volume is " + dsp.volume);
dsp.volume = 0.5;
console.log("Volume is now " + dsp.volume);
```

See also: [`Audio`](audio.md), [`bufferSize`](#buffersize), [`channels`](#channels), [`sampleRate`](#samplerate)

## Methods

### connect()

```ts
connect(output: AudioNodeLink, input: AudioNodeLink): void
```

Connect an output channel to an input channel.

- `output`: Output Channel
- `input`: Input Channel

See also: [`Audio`](audio.md), [`run()`](#run), [`createNode()`](#createnode), [`disconnect()`](#disconnect), [`pFFT()`](#pfft)

### createNode()

```ts
createNode(type: "source" | "custom-source" | "custom" | "reverb" | "delay" | "gain" | "stereo-enhancer" | "target", inputs: number, outputs: number): AudioNode
```

Create a new `AudioNode` of the specified type.

The following nodes are currently supported:

|| **Type** || **Description** || **Input** || **Output** ||
|| `source` || Play a file or a stream || 0 || 1 or 2 ||
|| `custom-source` || Generate sound with JavaScript || 0 || 1 or 2 ||
|| `custom` || Process sound in JavaScript || up to 32 || up to 32 ||
|| `reverb` || Simulate sound reverberation || up to 32 || up to 32 ||
|| `delay` || Delay a sound || up to 32 || up to 32 ||
|| `gain` || Lower or raise the amplitude of the sound || up to 32 || up to 32 ||
|| `target` || An audio node that represent audio output (computer speaker) || 1 or 2 || 0 ||.

- `type`: Type of node ( 'source'|'target'|'custom-source'|'custom'|'reverb'|'delay'|'gain'|'stereo-enhancer')
- `inputChannels`: The number of input channels
- `outputChannels`: The number of output channels
- Returns: a AudioNode of the specified type

```js
var dsp = Audio.getContext();
try {
    var src = dsp.createNode("source", 0, 2);
    var out = dsp.createNode("target", 2, 0);
} catch (e) {
    console.log("Failed to create an audio node", e);
}
```

See also: [`Audio`](audio.md), [`run()`](#run), [`connect()`](#connect), [`disconnect()`](#disconnect)

### disconnect()

```ts
disconnect(output: AudioNodeLink, input: AudioNodeLink): void
```

Disconnects two channels.

One channel needs to be an input channel, the other channel needs to be an output channel. The order of the parameters is not important.

- `output`: Channel 1
- `input`: Channel 2

See also: [`Audio`](audio.md), [`run()`](#run), [`createNode()`](#createnode), [`connect()`](#connect), [`pFFT()`](#pfft)

### run()

```ts
run(callback: () => void): void
```

Run a function inside the audio thread.

- `callback`: Function to execute on the Audio thread.

```js
var dsp = Audio.getContext();
dsp.run(function() {
    // Set foo variable on the JavaScript context of the Audio thread
    this.foo = "bar";
});
```

See also: [`Audio`](audio.md), [`createNode()`](#createnode), [`connect()`](#connect), [`disconnect()`](#disconnect), [`pFFT()`](#pfft)

### setSinkId()

```ts
setSinkId(id: string): Promise<void>
```

Plays on another output. What plays goes on.

The choice is kept by the contexts that come after, not by the next launch. The promise is rejected with `NotFoundError` or `NotReadableError`, and the output doesn't change then.

- `id`: The `id` of one of `Audio.getOutputs()`, or an empty string for the one of the system

See also: [`Audio.getOutputs()`](audio.md#getoutputs), [`sinkId`](#sinkid)

## Static methods

### pFFT()

```ts
pFFT(xArray: number[], yArray: number[], length: number, dir: number): void
```

A fast Fourier transform, in place.

- `xArray`: An array of `length` point
- `yArray`: An array of `length` point
- `length`: Length of the transformed axis
- `dir`: Direction (-1 for reverse or +1 for forward)

See also: [`Audio`](audio.md), [`run()`](#run), [`createNode()`](#createnode), [`connect()`](#connect), [`disconnect()`](#disconnect)
