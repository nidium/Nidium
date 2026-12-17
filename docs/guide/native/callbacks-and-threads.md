---
title: Callbacks and threads
---

# Callbacks and threads

How [native code](write-native-code.md) calls JavaScript, and how to do long work without stopping the application.

- [Giving a function to C](#giving-a-function-to-c)
- [A callback that is called later](#a-callback-that-is-called-later)
- [Only on the same thread](#only-on-the-same-thread)
- [Long work](#long-work)
- [Sending events](#sending-events)
- [Sound](#sound)

## Giving a function to C

Declare the type of the callback, then make one from a function:

```c
typedef int (*Progress)(int percent, void *data);

int convert(const char *path, Progress progress, void *data);      // stops when progress() returns 0
```

```js
const Progress = ctypes.FunctionType(ctypes.default_abi, ctypes.int, [ctypes.int, ctypes.voidptr_t]).ptr;
const convert = lib.declare("convert", ctypes.default_abi, ctypes.int,
                            ctypes.char.ptr, Progress, ctypes.voidptr_t);

const progress = Progress((percent) => {
    console.log(percent);
    return 1;
});
convert("movie.mov", progress, null);
```

The function has to go through its type: `convert(path, (percent) => 1, null)` throws. There is no need for `data`: the
function remembers what is around it.

**An exception doesn't go through C.** It's written on the console, and C gets 0, or what is given as third argument:

```js
const progress = Progress(onProgress, null, -1);        // -1 when onProgress throws
```

Don't give a typed array to a function that calls you back: its memory can move while JavaScript runs. Use an array of
`ctypes`: see [Arrays](types-and-memory.md#arrays).

## A callback that is called later

C doesn't tell JavaScript that it kept a function. Keep it yourself, as long as the library can call it:

```js
class Device {
    constructor() {
        this.listener = Listener((value) => this.onvalue(value));      // not only a local variable
        device_listen(this.listener);
    }

    close() {
        device_listen(null);
        this.listener = null;
    }
}
```

Without it the function is collected some seconds later, and the next call crashes.

## Only on the same thread

JavaScript runs on one thread. **A callback called from another one ends the application**, at once and without a
message.

Many libraries do it without saying so: sound, network, anything that works "in the background". In doubt, don't give
them a function of JavaScript: give them one in C, which keeps what happened until JavaScript asks for it, as below.

## Long work

A function that takes a second stops the application for a second. And `ctypes` isn't in the
[`Thread`](../../api/thread.md) of nidium, so the thread has to be the one of the library.

Two functions are enough: one that starts the work and returns at once, one that says where it is.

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

For more than a number, the library keeps a queue of messages, and gives them one at a time. JSON is the simplest way
to send anything:

```c
char *poll(void);               // the next message, or NULL
void release(char *message);
void command(const char *json);
```

```js
setInterval(() => {
    for (let message; !(message = poll()).isNull(); ) {
        const event = JSON.parse(message.readString());

        release(message);
        listeners[event.type]?.(event);
    }
}, 50);

command(JSON.stringify({ type: "open", path: "movie.mov" }));
```

Three functions, whatever the library does: this is how a music player can run a whole streaming client written in
Rust, with its own threads and its network, behind an interface in JavaScript.

## Sound

The one place where `ctypes` runs on another thread is the audio graph: a [node written in
JavaScript](../media/audio.md#javascript-nodes-on-the-audio-thread) has it too, and can ask a library for its samples
at each block. What it calls must never wait.
