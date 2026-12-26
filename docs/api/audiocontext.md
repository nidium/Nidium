---
title: AudioContext
description: "A set of linked audio nodes and their parameters (buffer size, number of channels, sample rate)"
group: Audio and video
---

# AudioContext

An AudioContext is a set of linked `AudioNode` objects and their audio parameters (buffer size, number of channels, sample rate).

It creates the nodes and runs the audio processing and decoding. Everything happens inside a context, so create one before you do anything else.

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

The library that plays the sound, chosen when nidium was built: `"portaudio"` or `"cubeb"`. The latter is followed by the backend it picked on this machine (`"cubeb/audiounit-rust"` on macOS, `"cubeb/wasapi"` on Windows, `"cubeb/pulse"`, `"cubeb/alsa"`...).

See also: [`Audio`](audio.md)

### bufferSize

```ts
readonly bufferSize: number
```

The number of samples in a block, per channel.

See also: [`Audio`](audio.md)

### channels

```ts
readonly channels: number
```

The number of output channels.

See also: [`Audio`](audio.md)

### latency

```ts
readonly latency: number
```

The time, in seconds, between a block of samples leaving the graph and the moment you hear it. It counts the samples waiting for the output device and the latency the device reports.

It's 0 until the output is opened (when the `target` node is created), and it varies while sound plays.

See also: [`Audio`](audio.md)

### sampleRate

```ts
readonly sampleRate: number
```

The sample rate of the graph.

See also: [`Audio`](audio.md)

### sinkId

```ts
readonly sinkId: string
```

The id of the output chosen with `setSinkId()`, or an empty string for the system's default output.

### underruns

```ts
readonly underruns: number
```

The number of times the output device didn't get enough sound while a source was playing, since the context was created. Each one is an audible gap: the audio thread was late, because a custom node took too long or the machine was too busy.

See also: [`Audio`](audio.md)

### volume

```ts
volume: number
```

The volume of the `AudioContext`.

```js
var dsp = Audio.getContext();
console.log("Volume is " + dsp.volume);
dsp.volume = 0.5;
console.log("Volume is now " + dsp.volume);
```

See also: [`Audio`](audio.md)

## Methods

### connect()

```ts
connect(output: AudioNodeLink, input: AudioNodeLink): void
```

Connects an output channel to an input channel.

- `output`: The output channel
- `input`: The input channel

See also: [`Audio`](audio.md)

### createNode()

```ts
createNode(type: "source" | "custom-source" | "custom" | "reverb" | "delay" | "gain" | "stereo-enhancer" | "analyser" | "target", inputs: number, outputs: number): AudioNode
```

Creates an `AudioNode` of the given type.

The types are:

| Type | Description | Inputs | Outputs |
|---|---|---|---|
| `source` | Plays a file or a stream | 0 | up to 32 |
| `custom-source` | Generates sound in JavaScript | 0 | up to 32 |
| `custom` | Processes sound in JavaScript | up to 32 | up to 32 |
| `gain` | Changes the volume | up to 32 | up to 32 |
| `delay` | An echo with feedback | up to 32 | up to 32 |
| `stereo-enhancer` | Changes the stereo width | 2 | 2 |
| `analyser` | Lets the sound through, and provides its samples and its spectrum ([`getSamples()`](audionode.md#getsamples), [`getSpectrum()`](audionode.md#getspectrum)) | 1 to 32 | same as inputs |
| `reverb` | Not implemented: does nothing | up to 32 | up to 32 |
| `target` | The audio output. There is only one | same as the context | 0 |

- `type`: The type of node
- `inputs`: The number of input channels
- `outputs`: The number of output channels
- Returns: the new `AudioNode`

```js
var dsp = Audio.getContext();
try {
    var src = dsp.createNode("source", 0, 2);
    var out = dsp.createNode("target", 2, 0);
} catch (e) {
    console.log("Failed to create an audio node", e);
}
```

See also: [`Audio`](audio.md)

### disconnect()

```ts
disconnect(output: AudioNodeLink, input: AudioNodeLink): void
```

Disconnects two channels.

One must be an input channel and the other an output channel, in any order.

- `output`: The first channel
- `input`: The second channel

See also: [`Audio`](audio.md)

### run()

```ts
run(callback: () => void): void
```

Runs a function on the audio thread.

- `callback`: The function to run

```js
var dsp = Audio.getContext();
dsp.run(function() {
    // Set foo variable on the JavaScript context of the Audio thread
    this.foo = "bar";
});
```

See also: [`Audio`](audio.md)

### setSinkId()

```ts
setSinkId(id: string): Promise<void>
```

Switches to another output, without interrupting the sound.

Contexts created later use the same output, but the choice isn't remembered at the next launch. If the promise is rejected, with `NotFoundError` or `NotReadableError`, the output doesn't change.

- `id`: The `id` of a device from `Audio.getOutputs()`, or an empty string for the system's default output

See also: [`Audio.getOutputs()`](audio.md#getoutputs)

### pFFT()

```ts
pFFT(xArray: Float64Array, yArray: Float64Array, length: number, dir: number): void
```

Computes a fast Fourier transform, in place.

- `xArray`: The real parts
- `yArray`: The imaginary parts
- `length`: A power of two from 32 to 4096, at most the length of the arrays
- `dir`: The direction, +1 for forward or -1 for reverse

See also: [`Audio`](audio.md)
