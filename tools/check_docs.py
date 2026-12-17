#!/usr/bin/env python3

"""Compare the API reference (docs/api) with what nidium gives to JavaScript.

usage: tools/check_docs.py [--bin bin]

A page of docs/api has a class: each member is a "### name" followed by its signature in TypeScript. This
runs nidium-server and the frontend (window hidden, no sound), lists the members of their classes, and
says what isn't documented, what is documented but doesn't exist, and the members without signature. It
fails when there is any: either document it, or say why it isn't below. Build both products first, an old executable gives wrong answers.
"""

import argparse
import glob
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# --- What isn't checked, and why

# The specifications of the web are their documentation
STANDARD = r"""(GPU|WebGL).*|URL|URLSearchParams|TextEncoder|TextDecoder|Temporal|ctypes|performance|navigator
|AbortController|AbortSignal|DOMException|EventTarget|Message(Channel|Event|Port)|DataTransfer|Touch|.*Event
|reportError|(request|cancel)IdleCallback|event"""

# Globals that aren't in the reference
GLOBALS = {
    # what the objects of the reference are the instances of
    "NidiumAudio": "Audio", "NidiumFS": "fs", "NidiumDebug": "Debug", "NidiumProcess": "process",
    "NidiumDocument": "document", "Console": "console", "Navigator": "navigator", "JSEvent": "Events",
    "HTTPServerClientConnection": "HTTPRequest",
    # AudioNode has the members of all of them
    **{"AudioNode" + name: "AudioNode" for name in (
        "Custom", "CustomSource", "Delay", "Frame", "Gain", "Reverb", "Source", "SourceVideo", "StereoEnhancer",
        "Target", "Threaded")},
    # internal, or of every object that has events
    "NML": "internal", "Stylo": "internal", "StyloNode": "internal", "__nidiumPreload": "internal",
    "_onready": "internal", "_onloaded": "internal", "_onbeforelayout": "internal", "_onafterlayout": "internal",
    "clearImmediate": "nothing to clear, setImmediate() gives no id",
}

EVENTS = {"addEventListener", "removeEventListener", "fireEvent", "on", "emit"}

# Members that aren't in the reference (class: names)
UNDOCUMENTED = {
    "AudioContext": {"load"},                                  # throws "Not implemented"
    "CanvasRenderingContext2D": {"shadow", "onerror"},         # do nothing
    "console": {"lazylog", "timeStamp"},
    # what is about nidium-server, which the documentation leaves out for now
    "process": {"workerId", "setSignalHandler", "shutdown"},
    "document": {"readyState"},                          # set by preload.js, for the scripts that look at it
    "GPU": {"wgslLanguageFeatures"},                           # the one of the specification
    "GPUQueue": {"label", "onSubmittedWorkDone", "submit", "writeBuffer", "writeTexture"},
    # what the display of the DOM asks
    "DisplayNode": {"itemOf", "needsScript", "placeAtom", "setCanvas", "setIntrinsicSize", "styleSerial"},
    "DisplayTree": {"takeChanged"},
}

# Members the probe can't see: they are only on some instances (class: names)
UNSEEN = {
    "AudioNode": {"get", "send"},                              # on the audio thread
    "SocketClientConnection": {"ip"},                          # set when it's connected
    "CanvasRenderingContext2D": {"font", "resetTransform", "ellipse"},     # added by the DOM
}

# Classes of the reference that aren't classes for JavaScript: the fields of an event, the global of a thread...
NOT_CLASSES = {"HTTPRequest"}

# What has the members of a page of the reference, when it isn't what has its title
RUNTIME = {"VM": "module VM", "OS": "module OS", "DB": "module DB", "Events": "JSEvent"}

# Sections of a page that aren't about the members of its class
OTHER_SECTIONS = {"Events", "Listening", "In the thread", "On the audio thread"}

# --- What nidium has

PROBE = r"""
const skip = new Set(["constructor", "toString"]);
const ofFunctions = new Set(["length", "name", "prototype", "arguments", "caller"]);
const names = (object) => Object.getOwnPropertyNames(object)
    .filter((name) => !skip.has(name) && !(typeof object == "function" && ofFunctions.has(name)));
const all = (object) => {
    const found = new Set();
    for (let o = object; o && o !== Object.prototype && o !== Function.prototype; o = Object.getPrototypeOf(o)) {
        names(o).forEach((name) => found.add(name));
    }
    return [...found];
};
const members = {};
const globals = names(globalThis);

for (const name of globals) {
    const value = globalThis[name];
    if (value === globalThis || value === null) continue;
    if (typeof value == "function") members[name] = [...names(value), ...(value.prototype ? names(value.prototype) : [])];
    else if (typeof value == "object") members[name] = all(value);
}
for (const name of ["OS", "VM", "DB"]) {
    const value = (await import(name)).default;
    members[`module ${name}`] = [...names(value), ...(value.prototype ? names(value.prototype) : [])];
}
if (globalThis.Canvas) {
    const canvas = new Canvas(10, 10), ctx = canvas.getContext("2d"), dsp = Audio.getContext();

    members.window = globals;
    members.CanvasGradient = all(ctx.createLinearGradient(0, 0, 1, 1));
    members.ImageData = all(ctx.createImageData(2, 2));
    members.AudioContext = all(dsp);
    members.AudioNode = ["source", "custom", "custom-source", "gain", "delay", "target"]
        .flatMap((type) => all(dsp.createNode(type, 2, 2)));
}
console.log("@@" + JSON.stringify({ globals, members }) + "@@");
setTimeout(() => { globalThis.quit ? quit() : process.exit(0) }, 100);
"""

