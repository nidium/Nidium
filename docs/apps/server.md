# nidium-server

`nidium-server` is the headless product of nidium: it runs JavaScript files without a window, with the same
engine, event loop, modules, files and network as the frontend, and nothing graphical. This file covers how to run
it (scripts, ES modules, the REPL), its worker processes, signals and exit codes, daemon mode, what it has and
lacks compared to the frontend, and a small HTTP service.

- [Running](#running)
- [Options](#options)
- [The REPL](#the-repl)
- [Workers](#workers)
- [Signals and exit codes](#signals-and-exit-codes)
- [Daemon mode](#daemon-mode)
- [Logging](#logging)
- [What the server has](#what-the-server-has)
- [Example: a JSON service](#example-a-json-service)
- [Pitfalls](#pitfalls)

## Running

```sh
./bin/nidium-server app.js                 # a script: an ES module (main.mjs too)
./bin/nidium-server app.js --port 8080     # arguments for the script: process.argv
./bin/nidium-server                        # no script: the REPL
```

On Linux the executable is `bin-linux/nidium-server` (or `bin/nidium-server` in a build made on Linux).

- The file is loaded as an ES module, whatever its extension (`.js` or `.mjs`): static `import`, `import()`,
  top-level `await`, strict mode. There is no `require()`; the modules of nidium are imported by their name
  (`import DB from "DB"`). See [native/system.md](native/system.md#modules). `load()` still runs a classic
  script in the global scope.
- `import` is relative to the importing file. The other relative paths (`File`, `DB`, `fs`...) are relative to
  the **current directory** of the process, not to the directory of the script: start the server from the
  directory of the application, or build paths from `import.meta.dirname`.
- The process **doesn't end when the script ends**: the event loop keeps running, as a server should, even if
  nothing is scheduled. A script that does a job and finishes must call `process.exit(code)`.
- An uncaught exception, or a syntax error in the script, is printed and the process keeps running.
- The options of `nidium-server` come before the script; everything after the script goes to it
  (`process.argv` is `["app.js", "--port", "8080"]`).

## Options

| Option | |
|---|---|
| `-s`, `--strict` | runs the classic scripts (`load()`) in strict mode too; the script given is a module, always strict |
| `-i`, `--interactive` | starts the REPL after the script (in worker 1 only) |
| `-w N`, `--workers N` | runs N worker processes (1 by default, 64 at most), see [Workers](#workers) |
| `-d`, `--daemon` | detaches from the terminal; needs a script |
| `-n NAME`, `--name NAME` | the name in the process title: `Nidium-Server:<NAME> (worker 1)` in `ps` |
| `-h`, `--help` | the usage |

## The REPL

Started when no script is given, or with `-i` after the script. The prompt is `nidium> ` (`... ` while an
expression continues on the next line); each line is evaluated in the global scope and its result printed.
The script is a module: what it declares isn't in the global scope, so put on `globalThis` what the REPL should
reach. `import()` works in the REPL (`import("OS").then((m) => console.log(m.platform))`), `await` at the top of
a line doesn't. The history is kept in `~/.nidium-repl-history`. Ctrl-C twice exits.

## Workers

The main process doesn't run JavaScript: it forks the workers and watches them. Each worker is a separate process
that runs the whole script, with its own memory: nothing is shared between workers but what they exchange
through the network or files. `process.workerId` is 1, 2, ... N.

To serve one port with several workers, every worker listens on it with `reusePort`:

```javascript
const server = new HTTPServer("0.0.0.0", 8080, { reusePort: true });
server.onrequest = (req, res) => res.end("served by worker " + process.workerId + "\n");
```

Without `reusePort`, only the first worker to listen gets the port and the others throw. Only `HTTPServer` has
this option: `Socket.listen()` and `WebSocketServer` can't share a port, so run them in one worker
(`if (process.workerId == 1)`) or on one port per worker. On Linux the kernel spreads the connections over the
workers; on macOS one of them gets all of them.

A worker that crashes (killed by a signal: a segmentation fault, an abort) is started again: at once the first
time, then after 1, 2, 4, 8 and 16 seconds at most if it keeps crashing within 30 seconds of the previous crash.
`[Crash] Worker N has crashed` is printed on stderr. A worker that exits normally (`process.exit()`) isn't
restarted: see below.

Each worker also checks every second that the main process is alive, and ends if it isn't.

When debugging, the forks get in the way (a debugger follows hundreds of processes, a crash is restarted): a
build configured with `-DNIDIUM_SERVER_NO_FORK=ON` runs the JavaScript in the main process.

## Signals and exit codes

- SIGINT, SIGTERM and SIGQUIT received by the main process are sent to every worker.
- In a worker, the signal stops the event loop, then calls the function given to `process.setSignalHandler()`,
  if any. If it returns `false`, the loop starts again and the worker keeps running; otherwise the worker ends.
- A worker that ends because its loop stopped (a signal, `process.shutdown()`) exits with the code **1**.
- `process.exit(code)` ends the worker at once with that code, and the main process then **exits with the same
  code, whatever the other workers do**: they notice within a second and end too. So `process.exit()` in one
  worker stops the whole server.

```javascript
// Graceful shutdown: finish what is running, then exit
let stopping = false;
process.setSignalHandler(() => {
    if (stopping) return true;              // second signal: end now
    stopping = true;
    closeEverything(() => process.exit(0));
    return false;                           // keep the loop running meanwhile
});
```

## Daemon mode

`-d` forks into the background (double fork, `setsid`, SIGHUP ignored) and the terminal gets its prompt back.
The REPL is disabled. Standard output isn't redirected: send it to a file yourself
(`./bin/nidium-server -d app.js > app.log 2>&1`). There is no pid file option: use `--name` to find the
processes, or let a supervisor (systemd, launchd) run it in the foreground instead, which is usually better.

## Logging

`console.log()`, `console.error()` and the other `console` functions write to **stdout**, line by line, and so do
the messages of nidium itself (`[ERROR:File] ...`, uncaught exceptions). Only the crash messages of the main
process go to stderr. stdout is line-buffered even when it isn't a terminal, so nothing is lost when a worker
crashes. With several workers, their lines are interleaved: prefix them with `process.workerId`.

## What the server has

The same JavaScript as the frontend: the language, timers, web globals, `console`, `process`, modules and npm
packages, `Thread`, `VM`, `DB`, `OS` ([native/system.md](native/system.md)); `File`, `fs`, `Stream`
([native/files.md](native/files.md)); `Socket`, `HTTP`, `HTTPServer`, `WebSocket`, `WebSocketServer`
([native/network.md](native/network.md)).

What it doesn't have:

- Anything graphical or multimedia: no `window`, `document`, `Canvas`, `Image`, `Paragraph`, WebGL, WebGPU,
  `Video`, `Audio`, `requestAnimationFrame()`, no DOM, no NML files.
- The schemes of the frontend: no `embed://`, `private://`, `user://`, `system://`. Paths are paths of the system
  (the root is `/`), relative to the current directory.
- `OS.language`, `DOMException` (errors that are `DOMException`s in the frontend are `TypeError`s here),
  `process.env.NODE_ENV` set by default (set it in the environment for packages that read it).
- An `HTTP` response of type `image/*` is an `ArrayBuffer`, not an `Image`.

The worker raises its limit of open files to 64000 and ignores SIGPIPE (a write to a closed socket is an error
of the socket, not the end of the process).

## Example: a JSON service

```javascript
// notes.js: ./bin/nidium-server notes.js 8080
import DB from "DB";

const port = Number(process.argv[1] || 8080);
const db = new DB(import.meta.dirname + "/notes-db");   // a directory next to the script

const server = new HTTPServer("0.0.0.0", port);

function json(res, status, value) {
    res.writeHead(status, { "Content-Type": "application/json" });
    res.end(JSON.stringify(value));
}

server.onrequest = (req, res) => {
    const url = new URL(req.url, "http://localhost");
    const id = url.pathname.slice("/notes/".length);

    if (!url.pathname.startsWith("/notes/") || !id) {
        return json(res, 404, { error: "not found" });
    }
    if (req.method == "GET") {
        const note = db.get(id);
        return note === undefined ? json(res, 404, { error: "no such note" }) : json(res, 200, note);
    }
    if (req.method == "POST") {                         // PUT bodies aren't given to JS: use POST
        let note;
        try { note = JSON.parse(req.data); } catch (e) { return json(res, 400, { error: "invalid JSON" }); }
        db.set(id, note);
        return json(res, 200, { ok: true });
    }
    json(res, 405, { error: "method not allowed" });
};

process.setSignalHandler(() => {
    db.close();
    return true;
});

console.log("listening on", port);
```

```sh
curl -X POST -d '{"text":"hello"}' http://127.0.0.1:8080/notes/1
curl http://127.0.0.1:8080/notes/1
```

## Pitfalls

- The process never ends by itself: call `process.exit()` at the end of a one-shot script.
- `process.exit()` in any worker ends the whole server with that code.
- After SIGTERM the exit code is 1, not 0.
- Paths are relative to where the server was started, not to the script.
- Only `HTTPServer` can share a port between workers (`reusePort: true`); each worker runs the whole script, so
  code that must run once (a migration, a timer that writes a file) needs `if (process.workerId == 1)`.
- `HTTPServer` gives no body for PUT and calls DELETE `"UNKOWN"`; see [native/network.md](native/network.md#httpserver).
- There is no HTTPS server: put a reverse proxy (nginx, Caddy) in front for TLS.
