#!/usr/bin/env python3

"""Compare the API reference (docs/api) with what nidium gives to JavaScript.

usage: tools/check_docs.py [--bin bin]

A page of docs/api has a class: each member is a "### name" followed by its signature in TypeScript. This
runs nidium-server and the frontend (window hidden, no sound), lists the members of their classes, and
says what isn't documented, what is documented but doesn't exist, and the members without signature. It
fails when there is any: either document it, or say why it isn't below. docs/api/dom has the classes of the
DOM (src/Embed/dom): a page names the ones it's about ("classes:", its title otherwise), and a class without a
page is in a table or a sentence of one, with its members. Build both products first, an old executable gives wrong answers.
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
|reportError|(request|cancel)IdleCallback|event|crypto|Crypto|CryptoKey|SubtleCrypto"""

# Globals that aren't in the reference
GLOBALS = {
    # what the objects of the reference are the instances of
    "NidiumAudio": "Audio", "NidiumProcess": "process",
    "NidiumDocument": "document", "Console": "console", "Navigator": "navigator", "JSEvent": "Events",
    "localStorage": "Storage", "sessionStorage": "Storage",
    "HTTPServerClientConnection": "HTTPRequest",
    # AudioNode has the members of all of them
    **{"AudioNode" + name: "AudioNode" for name in (
        "Analyser", "Custom", "CustomSource", "Delay", "Frame", "Gain", "Reverb", "Source", "SourceVideo", "StereoEnhancer",
        "Target", "Threaded")},
    # internal, or of every object that has events
    "NML": "internal", "__nidiumPreload": "internal",
    "_onready": "internal", "_onloaded": "internal", "_onbeforelayout": "internal", "_onafterlayout": "internal",
    "clearImmediate": "nothing to clear, setImmediate() gives no id",
}

EVENTS = {"addEventListener", "removeEventListener", "fireEvent", "on", "emit"}

# Members that aren't in the reference (class: names)
UNDOCUMENTED = {
    "AudioContext": {"load"},                                  # throws "Not implemented"
    "console": {"timeStamp"},
    "Events": {"forcePropagation"},                            # does nothing
    # what is about nidium-server, which the documentation leaves out for now
    "process": {"_events", "_eventsCount", "_location", "_maxListeners", "addListener", "eventNames", "getMaxListeners",
                "listenerCount", "listeners", "off", "once", "prependListener", "prependOnceListener", "rawListeners",
                "removeAllListeners", "removeListener", "setMaxListeners",       # an EventEmitter (node:events)
                "workerId", "setSignalHandler", "shutdown"},
    "document": {"readyState"},                          # set by preload.js, for the scripts that look at it
    # the constants of readyState, and what always says the same
    "WebSocket": {"CONNECTING", "OPEN", "CLOSING", "CLOSED", "bufferedAmount", "extensions"},
    "GPU": {"wgslLanguageFeatures"},                           # the one of the specification
    "GPUQueue": {"label", "onSubmittedWorkDone", "submit", "writeBuffer", "writeTexture"},
    # what the display of the DOM asks
    "DisplayNode": {"addSurface", "animate", "getText", "hasBackground", "insets", "keepsWheel", "paintBackground", "paintBox", "paintContent",
                    "setCanvas", "setIntrinsicSize", "stopAnimation", "styleSerial", "timeAnimation", "told"},
    "DisplayTree": {"createHolder", "fontLoaded", "now", "scrollBarOf", "setPicture", "takeChanged", "takeFonts", "takePictures", "takeTransitions"},
    "ctypes": {"CType", "CData", "prototype", "field", "call", "apply", "getRuntime"},
}

# Pages whose small members are named in their text, in a table or in the signature of another one
IN_TEXT = {"ctypes", "process"}

# Members only some builds have (class: names)
BUILD_OPTION = {
    "navigator": {"gpu"}, "__nidium__": {"gpu"},                # WebGPU (NIDIUM_WEBGPU), off on Linux
}

# Objects the reference documents inside the signature of a member, instead of as a class of their own:
# the page and the member whose signature names them, then the objects it describes. Its names are read
# flat, so what nests inside what isn't checked, only that every one of them is documented and exists.
INLINE = {("window", "__nidium__"): ("__nidium__", "__nidium__.profile")}

