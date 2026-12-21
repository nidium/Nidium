---
title: HTMLMediaElement
description: "A video or a sound: <video> (HTMLVideoElement) and <audio> (HTMLAudioElement)."
classes: HTMLMediaElement HTMLVideoElement
---

# HTMLMediaElement

A video or a sound: `<video>` (`HTMLVideoElement`) and `<audio>` (`HTMLAudioElement`). The files are the ones of the application.

```js
const video = document.querySelector("video");
playButton.onclick = () => video.paused ? video.play() : video.pause();
```

There are no controls: `controls` is kept, and shows nothing. Make a bar with elements.

## Source

### src

```ts
src: string
readonly currentSrc: string
```

Its file. Setting it stops what is played, and opens the new one.

### load()

```ts
load(): void
```

Opens the file again, from the start.

### canPlayType()

```ts
canPlayType(type: string): "" | "maybe" | "probably"
```

Whether a type of file can be played: `"maybe"` for MP4, WebM, Ogg, MP3, WAV, FLAC...

### readyState

```ts
readonly readyState: number
```

How much is there: `HAVE_NOTHING` (0), `HAVE_METADATA` (1), `HAVE_CURRENT_DATA` (2), `HAVE_FUTURE_DATA` (3), `HAVE_ENOUGH_DATA` (4).

### networkState

```ts
readonly networkState: number
```

Whether it has a file: `NETWORK_EMPTY` (0), `NETWORK_IDLE` (1), `NETWORK_LOADING` (2), `NETWORK_NO_SOURCE` (3).

### error

```ts
readonly error: MediaError | null
```

Why it can't be played: its `code` and its `message`. The code is 4 (`MEDIA_ERR_SRC_NOT_SUPPORTED`) when the file isn't found or can't be read, and 3 (`MEDIA_ERR_DECODE`) when decoding fails.

## Playing

### play()

```ts
play(): Promise<void>
```

Plays. The promise is resolved once it does. It's rejected with a `NotSupportedError` when the file can't be played, and with an `AbortError` when it's paused or given another source first.

### pause()

```ts
pause(): void
```

Stops where it is.

### paused

```ts
readonly paused: boolean
readonly ended: boolean
```

Whether it's stopped, and whether it reached the end.

### currentTime

```ts
currentTime: number
```

Where it is, in seconds. Setting it goes there: `seeking`, then `seeked` once the picture is displayed.

### duration

```ts
readonly duration: number
```

How long it is, in seconds. `NaN` until it's known.

### seeking

```ts
readonly seeking: boolean
```

True while it goes somewhere else.

### loop

```ts
loop: boolean
```

Starts again at the end.

### autoplay

```ts
autoplay: boolean
```

Plays as soon as it can.

### playbackRate

```ts
playbackRate: number
defaultPlaybackRate: number
```

Only 1: another speed throws.

### buffered

```ts
readonly buffered: TimeRanges
readonly seekable: TimeRanges
readonly played: TimeRanges
```

The parts that are there, that can be reached, and that were played. A `TimeRanges` has a `length`, and the `start(index)` and `end(index)` of each part.

## Sound

### volume

```ts
volume: number
```

From 0 to 1.

### muted

```ts
muted: boolean
defaultMuted: boolean
```

Silent, whatever its volume is. `defaultMuted` is the attribute.

## Videos only

### videoWidth

```ts
readonly videoWidth: number
readonly videoHeight: number
```

The size of the video, 0 until it's known.

### width

```ts
width: number
height: number
```

Its attributes.

### poster

```ts
poster: string
```

The picture that is shown until it's played.

### getVideoPlaybackQuality()

```ts
getVideoPlaybackQuality(): { creationTime: number, totalVideoFrames: number, droppedVideoFrames: number }
```

How many pictures were shown, and how many came too late.

## Attributes without effect

### controls

```ts
controls: boolean
preload: string
playsInline: boolean
```

Kept as attributes. The file is always opened at once.

## Events

They come in the order of HTML. The ones an application needs most:

### loadedmetadata

```ts
addEventListener("loadedmetadata", (event: Event) => void)
```

Its duration and its size are known. `loadeddata`, `canplay` and `canplaythrough` follow.

### timeupdate

```ts
addEventListener("timeupdate", (event: Event) => void)
```

`currentTime` moved: every 250 ms while it plays.

### play

```ts
addEventListener("play" | "playing" | "pause" | "waiting" | "ended", (event: Event) => void)
```

It was asked to play, plays, stopped, waits for data, or reached the end.

### seeked

```ts
addEventListener("seeking" | "seeked", (event: Event) => void)
```

It goes somewhere else, and is there.

### volumechange

```ts
addEventListener("volumechange", (event: Event) => void)
```

`volume` or `muted` changed.
