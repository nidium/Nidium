---
title: navigator
description: "What the web has to describe a browser"
group: Window
---

# navigator

What the web has to describe a browser. The values are the ones the libraries of npm look for.

```js
console.log(window.navigator.userAgent);
```

## Properties

### audioSession

```ts
readonly audioSession: { type: "auto" | "playback" | "mixed" | "ambient" | "transient" | "transient-solo" | "play-and-record" }
```

What the sound of the application is among the sound of the others, on a phone, as the Audio Session API of Safari has it (`"mixed"` is nidium's): the same as [`Audio.sessionType`](audio.md#sessiontype). An `EventTarget`, without events.

```js
navigator.audioSession.type = "ambient";
```

See also: [`window.navigator`](window.md#navigator)

### appCodeName

```ts
readonly appCodeName: string
```

Always `Mozilla`, as in the browsers.

See also: [`window.navigator`](window.md#navigator)

### appName

```ts
readonly appName: string
```

Always `Netscape`, as in the browsers.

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

The language of the user, as a BCP 47 tag (`en-US`).

See also: [`window.navigator`](window.md#navigator)

### languages

```ts
readonly languages: string[]
```

The same, in an array.

See also: [`window.navigator`](window.md#navigator)

### maxTouchPoints

```ts
readonly maxTouchPoints: number
```

5 on iOS, 0 on the other systems.

See also: [`window.navigator`](window.md#navigator)

### onLine

```ts
readonly onLine: boolean
```

Always true: nothing watches the network.

See also: [`window.navigator`](window.md#navigator)

### platform

```ts
readonly platform: string
```

The system: `MacIntel` on macOS, `Linux x86_64` on Linux, `iPhone` on iOS (what libraries look for, as browsers say it).

See also: [`window.navigator`](window.md#navigator)

### product

```ts
readonly product: string
```

Always `Gecko`, as in the browsers.

See also: [`window.navigator`](window.md#navigator)

### userAgent

```ts
readonly userAgent: string
```

Has `nidium/` and the version of nidium.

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

Vibrates, as on the web: a duration in milliseconds, or a list of them (vibrate, pause, vibrate...). On a phone it's played by its haptics, as a pattern of [`window.haptic()`](window.md#haptic), which also has the feedback the system plays for its own controls. Returns `false` where there are no haptics (a desktop).

See also: [`window.navigator`](window.md#navigator)
