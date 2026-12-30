# Core and the event loop

## Tasks and messages (`src/Core`)

Context, messages between threads (`Messages`/`SharedMessages`), paths & URL schemes (`Path`), LevelDB (`DB`).
The tasks of a `Managed` object (`addTask()`) run one after the other, in order, on worker threads created when they
are needed (8 at most, `TaskManager`): an object with tasks waits in one list shared by the workers, which take one
task at a time, so a slow object doesn't delay the others. When the system refuses to make a thread, the workers there are take the
tasks (without any, they wait for the next task, that tries again). A task that is dropped (`cancelTasks()`, end of the
manager) gets its disposer called instead (`Task::setDisposer()`), to release what its arguments own.

A class running tasks calls `cancelTasks()` first in its destructor, and one that owns the
payload of its messages (`onMessageLost()`) calls `cleanupMessages()` there: the base destructors run too late for both.
A message isn't addressed to its `Messages` object but to the target of the object, a block that outlives it (each
message and each handle has a reference): `postMessage()` returns false once the object stopped accepting messages
(`cleanupMessages()`, destructor), the message is deleted and what it refers to is left to the caller. A thread whose
life isn't bound to the one of the object keeps a `Messages::Handle` (`messagesHandle()`), never a pointer: the
sources of `src/AV` send their events this way (`AVSourceEventInterface::setEventTarget()`). Messages are always
given to `onMessage()` by the thread of the loop, so the object must be destroyed by that thread.

## What the systems give (2026-12-25)

What differs from one system to the other is in four files of `src/Core`, nothing else calls POSIX for it:

