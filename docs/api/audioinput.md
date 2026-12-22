---
title: AudioInput
description: "A microphone opened by Audio.openInput()"
group: Audio and video
---

# AudioInput

A microphone opened by `Audio.openInput()`. It stays open until you call `close()`, even if nothing references it anymore.

## Properties

### autoGainControl

```ts
readonly autoGainControl: boolean
```

True if voices are brought to a steady level.

See also: [`Audio.openInput()`](audio.md#openinput)

### channels

```ts
readonly channels: number
```

The number of channels in the samples.

See also: [`Audio.openInput()`](audio.md#openinput)

### closed

```ts
readonly closed: boolean
```

True once the microphone is closed.

See also: [`Audio.openInput()`](audio.md#openinput)

### device

```ts
readonly device: string
```

The id of the device.

See also: [`Audio.openInput()`](audio.md#openinput)

### dropped

```ts
readonly dropped: number
```

The number of frames lost because the main thread was busy for more than four seconds.

See also: [`Audio.openInput()`](audio.md#openinput)

### echoCancellation

```ts
readonly echoCancellation: boolean
```

True if the sound your application plays is removed from the recording.

See also: [`Audio.openInput()`](audio.md#openinput)

### frames

```ts
readonly frames: number
```

The size of a block, per channel.

See also: [`Audio.openInput()`](audio.md#openinput)

### latency

```ts
readonly latency: number
```

The delay of the sound, in seconds. `echoCancellation`, `noiseSuppression` or `autoGainControl` add 10 ms. It's 0 when the system doesn't report it.

See also: [`Audio.openInput()`](audio.md#openinput)

### name

```ts
readonly name: string
```

The name of the device.

See also: [`Audio.openInput()`](audio.md#openinput)

### noiseSuppression

```ts
readonly noiseSuppression: boolean
```

True if the steady noise around a voice is removed.

See also: [`Audio.openInput()`](audio.md#openinput)

### sampleRate

```ts
readonly sampleRate: number
```

The sample rate, in samples per second.

See also: [`Audio.openInput()`](audio.md#openinput)

## Methods

### close()

```ts
close(): void
```

Closes the microphone.

See also: [`Audio.openInput()`](audio.md#openinput)

## Events

### data

```ts
addEventListener("data", (event: {
  /** The samples, between -1 and 1 */
  samples: Float32Array
}) => void)
```

Fired for each block of samples.

See also: [`Audio.openInput()`](audio.md#openinput)

### lost

```ts
addEventListener("lost", () => void)
```

Fired when the microphone stops by itself, for example because it was unplugged.

See also: [`Audio.openInput()`](audio.md#openinput)