NML = """<application dom="none">
<meta><title>check_docs</title><viewport>200x200</viewport></meta>
<assets><script type="module" src="probe.js"></script></assets>
</application>"""

# What the engine has, not nidium
LANGUAGE = set("""Object Function Array Number parseFloat parseInt Infinity NaN undefined Boolean String Symbol Date
Promise RegExp Error AggregateError EvalError RangeError ReferenceError SyntaxError TypeError URIError InternalError
JSON Math Intl ArrayBuffer Uint8Array Int8Array Uint16Array Int16Array Uint32Array Int32Array Float16Array
Float32Array Float64Array Uint8ClampedArray BigUint64Array BigInt64Array DataView Map BigInt Set WeakMap WeakSet
WeakRef Proxy Reflect FinalizationRegistry Iterator AsyncIterator SharedArrayBuffer Atomics WebAssembly globalThis
decodeURI decodeURIComponent encodeURI encodeURIComponent escape unescape eval isFinite isNaN SuppressedError
DisposableStack AsyncDisposableStack uneval""".split())


def probe(command, cwd):
    env = dict(os.environ, NIDIUM_HIDDEN_WINDOW="1", NIDIUM_MUTE="1")
    out = b""
    try:
        out = subprocess.run(command, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             timeout=30).stdout
    except subprocess.TimeoutExpired as e:
        out = e.stdout or b""
    found = re.search(r"@@(\{.*\})@@", out.decode("utf-8", "replace"), re.S)
    if not found:
        sys.exit("No answer from %s:\n%s" % (command[0], out.decode("utf-8", "replace")[-2000:]))
    return json.loads(found.group(1))


def runtime(directory):
    frontend = os.path.join(directory, "nidium.app", "Contents", "MacOS", "nidium")
    if not os.path.exists(frontend):
        frontend = os.path.join(directory, "nidium")

    with tempfile.TemporaryDirectory() as tmp:
        for name, content in (("probe.js", PROBE), ("index.nml", NML)):
            with open(os.path.join(tmp, name), "w") as f:
                f.write(content)
        answers = [
            probe([os.path.join(directory, "nidium-server"), os.path.join(tmp, "probe.js")], tmp),
            probe([frontend, os.path.join(tmp, "index.nml"), "-ApplePersistenceIgnoreState", "YES"], tmp)]

    names, members = set(), {}
    for answer in answers:
        names.update(answer["globals"])
        for name, found in answer["members"].items():
            members.setdefault(name, set()).update(found)
    return names - LANGUAGE, members


# --- What the reference has

def reference(problems):
    classes = {}
    for path in sorted(glob.glob(os.path.join(ROOT, "docs", "api", "*.md"))):
        with open(path) as f:
            text = f.read()
        name = re.search(r"^title: (.+)$", text, re.M).group(1)
        section, entries = "", set()
        for level, heading, after in re.findall(r"^(##|###) ([^\n]+)\n+(?=([^\n]*))", text, re.M):
            if level == "##":
                section = heading
                continue
            entry = heading.replace("\\", "").replace("()", "").split(".")[-1]
            if after != "```ts":
                problems.append("%s.%s: no signature" % (name, entry))
            if section not in OTHER_SECTIONS and not heading.startswith("new "):
                entries.add(entry)
        classes[name] = entries
    return classes


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--bin", default=os.path.join(ROOT, "bin"), help="directory of the executables")
    options = parser.parse_args()

    names, members = runtime(os.path.abspath(options.bin))
    standard = re.compile("(" + STANDARD.replace("\n", "") + r")\Z")
    problems = []
    documented = reference(problems)

    for name, entries in sorted(documented.items()):
        if name in NOT_CLASSES or name == "Globals" or standard.match(name) and name != "navigator":
            continue
        found = members.get(RUNTIME.get(name, name))
        if found is None:
            problems.append("%s: documented, but it doesn't exist" % name)
            continue
        found = found - EVENTS
        for entry in sorted(entries - found - UNSEEN.get(name, set())):
            problems.append("%s.%s: documented, but it doesn't exist" % (name, entry))
        if name not in ("window", "navigator"):    # the members of the window are globals, below
            for entry in sorted(found - entries - UNDOCUMENTED.get(name, set())):
                problems.append("%s.%s: not documented" % (name, entry))

    known = documented["Globals"] | documented["window"] | set(documented) | set(GLOBALS) | EVENTS | {"module"}
    for name in sorted(names - known):
        if not standard.match(name):
            problems.append("%s: not documented" % name)
    for name in sorted(documented["Globals"] - names):
        problems.append("%s: documented, but it doesn't exist" % name)

    print("\n".join(problems) or "The reference has what nidium has: %d classes." % len(documented))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