# Members the probe can't see: they are only on some instances (class: names)
UNSEEN = {
    "AudioNode": {"get", "send"},                              # on the audio thread
    "SocketClientConnection": {"ip", "port"},                    # set when it's connected
    "ctypes": {"isNull", "readString"},                        # of a pointer a function returned
    "CanvasRenderingContext2D": {"font", "resetTransform", "ellipse"},     # added by the DOM
}

# Classes of the reference that aren't classes for JavaScript: the fields of an event, the global of a thread...
NOT_CLASSES = {"HTTPRequest", "Animation"}

# What has the members of a page of the reference, when it isn't what has its title
# The modules of Node.js, by the page that says what they have: each name they export is in its text
NODE = {"node:fs": ["fs", "fs/promises"], "node:path": ["path"], "node:os": ["os"], "node:child_process": ["child_process"],
        "node:events": ["events"], "node:buffer": ["buffer", "string_decoder"], "node:stream": ["stream", "stream/promises"],
        "node:zlib": ["zlib"]}

RUNTIME = {"VM": "module VM", "DB": "module DB", "Events": "JSEvent"}

# Sections of a page that aren't about the members of its class
OTHER_SECTIONS = {"Function", "Events", "Listening", "In the thread", "On the audio thread"}

# The DOM: what isn't in its reference. The classes nidium has anyway, documented elsewhere or by their specification
DOM_OTHERS = re.compile(r"""(GPU.*|WebGL(?!ContextEvent).*|URL|URLSearchParams|TextEncoder|TextDecoder|Crypto|CryptoKey
|SubtleCrypto|DOMException|CloseEvent
|Navigator|MessagePort|MessageChannel|Image|ImageBitmap|Audio|Window|[a-z_].*)\Z""".replace("\n", ""))
# Old names, and what always says the same: there for the libraries that look at them
DOM_LEGACY = {
    "Event": {"initEvent"}, "CustomEvent": {"initCustomEvent"}, "UIEvent": {"initUIEvent"},
    "MouseEvent": {"initMouseEvent"}, "KeyboardEvent": {"initKeyboardEvent"},
    "CompositionEvent": {"initCompositionEvent"},
    "Element": {"slot", "webkitMatchesSelector"},
    "Document": {"compatMode", "characterSet", "charset", "inputEncoding", "contentType", "createCDATASection",
                 "createProcessingInstruction", "domain", "referrer", "cookie", "lastModified", "embeds", "plugins",
                 "currentScript", "designMode", "fullscreenElement", "pictureInPictureElement", "pointerLockElement",
                 "location",
                 # of every node that has children: a document only has <html>
                 "children", "childElementCount", "firstElementChild", "lastElementChild", "append", "prepend",
                 "replaceChildren"},
    "DOMImplementation": {"hasFeature"},
}
# Classes a page names, whose members are the ones of their specification
DOM_NAMED = {"AnimationEvent", "TransitionEvent", "TouchEvent", "Touch", "ProgressEvent", "MessageEvent",
             "HTMLDocument", "XMLDocument", "HTMLAudioElement"}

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
if (globalThis.__nidium__) {
    members["__nidium__.profile"] = all(__nidium__.profile);
}
for (const name of ["VM", "DB"]) {
    const value = (await import(name)).default;
    members[`module ${name}`] = [...names(value), ...(value.prototype ? names(value.prototype) : [])];
}
for (const name of ["fs", "fs/promises", "path", "os", "child_process", "events", "buffer", "string_decoder", "stream", "stream/promises", "zlib"]) {
    members[`node ${name}`] = Object.keys(await import(`node:${name}`)).filter((key) => key != "default" && key[0] != "_");
}
if (globalThis.Canvas) {
    const canvas = new Canvas(10, 10), ctx = canvas.getContext("2d"), dsp = Audio.getContext();

    members.window = globals;
    members.CanvasGradient = all(ctx.createLinearGradient(0, 0, 1, 1));
    members.ImageData = all(ctx.createImageData(2, 2));
    members.AudioContext = all(dsp);
    members.AudioNode = ["source", "custom", "custom-source", "gain", "delay", "analyser", "target"]
        .flatMap((type) => all(dsp.createNode(type, 2, 2)));
}
// The functions of ctypes, and what its types, its values and its libraries have (no ctypes on iOS)
members.ctypes = typeof ctypes == "undefined" ? [] : [...new Set([ctypes,
    ctypes.open(`lib${process.platform == "darwin" ? "System.dylib" : "c.so.6"}`), ctypes.int, ctypes.int.ptr,
    ctypes.int.array(2)].flatMap(all))];
