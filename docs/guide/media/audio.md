---
title: Audio
---

# Audio

nidium plays sound through an audio graph: nodes (sources, gains, delays, nodes written in JavaScript) wired
together and to one output node. This page covers the `Audio` global, `AudioContext`, every node type, the JS nodes
that run on the audio thread, the clock of a source, latency, and performance costs. This API is specific to
nidium. It isn't the Web Audio API: the names and the model differ. In a standard DOM application, `<audio>` and
`<video>` are built on it (see [the DOM documentation](../dom/overview.md)).

- [The context](#the-context)
- [Nodes and wires](#nodes-and-wires)
- [Built-in nodes](#built-in-nodes)
- [Source nodes: playing a file](#source-nodes-playing-a-file)
- [JavaScript nodes on the audio thread](#javascript-nodes-on-the-audio-thread)
- [Clock and latency](#clock-and-latency)
- [Output, muting and backends](#output-muting-and-backends)
- [The microphone](#the-microphone)
- [What it costs](#what-it-costs)
- [Testing without hearing](#testing-without-hearing)
- [Compared with the Web Audio API](#compared-with-the-web-audio-api)
- [Pitfalls](#pitfalls)

## The context

```js
const dsp = Audio.getContext();                 // defaults
const dsp = Audio.getContext(bufferSize, channels, sampleRate);
```

There is one `AudioContext` per application. `Audio.getContext()` creates it the first time and returns the same
object afterwards.

| argument | default (0 or left out) | allowed |
|---|---|---|
| `bufferSize` | 1024 | 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384: frames per block, per channel |
| `channels` | 2 | 1 to 32: output channels |
| `sampleRate` | the output device's rate (44100 if it's unknown) | 22050 to 96000 |

Other values throw (`Unsupported buffer size ...`, `Unsupported channels number ...`, `Unsupported sample rate ...`).

Calling `getContext()` again with parameters that differ from the current context **destroys it and every node, and
creates a new one**. The old nodes throw `Illegal invocation` from then on. An argument you leave out (or 0) keeps
the current value, so `getContext()` always returns the current context. The buffer size is compared with the one
you asked for: `getContext()` then `getContext(1024)` replaces the context, although 1024 is the default. If you
want specific parameters, ask for them first.

Properties of `AudioContext`:

| property | | meaning |
|---|---|---|
| `bufferSize` | read only | frames per block (1024 by default: about 21 ms at 48 kHz) |
| `channels` | read only | output channels |
| `sampleRate` | read only | sample rate of the graph and of the output, in Hz |
| `latency` | read only | seconds between a block leaving the graph and its sound: the time it waits in nidium plus the latency the device reports. About 0.11 s with the speakers of a display, mostly the device. 0 until the output is opened |
| `underruns` | read only | how many times the device got less than it asked for while a source played: a gap you can count in a test |
| `backend` | read only | `"cubeb/audiounit-rust"` on macOS (the default build), `"cubeb/audiounit"` with the older C++ backend, `"cubeb/wasapi"` on Windows, `"cubeb/<name>"` on Linux (PulseAudio, ALSA...), `"portaudio"` with the PortAudio build |
| `sinkId` | read only | the id of the output chosen with `setSinkId()`, `""` for the default one |
| `volume` | read/write | master gain applied to the sound sent to the device (1 by default) |

Methods:

- `createNode(type, inputs, outputs)`: see below.
- `setSinkId(id)`: plays on this output, the `id` of one of `await Audio.getOutputs()`, or on the default one
  (`""`). It returns a promise, and the sound keeps playing. If the promise is rejected (`NotFoundError` or
  `NotReadableError`), the previous output stays in use. The choice also applies to contexts you create later, but
  isn't remembered at the next launch. With PulseAudio or PipeWire, the sound moves to the default output when the
  chosen one is unplugged.
- `connect(a, b)`, `disconnect(a, b)`: see below.
- `pFFT(x, y, n, dir)`: an in-place FFT on two `Float64Array` (real and imaginary parts, same length). `n` is a
  power of two from 32 to 4096, at most the length of the arrays. `dir` 1 is the forward transform (scaled by 1/n),
  any other value the inverse (not scaled). Runs on the main thread, synchronously.
- `run(fn)`: runs a function once on the audio thread. Like JS node functions, it's copied by its source, so it has
  no closure.
- `load()`: throws `Not implemented`.

## Nodes and wires

```js
const node = dsp.createNode(type, inputs, outputs);
```

`type` is a string: `"source"`, `"custom-source"`, `"custom"`, `"gain"`, `"delay"`, `"stereo-enhancer"`,
`"analyser"`, `"reverb"` or `"target"`. `inputs` and `outputs` are channel counts, 0 to 32 each, at least one of
them non-zero. A node has `node.input` (an array of `inputs` links) and `node.output` (an array of `outputs`
links); each link is one channel. A node without inputs has no `input` property, and a node without outputs has no
`output` property.

```js
dsp.connect(source.output[0], gain.input[0]);   // output link, input link
dsp.connect(gain.input[1], source.output[1]);   // the order doesn't matter
dsp.disconnect(source.output[0], gain.input[0]);
```

Rules of the graph:

- A wire goes from an output link to an input link. Wiring two outputs or two inputs throws
  (`connect() expect one input and one output.`).
- An input sums every output wired to it. One output can feed any number of inputs. A link has at most 256 wires
  (`connect() failed (max connection reached)`). Making the same wire twice has no effect.
- The graph runs one block at a time, on one thread (the queue thread). A node is processed only when it has a path
  from a source and a path to the target: a node not wired to the target does nothing, and **without a `target`
  node nothing runs at all**, JS nodes included.
- The nodes are processed in order: a node runs after the nodes that feed it. Loops are allowed: one node of the
  loop goes first and reads the block the other made in the previous round, so feedback is one block late (21 ms by
  default).
- A round only runs when every playing source has a block ready. A source that isn't playing outputs silence; a
  source that ends outputs the samples it has left. A source that stalls (a network stream with no data) keeps the
  whole graph waiting, every other sound included. The sound of a video never does.

Nodes are rooted when created and **never garbage collected**: they live until the context is replaced. Create the
graph once and reuse it; `close()` a source you are done with to stop its decode thread.

Each node also fires events. Listen to them with `addEventListener(name, fn)` or an `on<name>` property
(`source.onready = ...`), and stop with `removeEventListener(name)`.

## Built-in nodes

Set parameters with `node.set(name, value)` or `node.set({name: value, ...})`. On built-in nodes values must be
numbers; a string throws `Unsupported value for property ...`, an unknown name `Unknown argument name ...`. The
audio thread applies a value at the start of a later block.

### `target`

```js
const target = dsp.createNode("target", 2, 0);
```

This is the output device. Creating the node opens the device (it throws, with `Failed to open audio output` in the
message, when there is none). There is only one: a second `createNode("target", ...)` returns the same object,
whatever its counts. Create it with as many inputs as the context has channels (`dsp.channels`, 2 by default):
input `i` is channel `i` of the output.

### `gain`

```js
const gain = dsp.createNode("gain", 2, 2);
gain.set("gain", 0.5);
```

Multiplies each channel by `gain` (default 1, any number: 0 is silence, a negative number inverts). The same gain
applies to all the channels.

### `delay`

```js
const echo = dsp.createNode("delay", 2, 2);
echo.set({delay: 250, feedback: 0.4, wet: 1});
```

An echo, with one delay line per channel. The output is the input plus `wet` times `feedback` times the output from
`delay` ms before, so the dry sound is always there and the echo repeats while it fades.

| parameter | default | range |
|---|---|---|
| `delay` | 1 | integer, milliseconds, 1 to 2000. Setting it clears the delay line |
| `feedback` | 0.15 | 0 to 0.8 (clamped) |
| `wet` | 1 | 0 to 1 (clamped) |

### `stereo-enhancer`

```js
const wide = dsp.createNode("stereo-enhancer", 2, 2);
wide.set("width", 1.5);
```

Mid/side width on a stereo pair: `width` 1 leaves the sound as it is, a lower value narrows it, a higher value
widens it. The default is **0, which makes the output mono**, so set it. It needs exactly 2 inputs and 2 outputs:
`createNode()` throws with other counts.

### `reverb`

This node does nothing: its processing is empty and the sound goes through unchanged (its `delay` parameter is
accepted and ignored). Don't use it.

## Source nodes: playing a file

```js
const dsp = Audio.getContext();
const source = dsp.createNode("source", 0, 2);
const target = dsp.createNode("target", 2, 0);

dsp.connect(source.output[0], target.input[0]);
dsp.connect(source.output[1], target.input[1]);

source.addEventListener("ready", () => {
    console.log(source.duration, JSON.stringify(source.metadata));
    source.play();
});
source.addEventListener("end", () => source.close());
source.addEventListener("error", (e) => console.log(e.errorCode, e.error));

source.open("sounds/theme.mp3");
```

A `source` node decodes a file with FFmpeg: MP3, AAC (alone or in MP4/M4A), Vorbis and Opus (in Ogg or WebM), FLAC,
ALAC, AC-3, WAV and AIFF, and the first audio track of a video file. The decoded sound is converted to the node's
channels (a stereo file in a node with 1 output is mixed down, a mono file is copied to both outputs of a stereo
node) and resampled to the context's rate.

Methods and properties:

| | |
|---|---|
| `open(src)` | `src` is a path or URL, read through nidium streams (relative to the application, `http://`, `https://`, `embed://`, `private://`...: see [files](../system/files.md)), or an `ArrayBuffer` with the whole file. Opening is asynchronous: wait for `ready` or `error`. Opening another file closes the current one. A path the application isn't allowed to read fails with error 1 |
| `play()` | plays. Called before `ready`, it plays once the file is opened |
| `pause()` | pauses at the current position; `play()` resumes from there |
| `stop()` | stops; the next `play()` starts from the beginning |
| `close()` | closes the file and stops the decode thread. The node can `open()` another file |
| `position` | read: the position in the file, in seconds, of the sound you are hearing now (see [Clock and latency](#clock-and-latency)). Set: seeks (asynchronous, see below) |
| `duration` | seconds, with decimals. 0 before `ready` or when the container has no duration |
| `metadata` | an object with the file's tags (`title`, `artist`, `album`...: whatever FFmpeg reads) and `streams`, an array with the tags of each stream. `undefined` before `ready` |
| `bitrate` | bits per second, 0 before `ready` |

Events (each listener gets an event object):

| event | when |
|---|---|
| `ready` | the file is opened: `duration`, `metadata` and `bitrate` are known |
| `play`, `pause`, `stop` | after the call that asked for it |
| `end` | the last sample was sent to the graph. To play again, set `position = 0` then `play()` |
| `seek` | a seek ended, whether it worked or not (an `error` comes first if it failed) |
| `error` | `e.errorCode` and `e.error` (text). Codes: 1 failed to open, 2 failed to read, 3 no stream information, 4 no audio stream, 6 no codec, 7 out of memory, 8 no resampler, 11 decoding failed, 12 seek failed, 13 internal, 14 I/O |
| `buffering` | only for network streams: `e.filesize`, `e.startByte`, `e.bufferedBytes` |

A source does one seek at a time, in its decode thread. Setting `position` while a seek is running is ignored; wait
for the `seek` event before you seek again. For a slider, remember the last value while it's dragged and set it on
`seek`.

`open(arrayBuffer)` takes over the buffer's memory: the `ArrayBuffer` is detached (length 0) afterwards.

### `custom-source`

A `custom-source` is a source whose samples are made by a JavaScript function on the audio thread (a synthesizer, a
generator). It has `play()`, `pause()`, `stop()` and their events, the methods of [JavaScript
nodes](#javascript-nodes-on-the-audio-thread), and `assignSeek(fn)`: `fn(time, scope)` runs on the audio thread
when `position` is set. Its `position` always reads 0. It has no `open()`, `duration`, `end` event or metadata.

## JavaScript nodes on the audio thread

`"custom"` (inputs and outputs) and `"custom-source"` (outputs only) run your functions on the audio thread, in a
separate JavaScript context, once per block. Use them to process, generate or measure sound.

```js
const dsp = Audio.getContext();
const synth = dsp.createNode("custom-source", 0, 2);
const target = dsp.createNode("target", 2, 0);
dsp.connect(synth.output[0], target.input[0]);
dsp.connect(synth.output[1], target.input[1]);

// Runs on the audio thread for each block: fill the buffers in place
synth.assignProcessor(function (frames, scope) {
    const freq = this.get("freq") || 440;
    const rate = this.get("rate");
    let phase = this.phase || 0;

    for (let i = 0; i < frames.size; i++) {
        const v = Math.sin(phase) * 0.2;
        frames.data[0][i] = v;
        frames.data[1][i] = v;
        phase += 2 * Math.PI * freq / rate;
    }
    this.phase = phase % (2 * Math.PI);

    // Tell the main thread, a few times per second (not every block)
    this.blocks = (this.blocks || 0) + 1;
    if (this.blocks % 20 == 0) this.send({ phase: this.phase });
});

synth.addEventListener("message", (ev) => console.log(ev.data.phase));

synth.set({ rate: dsp.sampleRate, freq: 220 });   // main thread -> audio thread
synth.play();
```

The functions:

- `assignProcessor(fn)`: `fn(frames, scope)` is called for each block. `frames.data` is an array of `Float32Array`,
  one per channel (as many as the larger of the input and output counts), each of `frames.size` samples. For a
  `custom` node they hold the sum of the outputs wired to its inputs; change them in place and they go to its
  outputs. You can also replace `frames.data[i]` with another `Float32Array` of at least `frames.size` samples; at
  the next block `frames.data` has the node's arrays again. `frames` and its arrays are the same objects from one
  block to the next, and nothing is allocated for a block, so copy any data you keep past the call
  (`array.slice()`). `assignProcessor(null)` removes the processor (a `custom` node then lets the sound through).
- `assignInit(fn)`: `fn(scope)` runs once on the audio thread, when the node is first set up there. Call it before
  `set()`, `play()` or a processor runs: if you call it later, `fn` never runs.
- `assignSetter(fn)`: `fn(key, value, scope)` runs on the audio thread for each key passed to `set()`.
- `set(key, value)` or `set({key: value, ...})` (main thread): the values are copied (structured clone: any
  cloneable value, not only numbers), stored on the audio thread's node, then the setter runs for each key. `null`
  or a non-string key throws.

In these functions:

- `this` is the node as the audio thread sees it, one per node, and it keeps the properties you set on it between
  calls (`this.phase` above). Its methods: `this.get(key)` reads a value stored by `set()`, `this.set(key, value)`
  stores a value (and runs the setter), `this.send(value)` posts a copy of `value` to the main thread, where the
  node fires a `message` event with `ev.data`.
- `scope` is the global object of the audio thread. It is **shared by every JS node**: keep per-node state on
  `this`.
- The only globals are the standard JavaScript classes (`Math`, typed arrays, `JSON`...), `console`, `ctypes` and
  `nativeModule()`: there is no `setTimeout`, `performance`, `import()` or `__nidium__`, and nothing from the main
  script.
- Use `ctypes` to play sound from a native library (a decoder, a synthesizer, a streaming client): open the library
  in the setter, when its path comes with `set()`, and call it for each block in the processor. A typed array is
  passed as the address of its samples (`ctypes.voidptr_t`), so the library fills `frames.data[n]` directly. The
  library must never block (on a lock, the network or a file), because it runs on the audio thread.

  ```js
  source.assignSetter(function (key, value) {
      if (key == "library") {
          this.read = ctypes.open(value).declare("read_samples", ctypes.default_abi, ctypes.int,
                                                 ctypes.voidptr_t, ctypes.voidptr_t, ctypes.int);
      }
  });
  source.assignProcessor(function (frames) {
      if (this.read) this.read(frames.data[0], frames.data[1], frames.size);
  });
  source.set("library", "/path/to/libplayer.dylib");      // a .dll on Windows, a .so on Linux
  ```
- **The functions are copied by their source text**, not shared: a closure loses its variables (reading one throws
  `ReferenceError`), and bound functions aren't accepted. Pass data with `set()`, or write the function in its own
  module (`export default function (frames, scope) {...}`) and pass the imported function (it's still copied by its
  text, so it can't use the other names in its module).

The processor runs on the thread that runs the whole graph. A block lasts `bufferSize / sampleRate` (21 ms at 1024
frames and 48 kHz) and every node of the graph must be done within that time, or the device gets a gap
(`dsp.underruns` counts them).

## Clock and latency

`source.position` is the position in the file of the sound you are hearing now, not of what has been decoded. It
moves smoothly while the source plays, and stays within 0.03 ms of real time. When the source is paused, it's the
position playback will resume from.

The delay comes from:

- the ring buffer between the graph and the device: the graph keeps it filled with one block more than the device
  asks for at a time, so being one period late doesn't cause a gap;
- the device itself, which reports its latency (0.11 s in total with the speakers of a display, most of it from the
  device).

`dsp.latency` is the sum of both, and `position` already subtracts it. To align images with sound, follow
`position` (or the clock you send from a JS node, minus `dsp.latency`), not the decoding time.

A smaller `bufferSize` lowers the latency by about two blocks at most and leaves JS nodes less time per block. The
device's part doesn't change.

## Output, muting and backends

- The output is the system's default device, opened when the `target` node is created, at the context's sample rate
  (the device's rate by default, so nothing is resampled twice).
- `NIDIUM_MUTE=1` in the environment makes the output silent: the graph runs as usual (sources are decoded and
  mixed, clocks move, JS nodes run), only the samples sent to the device are zeros. **Set it for every run nobody
  listens to**: tests, CI, an agent driving the application. `dsp.volume = 0` does the same from the application.
- nidium uses cubeb (Firefox's audio output library) by default; PortAudio is a build option. cubeb follows the
  default device when it changes; PortAudio doesn't. `dsp.backend` contains the one in use.
- On a phone, your application's sound stops the music of other applications, and isn't silenced by the phone's
  switch. To change this, set [`Audio.sessionType`](../../api/audio.md#sessiontype) (`navigator.audioSession.type`
  in a document): `"mixed"` plays along with other applications, `"ambient"` does too and is silenced by the
  switch, `"transient"` lowers them while it plays. A call or an alarm interrupts the sound, which resumes
  afterwards.

## The microphone

```js
const mic = await Audio.openInput({ sampleRate: 16000, frames: 320 });

mic.addEventListener("data", ({ samples }) => { /* a Float32Array, between -1 and 1 */ });
mic.addEventListener("lost", () => { /* it stopped by itself */ });
mic.close();
```

The microphone is independent of the graph: it needs no context, and works when nothing plays. The samples arrive
on the main thread, in blocks that are all the same size.

`Audio.getInputs()` and `Audio.getOutputs()` return a promise of the list of available devices:
`[{ id, name, default, channels, sampleRate }]`. They don't ask the user for permission.

Options of `openInput()`, all of them optional:

| option | default | |
|---|---|---|
| `device` | the default microphone | the `id` of one of `getInputs()` |
| `channels` | 1 | 1 to 8. More than one: the samples are interleaved |
| `sampleRate` | the device's rate | 8000 to 96000, converted when the device uses another rate |
| `frames` | 20 ms | 16 to 96000: the size of a block, per channel |
| `echoCancellation` | false | removes the application's own sound, as it comes back through the speakers |
| `noiseSuppression` | false | removes the steady noise around a voice |
| `autoGainControl` | false | brings a voice to a steady level |

The promise is rejected with a `DOMException` that has the same names as with `getUserMedia()`: `NotFoundError` (no
microphone, or none with this id), `NotAllowedError` (the user or the system refused), `NotReadableError` (it
doesn't start). For an invalid option, it's rejected with an `Error`.

An `AudioInput` has `device`, `name`, `channels`, `sampleRate`, `frames`, `closed`, `latency` (seconds, 0 when the
system doesn't report it, as with PulseAudio and PipeWire) and `dropped`: the number of frames lost because the
main thread was busy for more than four seconds. For shorter delays nothing is lost: the blocks arrive late, all at
once. A microphone stays open until `close()`, even when nothing refers to it.

- **macOS** asks the user the first time. An application in its own bundle needs `NSMicrophoneUsageDescription` in
  its `Info.plist` (nidium's own bundle has it); without it `openInput()` is rejected. When you run nidium from a
  terminal, macOS asks for the terminal's permission instead.
- **Windows** doesn't ask for permission, but "Microphone" in its privacy settings can refuse it to desktop applications.
- **Linux** doesn't ask for permission. A block can wait for up to 40 ms. With PulseAudio or PipeWire, the server
  switches to another source when the microphone is unplugged: `lost` only fires when the sound server itself goes
  away. To record what an output is playing, use its id followed by `.monitor` (these ids aren't in the list).
- `echoCancellation`, `noiseSuppression` and `autoGainControl` work as in `getUserMedia()`, using WebRTC's audio
  processing (as Chrome does). Echo cancellation removes what your application plays through its `AudioContext`
  from what the microphone picks up, so a voice assistant can hear the user over its own music or speech. It adapts
  to the room in a second or two, and works less well when the speakers are loud enough to distort. Sound from
  other applications isn't removed. The three options need a `sampleRate` that is a multiple of 100 (16000 or 48000
  for a voice), and add 10 ms of latency.

For tests, some virtual microphones need neither a device nor a permission: `test:tone` (440 Hz, at half of the
range), `test:echo` (the output of the `AudioContext`, 40 ms later and at 0.3, as in a room), `test:lost`
(unplugged after 0.2 s) and `test:denied`.

## What it costs

- Each `source` node with an open file has its own decode thread, which fills a ring buffer and sleeps when it is
  full. `close()` stops it. The video's thread decodes its sound.
- The graph is one thread (high priority on macOS and Windows) running one block per round: the cost of a node is per block,
  whatever the number of samples.
- A JS node costs a call into JavaScript per block, plus a copy of each channel in and out. Keep the processor
  tight: no allocations in the loop, no `send()` per block (the showcase demo sends 8 times per second).
- `set()` and `send()` serialize their value (structured clone) and cross threads with a message: cheap for small
  objects, not for big arrays each block.
- Built-in nodes (gain, delay, stereo enhancer) are native loops: their cost is negligible.
- Latency: blocks are 1024 frames (21 ms) by default. 256 frames lowers the latency and leaves JS nodes 5 ms per
  block.

## Testing without hearing

nidium's audio tests (`tests/jsunittest/AV/Graph.js`) listen with a JS node placed before a gain of 0, so nothing
reaches the speakers even without `NIDIUM_MUTE`:

```js
const meter = dsp.createNode("custom", 2, 2);
const mute = dsp.createNode("gain", 2, 2);
const target = dsp.createNode("target", 2, 0);
for (let i = 0; i < 2; i++) {
    dsp.connect(source.output[i], meter.input[i]);
    dsp.connect(meter.output[i], mute.input[i]);
    dsp.connect(mute.output[i], target.input[i]);
}
mute.set("gain", 0);
meter.assignProcessor(function (frames) {
    let heard = this.heard || 0;
    for (let i = 0; i < frames.size; i++) if (frames.data[0][i] != 0) heard++;
    this.heard = heard;
    this.send(heard);
});
meter.addEventListener("message", (ev) => { /* ev.data: samples that weren't silence */ });
```

Check `dsp.underruns` to know if the device was starved during a test.

## Compared with the Web Audio API

nidium's `AudioContext` isn't the browser's `window.AudioContext`. The differences are:

- There is one context per application, created by `Audio.getContext()`, not `new AudioContext()`.
- You create nodes with `createNode(type, inputs, outputs)` and wire them one channel at a time (`node.output[i]`
  to `node.input[j]`), not with `a.connect(b)`.
- Node types: source (from a file or URL), custom source, custom (JS), gain, delay (an echo with feedback),
  analyser (`getSamples()` and `getSpectrum()`, see [AudioNode](../../api/audionode.md#getspectrum)), stereo
  enhancer, target. Not supported: oscillators, biquad filters, convolver, compressor, panner and spatialization,
  `AudioBuffer` and `decodeAudioData()`, `AudioParam` automation (`setValueAtTime()`, ramps: parameters change at
  block boundaries), `OfflineAudioContext`, media streams (the microphone isn't a node: see `Audio.openInput()`),
  `AudioWorklet` (custom nodes play that role, with another API).
- Parameters are set with `node.set()`, not properties.
- A source plays a file itself: it is a streaming player (open, play, pause, seek), not a buffer source.

## Pitfalls

- `Audio.getContext(...)` with parameters that differ from the current context destroys every node. Calling it
  without arguments is always safe (the DOM media elements do this), but `getContext(1024)` after `getContext()`
  counts as different.
- Nothing runs without a `target` node, and a node not on a path from a source to the target isn't processed.
- There is one target; create it with `dsp.channels` inputs.
- Nodes are never collected. Build the graph once; `close()` sources you don't need.
- `load()` isn't implemented.
- Call `assignInit()` before anything else on the node: if the node was already used on the audio thread, the init
  function never runs.
- `reverb` does nothing. `stereo-enhancer` defaults to a width of 0 (mono) and throws with the wrong counts.
- JS node functions are copied by their source: no closures, no bound functions, no globals from the main script.
  `scope` is shared by all JS nodes.
- `position` set during a seek is ignored: wait for `seek`.
- After `end`, set `position = 0` before `play()` to play again.
- `open(arrayBuffer)` detaches the buffer.
- A network source that stalls stops every sound until it has data again.
- `custom-source.position` always reads 0.
- Run with `NIDIUM_MUTE=1` (and `NIDIUM_HIDDEN_WINDOW=1`) whenever nobody listens. Never autoplay sound in an
  application started for someone without asking.
