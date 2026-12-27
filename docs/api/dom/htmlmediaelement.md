---
title: HTMLMediaElement
description: "A video or a sound: <video> (HTMLVideoElement) and <audio> (HTMLAudioElement)."
classes: HTMLMediaElement HTMLVideoElement
---

# HTMLMediaElement

A video or a sound: `<video>` (`HTMLVideoElement`) and `<audio>` (`HTMLAudioElement`). A `<video>` plays files of the application. An `<audio>` also plays `http:` and `https:` URLs.

```js
const video = document.querySelector("video");
playButton.addEventListener("click", () => video.paused ? video.play() : video.pause());
```

There are no built-in controls: the `controls` attribute is kept, but shows nothing. Build a bar with elements.

## Source

### src

```ts
src: string
readonly currentSrc: string
```

The URL of the media file. Setting it stops the current file and opens the new one.

### load()

```ts
load(): void
```

Reopens the file, from the start.

### canPlayType()

```ts
canPlayType(type: string): "" | "maybe" | "probably"
```

Returns whether a file type can be played: `"maybe"` for MP4, WebM, Ogg, MP3, WAV, FLAC...

### readyState

```ts
readonly readyState: number
```

The amount of data available: `HAVE_NOTHING` (0), `HAVE_METADATA` (1), `HAVE_CURRENT_DATA` (2), `HAVE_FUTURE_DATA` (3), `HAVE_ENOUGH_DATA` (4).

### networkState

```ts
readonly networkState: number
```

The state of the media file: `NETWORK_EMPTY` (0), `NETWORK_IDLE` (1), `NETWORK_LOADING` (2), `NETWORK_NO_SOURCE` (3).

### error

```ts
readonly error: MediaError | null
```

The reason the file can't be played, with a `code` and a `message`. The code is 4 (`MEDIA_ERR_SRC_NOT_SUPPORTED`) when the file isn't found or can't be read, and 3 (`MEDIA_ERR_DECODE`) when decoding fails.

## Playing

### play()

```ts
play(): Promise<void>
```

Starts playback. The promise is resolved once it's playing. It's rejected with a `NotSupportedError` if the file can't be played, and with an `AbortError` if you pause it or change its source first.

### pause()

```ts
pause(): void
```

Pauses at the current position.

### paused

```ts
readonly paused: boolean
readonly ended: boolean
```

`paused` is true if playback is stopped, and `ended` is true if it reached the end.

### currentTime

```ts
currentTime: number
```

The playback position, in seconds. Setting it seeks to that position: `seeking` is fired, then `seeked` once the frame is displayed.

### duration

```ts
readonly duration: number
```

The duration, in seconds. `NaN` until it's known.

### seeking

```ts
readonly seeking: boolean
```

True during a seek.

### loop

```ts
loop: boolean
```

True to start again when the end is reached.

### autoplay

```ts
autoplay: boolean
```

True to start playing as soon as possible.

### playbackRate

```ts
playbackRate: number
defaultPlaybackRate: number
```

Only 1 is supported. Setting any other speed throws.

### buffered

```ts
readonly buffered: TimeRanges
readonly seekable: TimeRanges
readonly played: TimeRanges
```

The parts that are loaded, that you can seek to, and that were played. A `TimeRanges` has a `length`, and `start(index)` and `end(index)` return the limits of each part.

## Sound

### volume

```ts
volume: number
```

The volume, from 0 to 1.

### muted

```ts
muted: boolean
defaultMuted: boolean
```

True to turn the sound off, whatever the volume. `defaultMuted` is the attribute.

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

The values of the attributes.

### poster

```ts
poster: string
```

The image shown until the video is played.

### getVideoPlaybackQuality()

```ts
getVideoPlaybackQuality(): { creationTime: number, totalVideoFrames: number, droppedVideoFrames: number }
```

Returns the number of frames shown, and the number of frames that came too late.

## Attributes without effect

### controls

```ts
controls: boolean
preload: string
playsInline: boolean
```

Kept as attributes. The file is always opened at once.

## Events

Events fire in the same order as in HTML. These are the most useful ones:

### loadedmetadata

```ts
addEventListener("loadedmetadata", (event: Event) => void)
```

Fired when the duration and the size are known. `loadeddata`, `canplay` and `canplaythrough` follow.

### timeupdate

```ts
addEventListener("timeupdate", (event: Event) => void)
```

Fired when `currentTime` changes, every 250 ms during playback.

### play

```ts
addEventListener("play" | "playing" | "pause" | "waiting" | "ended", (event: Event) => void)
```

Fired when playback is requested, starts, is paused, waits for data, or reaches the end.

### seeked

```ts
addEventListener("seeking" | "seeked", (event: Event) => void)
```

A seek started, or is done.

### volumechange

```ts
addEventListener("volumechange", (event: Event) => void)
```

Fired when `volume` or `muted` changes.
