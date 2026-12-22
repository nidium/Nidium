---
title: Stream
description: "Reads a file or a URL in packets, without keeping it in memory."
group: Files and data
---

# Stream

Use a stream for large files and downloads. It accepts the same locations as `File.read()`: a path, `http://`, `https://`, `private://`...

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

Throws if the location has an unknown scheme.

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

- `packetSize`: The size of a packet, in bytes. Default: `4096`

### getNextPacket()

```ts
getNextPacket(): ArrayBuffer | null
```

Returns the next packet, or `null` if not enough data has arrived. In that case, wait for the next `onavailabledata`. Throws "Stream has ended" after the last one.

### seek()

```ts
seek(position: number): void
```

Moves the reading position.

- `position`: The position in bytes, from the start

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

Called when there is data to read.

### onerror

```ts
onerror = (code: number) => void
```

Called when the location can't be opened or read.
