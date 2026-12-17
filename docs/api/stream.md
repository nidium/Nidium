---
title: Stream
description: "Reads a file or a URL by packets, without keeping it in memory."
group: Files and data
products: [frontend, server]
---

# Stream

For big files and downloads. A location is what `File.read()` takes: a path, `http://`, `https://`, `private://`...

```js
const stream = new Stream("https://example.org/big.bin");
const size = 64 * 1024;

stream.onavailabledata = () => {
    let packet;
    while ((packet = stream.getNextPacket())) {
        consume(packet);
        if (packet.byteLength < size) return console.log("done");     // the last packet is the only short one
    }
};
stream.onerror = (code) => console.log("error", code);
stream.start(size);
```

## Constructor

### new Stream()

```ts
new Stream(location: string)
```

Throws when the scheme of the location isn't known.

## Properties

### filesize

```ts
readonly filesize: number
```

The size in bytes, once it's known.

## Methods

### start()

```ts
start(packetSize?: number): void
```

Starts reading.

- `packetSize`: Size of a packet in bytes. Default: `4096`

### getNextPacket()

```ts
getNextPacket(): ArrayBuffer | null
```

The next packet, or `null` when not enough data has arrived: wait for the next `onavailabledata`. Throws "Stream has ended" after the last one.

### seek()

```ts
seek(position: number): void
```

Moves the reading position.

- `position`: In bytes, from the start

### stop()

```ts
stop(): void
```

Stops reading.

## Events

### onavailabledata

```ts
onavailabledata = () => void
```

Function that is called when there is something to read.

### onerror

```ts
onerror = (code: number) => void
```

Function that is called when the location can't be opened or read.
