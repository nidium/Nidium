---
title: AudioInput
description: "A microphone opened by Audio.openInput()"
group: Audio and video
---

# AudioInput

A microphone opened by `Audio.openInput()`. It stays open until `close()`, even when nothing refers to it.

## Properties

### autoGainControl

```ts
readonly autoGainControl: boolean
```

Whether a voice is brought to a steady level.

See also: [`Audio.openInput()`](audio.md#openinput)

### channels

```ts
readonly channels: number
```

How many channels the samples have.

See also: [`Audio.openInput()`](audio.md#openinput)

### closed

```ts
readonly closed: boolean
```

Whether it was closed.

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

How many frames were lost because the main thread was busy for more than four seconds.

See also: [`Audio.openInput()`](audio.md#openinput)

### echoCancellation

```ts
readonly echoCancellation: boolean
```

Whether what the application plays is removed from what is heard.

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

How late the sound is, in seconds: 10 ms more with `echoCancellation`, `noiseSuppression` or `autoGainControl`. 0 when the system doesn't tell.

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

Whether the steady noise around a voice is removed.

See also: [`Audio.openInput()`](audio.md#openinput)

### sampleRate

```ts
readonly sampleRate: number
```

The sample rate of the samples.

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

Event fired for each block of samples.

See also: [`Audio.openInput()`](audio.md#openinput)

### lost

```ts
addEventListener("lost", () => void)
```

Event fired when the microphone stopped by itself (it was unplugged).

See also: [`Audio.openInput()`](audio.md#openinput)