- `Thread.h`: threads are `std::thread`, `std::mutex`, `std::condition_variable` and `thread_local` everywhere. In the file is what
  the standard doesn't have: `StartThread()` (false when the system refuses; it catches `...`, because without RTTI a
  `catch` of `std::system_error` misses the one of libc++ on macOS, seen 2026-12-27; a stack of a given size), the name and the priority of a thread, `Event` (what one thread
  waits for and another signals; a signal sent before the wait isn't lost). pthread is left where the system asks for it: the
  real-time thread of the audio and the size of the stack (macOS), nidium-server.
- `FileSystem.h`: files, directories, and `Pages` (mapped files, memory that is reserved and only taken once used: the body of a
  response without a length). `std::filesystem` isn't used by nidium: it has no `FILE`, and its paths are wide strings on Windows.
- `Library.h`: shared libraries. `Port.h`: the small names of POSIX (`strcasecmp()`, `asprintf()`...), and `windows.h` with
  Winsock before it and without its macros that have our names (`CreateWindow`, `ERROR_TIMEOUT`...): the only way it's included.

Paths are one thing everywhere: UTF-8, with `/`. On Windows that is `C:/directory/file`: `Path` changes what an application or the
system gives (`\`, `file:///C:/file`, `c:`), and its comparison with the root ignores the case, as the file system does. The system
takes UTF-8 because the manifest of the executables says so (`resources/windows/nidium.manifest`): an executable without it reads
other names. Test an absolute path with `FileSystem::IsAbsolute()`, not with its first character.

## The event loop (`src/libapenetwork`)

C: event loop, timers, DNS, TLS. Everything, rendering included, is driven by its timers.
`APE_loop_wakeup()` is its only thread safe function: it interrupts the wait of the loop (`EVFILT_USER` with kqueue, an
eventfd with epoll, a packet posted to the completion port on Windows), which then calls the wake up callbacks (`APE_loop_add_wakeup_callback()`, each one checks
if it has something to do). `Messages::postMessage()`, the display link and the platform of V8 use it, so a
message (or a task of V8) is delivered at once and an idle server doesn't wake up. Nothing has to poll with a
short timer anymore. How long the loop waits is computed last, after `turn.end` (`ape_timers_next_ns()`): V8 runs its
tasks there, and a timer their JS made was up to 1 s late when it was computed before (until 2026-12-26).

`APE_logf()` (`ndm_logf()`) works from any thread: there is one logger for the process, behind a lock
(`APE_setlogger()`, `ape_log.c`), and what another thread logs is posted to the loop (`Context::log()`). It was the
logger of the loop of the thread, which crashed in the threads of the tasks (2026-12-26).

On macOS the loop runs in a block AppKit called, and AppKit catches what is thrown under it: an Objective-C exception
ended the loop and left a window nothing drew anymore. `UICocoaInterface::nextEvent()` catches the ones of an event
(logged, the application goes on), `UICocoaInterface::run()` all the others (logged, the process ends with 1).

`APE_loop_run()` keeps the thread until `APE_loop_stop()`. A loop of the system that has to own the thread
(UIKit's, on iOS) drives it instead: it watches `APE_loop_fd()` (the kqueue, or epoll: readable when there are
events, wake ups included) and calls `APE_loop_step(ape, 0)`, which handles them, runs the wake up callbacks and
the timers that are due, and returns when the next timer is (what to wait at most). `APE_loop_run()` is
`APE_loop_step()` in a loop. A desktop application runs `UIInterface::runTurns()`, which is the same with `loopTurn()` ("At rest" in
`notes/graphics.md`); on macOS each turn has an autorelease pool ("The budget of the caches" in `notes/graphics.md`).

Timers are in a binary heap (`ape_timers_next.c`); the ones created or executed during `ape_timers_process()` wait in
a list until it ends, so each runs at most once per call. A timer keeping its interval is scheduled from the time it
should have run, not from the time it did. The loop sleeps with a timeout in nanoseconds.

`setTimeout()` and `setInterval()` (`JSGlobal.cpp`) wait as in browsers (2026-12-19): no minimum, but a timer
made by a timer is one deeper (`g_TimerNesting`, per thread) and from the fifth level it waits 4 ms at least; an
interval is one deeper at each call, and waits 1 ms at least (the delay its callback returns to the loop, 0
would end it). They waited 8 ms at least since 2016, so `setTimeout(f, 0)` ran about once per frame at 120 Hz.
`setImmediate()` is a timer of 0 ms, without the minimum: in the order of the calls, and one made by another runs at the next turn.

How late they are, measured on Linux on 2026-12-30 with `performance.now()` (which reads the clock
`ape_timers_process()` samples, where `Date.now()` gives whole milliseconds): 0.14 ms when nothing is drawn, in the
frontend as in the server, and `setInterval(10)` holds 10.00 ms over 100 ticks. A frontend that draws is another
matter, the frame running before the timers in the same turn (`ape_timers_process()` comes after the wake up
callbacks, and on Linux the frame is a timer of the loop itself): with a frame of 3.5 ms a timer is 5 ms late and
`setInterval(10)` misses by 16.9 ms once in twenty, with one of 16.5 ms it is 52 ms late and the interval fires
every 67 ms. That is what issue 22 reports. It isn't vsync, which that issue and `JS_timers.js` said for ten
years: the loop draws 120 frames a second on a screen of 59.95 Hz (`ticks 120 (by the timer 120)` under
`NIDIUM_TRACE_FRAMES=1`: the 8 ms timer of `HandleEvents` paces it, not the screen), and `__GL_SYNC_TO_VBLANK=0`
changes neither the frames nor the lateness. What a timer waits for is the work of the frame, so it is the cost of
a frame that bounds it.

Sockets have `TCP_NODELAY`. A message written in several parts goes between `APE_socket_cork()` and
`APE_socket_uncork()`: it's then one packet and one TLS record (up to 64 kB, more is sent directly).

On Windows (2026-12-25, `ape_event_iocp.c`) the sockets are watched with `ProcessSocketNotifications()`, which gives the readiness of
sockets (as kqueue and epoll) through a completion port: Windows 11. What was found with it: a state that is already true when a socket is registered isn't told
(it's asked with `WSAPoll()` and posted), there is no new edge before what is there was read, and a socket is removed before it's
closed. The port and a high-resolution timer are waited for together: a timer of the loop is 0.2 to 0.5 ms late, where the wait of the port alone
gives 7 to 15 ms.

A socket isn't told that it's writable when nothing changed, where kqueue and epoll often say it with something else. So who marks a
socket `APE_SOCKET_WOULD_BLOCK` for another reason than a full buffer clears it itself: a first write that waits for the TLS handshake
kept what came after it forever (secure WebSockets, fixed 2026-12-25 in `ape_socket_read()`).

## Ending a process

A process never ends with `exit()` nor by returning from `main()` once the JS engine runs:
`Core::Utils::Exit()` (`_exit()` after a flush). `exit()` runs the destructors of the globals while the
threads of the engine wait on its mutexes (with SpiderMonkey, glibc refused to destroy one: every exit crashed
on Linux; V8's platform is never freed either).
