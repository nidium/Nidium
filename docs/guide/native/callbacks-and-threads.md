---
title: Callbacks and threads
---

# Callbacks and threads

This page explains how [native code](write-native-code.md) calls JavaScript, and how to do long work without
stopping the application.

- [Calling JavaScript back](#calling-javascript-back)
- [Long work](#long-work)
- [Sending events](#sending-events)
- [Sound](#sound)

## Calling JavaScript back

`ctypes` can't pass a JavaScript function to C. If a library wants a callback (a function pointer), write that
function in C: it stores what happened, and your JavaScript asks for it later. This is also the safe way:
JavaScript runs on one thread, and many libraries call back from their own threads (sound, network, anything that
works "in the background").

The two patterns below cover most libraries: one that does long work, one that sends events. A [native
module](native-modules.md) can call JavaScript directly, on the JavaScript thread, when polling isn't enough.

## Long work

A function that takes a second stops the application for a second. You can't move the call to a
[`Thread`](../../api/thread.md), which has no `ctypes`: the library has to start its own thread.

Two functions are enough: one starts the work and returns at once, the other reports its progress.

```c
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>

static atomic_int progress;

static void *work(void *unused)
{
    for (int i = 1; i <= 100; i++) {
        usleep(3000);                   // the long work
        atomic_store(&progress, i);
    }
    return NULL;
}

void job_start(void)
{
    pthread_t thread;

    atomic_store(&progress, 0);
    pthread_create(&thread, NULL, work, NULL);
    pthread_detach(thread);
}

int job_progress(void)
{
    return atomic_load(&progress);
}
```

```js
const start = lib.declare("job_start", ctypes.default_abi, ctypes.void_t);
const progress = lib.declare("job_progress", ctypes.default_abi, ctypes.int);

function run(onprogress) {
    return new Promise((resolve) => {
        start();
        const timer = setInterval(() => {
            const percent = progress();
            onprogress(percent);
            if (percent == 100) {
                clearInterval(timer);
                resolve();
            }
        }, 50);
    });
}

await run((percent) => { bar.style.width = `${percent}%`; });
```

Asking 20 times a second costs very little. Stop the timer when there is nothing to wait for.

## Sending events

To send more than a number, the library keeps a queue of messages, and returns them one at a time. JSON is the
simplest way to send anything:

```c
char *player_poll(void);               // the next message, or NULL
void player_release(char *message);
void player_command(const char *json);
```

```js
const poll = lib.declare("player_poll", ctypes.default_abi, ctypes.char.ptr);
const release = lib.declare("player_release", ctypes.default_abi, ctypes.void_t, ctypes.char.ptr);
const command = lib.declare("player_command", ctypes.default_abi, ctypes.void_t, ctypes.char.ptr);

setInterval(() => {
    for (let message; !(message = poll()).isNull(); ) {
        const event = JSON.parse(message.readString());

        release(message);
        listeners[event.type]?.(event);
    }
}, 50);

command(JSON.stringify({ type: "open", path: "movie.mov" }));
```

These three functions are enough for any library. A music player can run a whole streaming client written in Rust
this way, with its own threads and network code, behind an interface written in JavaScript.

## Sound

The audio graph is the only place where `ctypes` runs on another thread: a [node written in
JavaScript](../media/audio.md#javascript-nodes-on-the-audio-thread) can use it too, and ask a library for its
samples at each block. The functions it calls must never wait.