console.log("@@" + JSON.stringify({ globals, members }) + "@@");
setTimeout(() => { globalThis.quit ? quit() : process.exit(0) }, 100);
"""

DOM_PROBE = r"""
const classes = {};
const members = (object) => Object.getOwnPropertyNames(object).filter((name) => name != "constructor");
for (const name of Object.getOwnPropertyNames(globalThis)) {
    const value = globalThis[name];
    if (typeof value != "function" || !value.prototype) continue;
    classes[name] = {
        parent: Object.getPrototypeOf(value).name,
        members: members(value.prototype).concat(members(value).filter((name) => typeof value[name] == "function")),
    };
}
classes.Event.members.push("isTrusted");                  // one per event
const globals = [];
for (let o = globalThis; o && o !== Object.prototype; o = Object.getPrototypeOf(o)) globals.push(...members(o));
console.log("@@" + JSON.stringify({ globals, members: classes }) + "@@");
setTimeout(() => quit(), 100);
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


def frontend_of(directory):
    frontend = os.path.join(directory, "nidium.app", "Contents", "MacOS", "nidium")
    return frontend if os.path.exists(frontend) else os.path.join(directory, "nidium")


def runtime(directory):
    frontend = frontend_of(directory)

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


def dom(directory):
    """The classes of an application that has the DOM: name -> {parent, members}, and its globals"""
    with tempfile.TemporaryDirectory() as tmp:
        for name, content in (("probe.js", DOM_PROBE), ("index.nml", NML.replace(' dom="none"', ""))):
            with open(os.path.join(tmp, name), "w") as f:
                f.write(content)
        answer = probe([frontend_of(directory), os.path.join(tmp, "index.nml"), "-ApplePersistenceIgnoreState", "YES"],
                       tmp)
    return answer["members"], set(answer["globals"])


# --- What the reference has

def member_of(heading):
    """The name of a member, as a heading of the reference writes it"""
    return heading.replace("\\", "").replace("()", "").split(".")[-1]


def reference(problems):
    classes, signatures = {}, {}
    for path in sorted(glob.glob(os.path.join(ROOT, "docs", "api", "*.md"))):
        with open(path) as f:
            text = f.read()
        name = re.search(r"^title: (.+)$", text, re.M).group(1).strip('"')
        for heading, block in re.findall(r"^### ([^\n]+)\n+```ts\n(.*?)^```$", text, re.M | re.S):
            signatures[(name, member_of(heading))] = block
        section, entries = "", set()
        for level, heading, after in re.findall(r"^(##|###) ([^\n]+)\n+(?=([^\n]*))", text, re.M):
            if level == "##":
                section = heading
                continue
            entry = member_of(heading)
            if after != "```ts":
                problems.append("%s.%s: no signature" % (name, entry))
            if section not in OTHER_SECTIONS and not heading.startswith("new ") and heading != "Numbers":
                entries.add(entry)
        classes[name] = entries
        if name in IN_TEXT or name in NODE:
            blocks = re.findall(r"^```ts\n(.*?)^```$", text, re.M | re.S)
            prose = re.sub(r"^```.*?^```$", "", text, flags=re.M | re.S)
            words = re.findall(r"\w+", " ".join(re.findall(r"`([^`]+)`", prose) + blocks))
            UNDOCUMENTED.setdefault(name, set()).update(words)
    return classes, signatures


