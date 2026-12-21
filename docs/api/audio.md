---
title: Audio
description: "Plays, mixes and records sound"
group: Audio and video
---

# Audio

Plays, mixes and records sound. What is played goes through a graph of nodes, processed on its own thread.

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

What the sound of the application is among the sound of the others, on a phone: `"auto"` (the default) and `"playback"` stop the music of the other applications and aren't silenced by the switch of the phone, `"mixed"` plays with it, `"ambient"` too and is silenced by the switch, `"transient"` lowers the others while it plays, `"transient-solo"` stops them, `"play-and-record"` also listens (a call). Changed while something plays, it applies at once. In a document it's also `navigator.audioSession.type`. Kept, and nothing else, on a desktop.

```js
Audio.sessionType = "mixed";   // a visualizer over the music of another application
```

## Static methods

### getContext()

```ts
getContext(buffersize?: number, channels?: number, sampleRate?: number): AudioContext
```

Create or retrieve the current AudioContext.

An argument that is 0 or isn't given gets its default: blocks of 1024 samples, 2 channels, and the sample rate of the output device (44100 when it can't be told), so that what is played isn't converted twice.

The buffer size is how many samples the graph processes at once, per channel (a power of two, from 32 to 16384): fewer is less latency (see `AudioContext.latency`) and more work, and gaps when a custom node takes too long (see `AudioContext.underruns`).
> You can only have one `AudioContext`, if you call `getContext` multiple times with different parameters the previous `AudioContext` will become invalid. Calling `getContext` without arguments will return the current `AudioContext`.

- `buffersize`: Samples per block, per channel. Default: `1024`
- `channels`: Number of channels to use. Default: `2`
- `sampleRate`: Sample rate (the one of the output device by default). Default: `0`

See also: [`AudioContext`](audiocontext.md)

### getInputs()

```ts
getInputs(): Promise<AudioDevice[]>

interface AudioDevice {
  /** What `openInput()` and `setSinkId()` take */
  id: string
  /** The name to show */
  name: string
  /** Whether it's the one of the system */
  default: boolean
  /** How many channels it has */
  channels: number
  /** Its sample rate */
  sampleRate: number
}
```

The microphones the machine has. Nothing is asked to the user.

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

The outputs the machine has. Nothing is asked to the user.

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
  /** The `id` of one of `getInputs()`, the one of the system by default */
  device?: string
  /** 1 to 8 (1 by default). The samples of several channels are interleaved */
  channels?: number
  /** 8000 to 96000 (the one of the device by default) */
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

The samples come to the main thread, in blocks that all have the same size, whether something plays or not: no `AudioContext` is needed. On macOS the user is asked the first time, and an application in its own bundle needs `NSMicrophoneUsageDescription` in its `Info.plist`.

`echoCancellation`, `noiseSuppression` and `autoGainControl` are the ones of `getUserMedia()`, made by the audio processing of WebRTC, for a voice. The echo removed is what the `AudioContext` of the application plays, music included, as it comes back to the microphone through the speakers: someone can talk over it. They need a `sampleRate` that is a multiple of 100, and add 10 ms of latency.

The promise is rejected with a `DOMException`: `NotFoundError` (no such microphone), `NotAllowedError` (it was refused) or `NotReadableError` (it doesn't start).

- `options`: All of them are optional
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
