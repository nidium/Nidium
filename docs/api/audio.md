---
title: Audio
description: "Plays, mixes and records sound"
group: Audio and video
---

# Audio

Plays, mixes and records sound. Sound goes through a graph of nodes, which runs on its own thread.

```js
// The following snippet demonstrates loading and playing a sound sample:
// * Get the audio context with 'Audio.getContext()'
var dsp = Audio.getContext();

// * Create nodes using the `createNode()` method
var src = dsp.createNode("source", 0, 2);  // No input, 2 output channels
var out = dsp.createNode("target", 2, 0); // 2 input channels, No output

// * Connect the nodes using the 'AudioNode.connect()' method
dsp.connect(src.output[0], out.input[0]);
dsp.connect(src.output[1], out.input[1]);

// * Open a mp3 file
src.open("path/to/file.mp3");

// * And play it
src.play();
```

## Properties

### sessionType

```ts
sessionType: "auto" | "playback" | "mixed" | "ambient" | "transient" | "transient-solo" | "play-and-record"
```

How your application's sound mixes with other applications on a phone.

- `"auto"` (the default) and `"playback"` stop the music of other applications, and aren't silenced by the phone's mute switch.
- `"mixed"` plays along with other applications.
- `"ambient"` does too, but is silenced by the mute switch.
- `"transient"` lowers the volume of other applications while it plays.
- `"transient-solo"` stops them.
- `"play-and-record"` also records, for a call.

A change applies immediately, even while something plays. In a document, it's also available as `navigator.audioSession.type`. On a desktop, the value is stored but has no effect.

```js
Audio.sessionType = "mixed";   // a visualizer over the music of another application
```

## Static methods

### getContext()

```ts
getContext(buffersize?: number, channels?: number, sampleRate?: number): AudioContext
```

Creates an AudioContext, or returns the current one.

An argument that is 0 or missing gets its default: blocks of 1024 samples, 2 channels, and the sample rate of the output device (44100 if it can't be determined), so that the sound isn't converted twice.

The buffer size is the number of samples the graph processes at once, per channel (a power of two, from 32 to 16384). A smaller buffer lowers the latency (see `AudioContext.latency`) but takes more work, and leaves gaps in the sound when a custom node takes too long (see `AudioContext.underruns`).
> There is only one `AudioContext` at a time. If you call `getContext` again with different parameters, the previous `AudioContext` becomes invalid. Without arguments, `getContext` returns the current `AudioContext`.

- `buffersize`: Samples per block, per channel. Default: `1024`
- `channels`: The number of channels. Default: `2`
- `sampleRate`: The sample rate, or `0` for the rate of the output device. Default: `0`

See also: [`AudioContext`](audiocontext.md)

### getInputs()

```ts
getInputs(): Promise<AudioDevice[]>

interface AudioDevice {
  /** The id to pass to `openInput()` or `setSinkId()` */
  id: string
  /** The name to show */
  name: string
  /** True for the system's default device */
  default: boolean
  /** How many channels it has */
  channels: number
  /** Its sample rate */
  sampleRate: number
}
```

Lists the microphones of the machine, without asking the user for permission.

- Returns: a promise of the devices

```js
for (const device of await Audio.getInputs()) {
    console.log(device.name, device.default);
}
```

See also: [`AudioContext.setSinkId()`](audiocontext.md#setsinkid)

### getOutputs()

```ts
getOutputs(): Promise<AudioDevice[]>
```

Lists the audio outputs of the machine, without asking the user for permission.

- Returns: a promise of the devices

```js
for (const device of await Audio.getOutputs()) {
    console.log(device.name, device.default);
}
```

See also: [`AudioContext.setSinkId()`](audiocontext.md#setsinkid)

### openInput()

```ts
openInput(options?: {
  /** The `id` of a device from `getInputs()`, the system's default microphone otherwise */
  device?: string
  /** 1 to 8 (1 by default). The samples of several channels are interleaved */
  channels?: number
  /** 8000 to 96000 (the rate of the device by default) */
  sampleRate?: number
  /** The size of a block, per channel: 16 to 96000 (20 ms by default) */
  frames?: number
  /** Removes what the application plays from what is heard (false by default) */
  echoCancellation?: boolean
  /** Removes the steady noise around a voice (false by default) */
  noiseSuppression?: boolean
  /** Brings a voice to a steady level (false by default) */
  autoGainControl?: boolean
}): Promise<AudioInput>
```

Opens a microphone.

The samples arrive on the main thread in blocks of a fixed size, even when nothing plays. You don't need an `AudioContext`. On macOS, the user is asked for permission the first time, and an application in its own bundle needs `NSMicrophoneUsageDescription` in its `Info.plist`.

`echoCancellation`, `noiseSuppression` and `autoGainControl` work like the `getUserMedia()` constraints. They use WebRTC's audio processing and are meant for voice. Echo cancellation removes the sound your application's `AudioContext` plays, music included, when the microphone picks it up from the speakers, so that a person can talk over it. All three need a `sampleRate` that is a multiple of 100, and add 10 ms of latency.

The promise is rejected with a `DOMException`: `NotFoundError` (no such microphone), `NotAllowedError` (permission was refused) or `NotReadableError` (the microphone doesn't start).

- `options`: The settings of the microphone, all optional
- Returns: a promise of the microphone

```js
const mic = await Audio.openInput({ sampleRate: 16000, frames: 320 });

mic.addEventListener("data", ({ samples }) => {
    // a Float32Array, between -1 and 1
});
mic.addEventListener("lost", () => console.log("unplugged"));

// A voice, while the application plays music
const voice = await Audio.openInput({ sampleRate: 16000, echoCancellation: true, noiseSuppression: true });
```

See also: [`AudioInput`](audioinput.md)