def check_dom(directory, native, problems):
    classes, names = dom(directory)
    # (what nidium has without the DOM is in the rest of the reference)
    classes = {name: found for name, found in classes.items()
               if name not in native | LANGUAGE | set(GLOBALS) and not DOM_OTHERS.match(name)}
    documented, mentioned = {}, []        # class -> names, [the names in the code of a page]

    for path in sorted(glob.glob(os.path.join(ROOT, "docs", "api", "dom", "*.md"))):
        with open(path) as f:
            text = f.read()
        title = re.search(r"^title: (.+)$", text, re.M).group(1)
        about = re.search(r"^classes: (.+)$", text, re.M)
        about = [] if about and about.group(1) == "none" else (about.group(1) if about else title).split()
        blocks = re.findall(r"^```ts\n(.*?)^```$", text, re.M | re.S)
        entries = set(re.findall(r"^(?:readonly |static )?(\w+)\??[(:]", "".join(blocks), re.M)) - {"addEventListener"}
        prose = re.sub(r"^```.*?^```$", "", text, flags=re.M | re.S)
        words = set(re.findall(r"\w+", " ".join(re.findall(r"`([^`]+)`", prose) + blocks)))
        mentioned.append(words)

        section = ""
        for level, heading, after in re.findall(r"^(##|###) ([^\n]+)\n+(?=([^\n]*))", text, re.M):
            if level == "##":
                section = heading
            elif after != "```ts":
                problems.append("%s.%s: no signature" % (title, heading))
            elif section != "Events" and not heading.startswith("new "):
                entries.add(heading.replace("()", "").split(".")[-1])

        found = set(names) if title == "Window" else set()
        for name in about:
            if name not in classes and name != "Window":
                problems.append("%s: documented, but it doesn't exist" % name)
            while name in classes:
                documented.setdefault(name, set()).update(words)
                found |= set(classes[name]["members"])
                name = classes[name]["parent"]
        if about and title != "EventTarget":
            for entry in sorted(entries - found):
                problems.append("%s.%s: documented, but it doesn't exist" % (title, entry))

    for name, found in sorted(classes.items()):
        if name == "CSSStyleDeclaration":      # the properties of CSS
            continue
        pages = [words for words in mentioned if name in words]
        if not pages and name not in documented:
            problems.append("%s: not documented" % name)
            continue
        known = set().union(*pages, documented.get(name, set()), DOM_LEGACY.get(name, set()))
        if name not in DOM_NAMED:
            for entry in sorted(set(found["members"]) - known):
                if not re.match(r"on[a-z]+\Z|[A-Z_]+\Z|toString\Z", entry):       # the handlers, the constants
                    problems.append("%s.%s: not documented" % (name, entry))
    return len(classes)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--bin", default=os.path.join(ROOT, "bin"), help="directory of the executables")
    options = parser.parse_args()

    names, members = runtime(os.path.abspath(options.bin))
    standard = re.compile("(" + STANDARD.replace("\n", "") + r")\Z")
    problems = []
    documented, signatures = reference(problems)

    for name, entries in sorted(documented.items()):
        if name in NOT_CLASSES or name == "Globals" or standard.match(name) and name not in ("navigator", "ctypes"):
            continue
        if name in NODE:
            for module in NODE[name]:
                for entry in sorted(members["node " + module] - UNDOCUMENTED[name]):
                    if re.sub(r"Sync$", "", entry) not in UNDOCUMENTED[name]:      # (the text says that they exist)
                        problems.append("%s.%s: not documented" % (name, entry))
            continue
        found = members.get(RUNTIME.get(name, name))
        if found is None:
            problems.append("%s: documented, but it doesn't exist" % name)
            continue
        found = found - EVENTS
        for entry in sorted(entries - found - UNSEEN.get(name, set()) - BUILD_OPTION.get(name, set())):
            problems.append("%s.%s: documented, but it doesn't exist" % (name, entry))
        if name not in ("window", "navigator"):    # the members of the window are globals, below
            for entry in sorted(found - entries - UNDOCUMENTED.get(name, set())):
                problems.append("%s.%s: not documented" % (name, entry))

    # The objects a signature describes instead of a page: the window has __nidium__, which has profile
    for (page, member), probed in sorted(INLINE.items()):
        # (its first line is the member itself)
        named = set(re.findall(r"^\s*(?:readonly )?(\w+)\??[:(]", signatures[(page, member)], re.M)) - {member}
        found = set()
        for name in probed:
            if name not in members:
                problems.append("%s: documented, but it doesn't exist" % name)
                continue
            found |= members[name]
            for entry in sorted(members[name] - named):
                problems.append("%s.%s: not documented" % (name, entry))
        for entry in sorted(named - found - BUILD_OPTION.get(member, set())):
            problems.append("%s.%s: documented, but it doesn't exist" % (member, entry))

    known = documented["Globals"] | documented["window"] | set(documented) | set(GLOBALS) | EVENTS | {"module"}
    for name in sorted(names - known):
        if not standard.match(name):
            problems.append("%s: not documented" % name)
    for name in sorted(documented["Globals"] - names):
        problems.append("%s: documented, but it doesn't exist" % name)

    count = check_dom(os.path.abspath(options.bin), {name for name in names if not standard.match(name)}, problems)

    print("\n".join(problems)
          or "The reference has what nidium has: %d classes, and %d of the DOM." % (len(documented), count))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
