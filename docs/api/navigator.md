---
title: navigator
description: "Describes the runtime, as in a browser"
group: Window
---

# navigator

Describes the runtime, as in a browser. The values are chosen so that npm libraries recognize it.

```js
console.log(window.navigator.userAgent);
```

## Properties

### audioSession

```ts
readonly audioSession: { type: "auto" | "playback" | "mixed" | "ambient" | "transient" | "transient-solo" | "play-and-record" }
```

How the application's sound mixes with the sound of other applications on a phone, as in Safari's Audio Session API (`"mixed"` is specific to nidium). It's the same setting as [`Audio.sessionType`](audio.md#sessiontype). The object is an `EventTarget`, but it fires no events.

```js
navigator.audioSession.type = "ambient";
```

See also: [`window.navigator`](window.md#navigator)

### appCodeName

```ts
readonly appCodeName: string
```

Always `Mozilla`, as in browsers.

See also: [`window.navigator`](window.md#navigator)

### appName

```ts
readonly appName: string
```

Always `Netscape`, as in browsers.

See also: [`window.navigator`](window.md#navigator)

### appVersion

```ts
readonly appVersion: string
```

The `userAgent` without its first word.

See also: [`window.navigator`](window.md#navigator)

### cookieEnabled

```ts
readonly cookieEnabled: boolean
```

Always false: there are no cookies.

See also: [`window.navigator`](window.md#navigator)

### gpu

```ts
readonly gpu: GPU | undefined
```

WebGPU, `undefined` in a build without it.

See also: [`window.navigator`](window.md#navigator)

### language

```ts
readonly language: string
```

The user's language, as a BCP 47 tag (`en-US`).

See also: [`window.navigator`](window.md#navigator)

### languages

```ts
readonly languages: string[]
```

The same language, in an array.

See also: [`window.navigator`](window.md#navigator)

### maxTouchPoints

```ts
readonly maxTouchPoints: number
```

5 on iOS, 0 on other systems.

See also: [`window.navigator`](window.md#navigator)

### onLine

```ts
readonly onLine: boolean
```

Always true: nidium doesn't monitor the network.

See also: [`window.navigator`](window.md#navigator)

### platform

```ts
readonly platform: string
```

The system: `MacIntel` on macOS, `Win32` on Windows, `Linux x86_64` on Linux, `iPhone` on iOS. These are the values browsers use, which libraries look for.

See also: [`window.navigator`](window.md#navigator)

### product

```ts
readonly product: string
```

Always `Gecko`, as in browsers.

See also: [`window.navigator`](window.md#navigator)

### userAgent

```ts
readonly userAgent: string
```

Contains `nidium/` and the nidium version.

See also: [`window.navigator`](window.md#navigator)

### vendor

```ts
readonly vendor: string
```

Always `nidium`.

See also: [`window.navigator`](window.md#navigator)

## Methods

### vibrate()

```ts
vibrate(pattern: number | number[]): boolean
```

Vibrates, as on the web. The pattern is a duration in milliseconds, or a list of durations (vibrate, pause, vibrate...). On a phone, it's played as a pattern of [`window.haptic()`](window.md#haptic), which can also play the feedback the system uses for its own controls. Returns `false` where there are no haptics (a desktop).

See also: [`window.navigator`](window.md#navigator)
