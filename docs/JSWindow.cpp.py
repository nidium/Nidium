# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The guide is docs/apps/native/window.md

from dokumentor import *

NamespaceDoc( "Window", """The window of the application, which is also the global object: `window.setSize()` is `setSize()`.

It is not possible to create an instance of this class, `window` is already available. In an application with the DOM (the default) it's a `Window` of the web too: the keys, the text and the mouse arrive there as DOM events, and the functions whose name starts with `_on` belong to the DOM.""",
    SeesDocs( "global|global.window|NidiumDocument|Canvas" ),
    [ExampleDoc("""window.title = "Notes";
window.setSize(900, 600);
window.center();""")],
    products=["Frontend"]
)

EVENTS = "global.window|Window|WindowEvent|keyEvent|TextInputEvent|MouseEvent|NMLEvent"

NamespaceDoc( "MouseEvent", "Class that describes mouse events.", SeesDocs( EVENTS ), NO_Examples )
NamespaceDoc( "WindowEvent", "Class that describes window events.", SeesDocs( EVENTS ), NO_Examples, section="Window" )
NamespaceDoc( "TextInputEvent", "Class that describes textinput events.", SeesDocs( EVENTS ), NO_Examples )
NamespaceDoc( "keyEvent", "Class that describes key events.", SeesDocs( EVENTS ), NO_Examples )
NamespaceDoc( "NMLEvent", "Class that describes events.", SeesDocs( EVENTS ), NO_Examples )

def Event(fields):
    return [ ParamDoc( "event", "What happened", ObjectDoc(fields), NO_Default, IS_Obligated ) ]

# {{{ Life of the window

EventDoc( "Window.ready", "Event fired when the layout of the application is ready: what scripts add to the window can be added from there.",
    SeesDocs( "Window._onbeforeclose" ),
    [ExampleDoc("""window.addEventListener("ready", () => console.log("ready"));""")],
    NO_Params
)

EventDoc( "Window._onbeforeclose", "Function that is called when the user closes the window or quits. Return `false` to stay open.",
    SeesDocs( "Window.quit|Window.close" ),
    [ExampleDoc("""window._onbeforeclose = () => {
    return saved;     // false: the window stays open
};""")],
    NO_Params
)

EventDoc( "Window._onassetready", "Function that is called when an asset of the application is loaded.",
    SeesDocs( "Window.ready" ),
    NO_Examples,
    Event([("data", "What was loaded", "string"),
           ("tag", "Name of its tag in `<assets>`", "string"),
           ("id", "Its id", "string")])
)

EventDoc( "Window._onfocus", "Function that is called when the window becomes the active one.",
    SeesDocs( "Window._onblur" ), NO_Examples, NO_Params )

EventDoc( "Window._onblur", "Function that is called when the window stops being the active one.",
    SeesDocs( "Window._onfocus" ), NO_Examples, NO_Params )

EventDoc( "Window._onbeforelayout", """Function that is called by each frame, after the `requestAnimationFrame()` callbacks and before the layout, for code that places canvases.

The DOM has its own there: don't replace it in an application that has the DOM.""",
    SeesDocs( "Window._onafterlayout|Window.requestAnimationFrame" ), NO_Examples, NO_Params )

EventDoc( "Window._onafterlayout", """Function that is called by each frame, after the layout. Return `true` to have the layout computed again (4 times at most per frame).

The DOM has its own there: don't replace it in an application that has the DOM.""",
    SeesDocs( "Window._onbeforelayout|Window.requestAnimationFrame" ), NO_Examples, NO_Params )

# }}}
# {{{ Keyboard and text

KEYS = "Window.keydown|Window.keyup|Window.keypress|Window._ontextinput|Window._ontextedit"

for name, when in [ ("keydown", "pressed"), ("keyup", "released") ]:
    EventDoc( "Window." + name, "Event fired when a key is " + when + ". `window._on" + name + "` is called too, with the same fields.\n\nIt's about the key, not what it types: see `Window.keypress` and `Window._ontextinput` for the text.",
        SeesDocs( KEYS ),
        [ExampleDoc("""window.addEventListener(\"""" + name + """\", (e) => {
    if (e.keyCode == 13) console.log("Enter");
});""")],
        Event([ ("keyCode", "The `keyCode` of the DOM: 65 to 90 for the letters, 13 for Enter, 37 to 40 for the arrows...", "integer"),
                ("location", "1 for the left modifiers, 2 for the right ones, 3 for the numeric keypad, 0 otherwise", "integer"),
                ("altKey", "Alt is held", "boolean"),
                ("ctrlKey", "Ctrl is held", "boolean"),
                ("shiftKey", "Shift is held", "boolean"),
                ("metaKey", "Meta (Cmd) is held", "boolean"),
                ("spaceKey", "It's the space bar", "boolean"),
                ("repeat", "The key is held and repeats", "boolean") ])
    )

EventDoc( "Window.keypress", "Event fired when the keyboard types some text, after its layout, the dead keys and the input methods.",
    SeesDocs( KEYS ), NO_Examples,
    Event([ ("char", "The text: a character or more", "string") ])
)

EventDoc( "Window._ontextinput", "Function that is called when the keyboard types some text.",
    SeesDocs( KEYS ),
    [ExampleDoc("""let text = "";
window._ontextinput = (e) => { text += e.val; };""")],
    Event([("val", "The text", "string")])
)

EventDoc( "Window._ontextedit", """Function that is called while a text is composed: after a dead key (the accent that waits for its letter), or with an input method (Japanese, Chinese...).

The text isn't typed yet: it replaces the one of the previous call, and an empty text ends the composition. What is typed in the end comes in `_ontextinput`.""",
    SeesDocs( "Window._ontextinput|Window.setTextInputArea" ), NO_Examples,
    Event([("val", "The text being composed, empty when the composition ends", "string"),
           ("start", "Where the caret is in this text, in characters", "integer"),
           ("length", "How many characters are selected after it, -1 when it isn't known", "integer")])
)

# }}}
# {{{ Mouse and files

MOUSE = "Window._onmousemove|Window._onmousedown|Window._onmouseup|Window._onmousewheel|Window._onmouseleave|Canvas.mousedown"
POSITION = [ ("x", "Horizontal position in the window", "integer"),
             ("y", "Vertical position in the window", "integer"),
             ("clientX", "The same as `x`", "integer"),
             ("clientY", "The same as `y`", "integer") ]

EventDoc( "Window._onmousemove", "Function that is called when the mouse moves over the window.",
    SeesDocs( MOUSE ), NO_Examples,
    Event(POSITION + [ ("xrel", "Horizontal distance from the previous position", "integer"),
                       ("yrel", "Vertical distance from the previous position", "integer") ])
)

for name, when in [ ("_onmousedown", "pressed"), ("_onmouseup", "released") ]:
    EventDoc( "Window." + name, "Function that is called when a button of the mouse is " + when + ".",
        SeesDocs( MOUSE ), NO_Examples,
        Event(POSITION + [ ("which", "The button: 1 left, 2 middle, 3 right", "integer") ])
    )

EventDoc( "Window._onmousewheel", "Function that is called when the wheel or the trackpad scrolls.",
    SeesDocs( MOUSE + "|Window.scrollWheel" ), NO_Examples,
    Event([("xrel", "Horizontal distance in points, positive to the left", "float"),
           ("yrel", "Vertical distance in points, positive away from the user", "float"),
           ("x", "Horizontal position of the mouse", "integer"),
           ("y", "Vertical position of the mouse", "integer")])
)

EventDoc( "Window._onmouseleave", "Function that is called when the mouse leaves the window: no mouse event comes until it's back.",
    SeesDocs( MOUSE ), NO_Examples, NO_Params )

FILES = "Window._onFileDragEnter|Window._onFileDrag|Window._onFileDrop|Window._onFileDragLeave"

for name, description in [
    ("_onFileDragEnter", "Function that is called when files are dragged into the window (macOS). Return `true` to accept them."),
    ("_onFileDrag", "Function that is called while files are dragged over the window (macOS). Return `true` to keep accepting them: without this function the drop is refused."),
    ("_onFileDrop", "Function that is called when files are dropped on the window (macOS). Return `true` when it's handled."),
    ("_onFileDragLeave", "Function that is called when the files that were dragged leave the window (macOS)."),
]:
    EventDoc( "Window." + name, description,
        SeesDocs( FILES ),
        [ExampleDoc("""window._onFileDragEnter = () => true;
window._onFileDrag = () => true;
window._onFileDrop = (e) => {
    for (const file of e.files) console.log(file.filename);
    return true;
};""")] if name == "_onFileDrop" else NO_Examples,
        Event(POSITION + [ ("files", "The files", "[File]") ])
    )

EventDoc( "Window._onsystemtrayclick", "Function that is called when an item of the menu given to `setSystemTray()` is chosen.",
    SeesDocs( "Window.setSystemTray" ), NO_Examples,
    Event([("id", "The id of the item", "string")])
)

# }}}
# {{{ Properties

SIZE = "Window.setSize|Window.setFrame|Window.setPosition|Window.center|Window.setFullscreen"

for name, typed, description in [
    ("innerWidth", "integer", "Width of the content of the window, in points. Setting it resizes the window."),
    ("innerHeight", "integer", "Height of the content of the window, in points. Setting it resizes the window."),
    ("outerWidth", "integer", "The same as `innerWidth`."),
    ("outerHeight", "integer", "The same as `innerHeight`."),
    ("left", "integer", "Horizontal position of the window on the screen. Setting it moves the window."),
    ("top", "integer", "Vertical position of the window on the screen. Setting it moves the window."),
    ("title", "string", "Title of the window."),
]:
    FieldDoc( "Window." + name, description, SeesDocs( SIZE ), NO_Examples,
        IS_Static, IS_Public, IS_ReadWrite, typed, NO_Default )

FieldDoc( "Window.devicePixelRatio", "How many pixels of the display a point is: 2 on a Retina display.",
    SeesDocs( "Canvas.setSurfaceSize" ), NO_Examples,
    IS_Static, IS_Public, IS_Readonly, "float", NO_Default )

# }}}
# {{{ Size and place

FunctionDoc( "Window.setSize", "Resizes the window.",
    SeesDocs( SIZE ), NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "width", "Width in points", "integer", NO_Default, IS_Obligated ),
     ParamDoc( "height", "Height in points", "integer", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "Window.setFrame", "Moves and resizes the window.",
    SeesDocs( SIZE ),
    [ExampleDoc("""window.setFrame("center", "center", 900, 600);""")],
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "x", "Left of the window on the screen, or `\"center\"`", "integer|string", NO_Default, IS_Obligated ),
      ParamDoc( "y", "Top of the window on the screen, or `\"center\"`", "integer|string", NO_Default, IS_Obligated ),
      ParamDoc( "width", "Width in points", "integer", NO_Default, IS_Obligated ),
      ParamDoc( "height", "Height in points", "integer", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "Window.setPosition", "Moves the window. `null` leaves an axis as it is.",
    SeesDocs( SIZE ), NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "x", "Left of the window on the screen", "integer", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Top of the window on the screen", "integer", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "Window.center", "Puts the window in the center of the screen.",
    SeesDocs( SIZE ), NO_Examples,
    IS_Static, IS_Public, IS_Fast, NO_Params, NO_Returns )

FunctionDoc( "Window.setFullscreen", "Gives the window the whole display, or brings it back to what it was. Its size changes a moment later, as for any resize.",
    SeesDocs( "Window.isFullscreen|Window.setSize" ), NO_Examples,
    IS_Static, IS_Public, IS_Slow,
    [ParamDoc( "fullscreen", "true for the whole display", "boolean", NO_Default, IS_Obligated )],
    NO_Returns
)

FunctionDoc( "Window.isFullscreen", "Whether the window has the whole display.",
    SeesDocs( "Window.setFullscreen" ), NO_Examples,
    IS_Static, IS_Public, IS_Fast, NO_Params,
    ReturnDoc( "true when it does", "boolean" ) )

FunctionDoc( "Window.open", "Shows the window again after `close()`.",
    SeesDocs( "Window.close|Window.quit" ), NO_Examples,
    IS_Static, IS_Public, IS_Slow, NO_Params, NO_Returns )

FunctionDoc( "Window.close", "Hides the window. The application keeps running: `quit()` ends it.",
    SeesDocs( "Window.open|Window.quit" ), NO_Examples,
    IS_Static, IS_Public, IS_Slow, NO_Params, NO_Returns )

FunctionDoc( "Window.quit", "Ends the application, once the current script returns.",
    SeesDocs( "Window.close|NidiumProcess.exit|Window._onbeforeclose" ), NO_Examples,
    IS_Static, IS_Public, IS_Slow, NO_Params, NO_Returns )

# }}}
# {{{ Frames

FunctionDoc( "Window.requestAnimationFrame", """Calls a function at the start of the next frame.

Frames follow the refresh rate of the display. An application that has nothing to draw doesn't get any: a callback that always asks for the next frame keeps the application drawing. The callbacks of a frame are called in the order they were registered.""",
    SeesDocs( "Window.cancelAnimationFrame|global.performance" ),
    [ExampleDoc("""let start;
requestAnimationFrame(function step(time) {
    start ??= time;
    canvas.left = Math.min((time - start) / 5, 200);
    if (canvas.left < 200) requestAnimationFrame(step);     // stops when it has nothing left to move
});""")],
    IS_Static, IS_Public, IS_Fast,
    [ CallbackDoc( "fn", "The function", [ParamDoc( "timestamp", "Time of the frame in milliseconds (with decimals), on the clock of `performance.now()`. On macOS it is the time the frame will be displayed at", "float", NO_Default, IS_Obligated ) ] ) ],
    ReturnDoc( "An identifier for `cancelAnimationFrame()`", "integer" )
)

FunctionDoc( "Window.cancelAnimationFrame", "Cancels a callback registered with `requestAnimationFrame()` that wasn't called yet.",
    SeesDocs( "Window.requestAnimationFrame" ), NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "id", "What `requestAnimationFrame()` returned", "integer", NO_Default, IS_Obligated ) ],
    NO_Returns
)

# }}}
# {{{ System

SYSTEM = "Window.openFileDialog|Window.openDirDialog|Window.alert|Window.notify|Window.openURL|Window.exec|Window.setSystemTray"

FunctionDoc( "Window.openFileDialog", "Lets the user pick files.",
    SeesDocs( SYSTEM ),
    [ExampleDoc("""window.openFileDialog(["png", "jpg"], (files) => {
    for (const file of files) console.log(file.filename);
});""", run_code=False)],
    IS_Static, IS_Public, IS_Slow,
    [ ParamDoc( "types", "The extensions that can be picked, or null for all", "[string]", NO_Default, IS_Obligated ),
      CallbackDoc( "fn", "Called with the choice", [ParamDoc( "files", "The files. Empty when the user cancels (macOS)", "[File]", NO_Default, IS_Obligated ) ] ) ],
    NO_Returns
)

FunctionDoc( "Window.openDirDialog", "Lets the user pick a directory (macOS: on Linux it's the dialog for files).",
    SeesDocs( SYSTEM ), NO_Examples,
    IS_Static, IS_Public, IS_Slow,
    [ CallbackDoc( "fn", "Called with the choice", [ParamDoc( "files", "The directory, in an array", "[File]", NO_Default, IS_Obligated ) ] ) ],
    NO_Returns
)

FunctionDoc( "Window.alert", "Shows a message in a box of the system. The application waits until it's closed.",
    SeesDocs( SYSTEM ), NO_Examples,
    IS_Static, IS_Public, IS_Slow,
    [ ParamDoc( "message", "The message", "string", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "Window.notify", "Shows a notification of the system.",
    SeesDocs( SYSTEM ), NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "title", "Title", "string", NO_Default, IS_Obligated ),
     ParamDoc( "body", "Text", "string", NO_Default, IS_Obligated ),
     ParamDoc( "sound", "Plays a sound", "boolean", 'false', IS_Optional ) ],
    NO_Returns
)

FunctionDoc( "Window.openURL", "Opens a URL in the browser of the system.",
    SeesDocs( SYSTEM ), NO_Examples,
    IS_Static, IS_Public, IS_Slow,
    [ParamDoc( "url", "The URL", "string", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "Window.exec", "Runs a command in a shell. The application waits until it ends.",
    SeesDocs( SYSTEM ),
    [ExampleDoc("""console.log(window.exec("uname -a"));""")],
    IS_Static, IS_Public, IS_Slow,
    [ParamDoc( "command", "The command with its arguments", "string", NO_Default, IS_Obligated ) ],
    ReturnDoc( "What it wrote on its standard output", "string" )
)

FunctionDoc( "Window.setSystemTray", "Puts an icon with a menu in the menu bar of the system (macOS only).",
    SeesDocs( SYSTEM + "|Window._onsystemtrayclick" ),
    [ExampleDoc("""const icon = new Image();
icon.onload = () => window.setSystemTray({ icon, menu: [{ id: "open", title: "Open" }] });
icon.src = "icon.png";

window._onsystemtrayclick = (e) => console.log(e.id);""", run_code=False)],
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "config", "The icon and its menu", ObjectDoc([("icon", "The picture", 'Image'),
                                                             ("menu", "The items of the menu", ObjectDoc([('id', "What `_onsystemtrayclick()` is given", "string"),
                                                                                                          ("title", "The text", "string")], IS_Array))
                                                            ]), NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "Window.setTextInputArea", "Tells the system where the caret of the text being typed is: what an input method shows (the candidates of a composition, the emojis) is put next to it.",
    SeesDocs( "Window._ontextinput|Window._ontextedit" ), NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "x", "Left of the caret in the window", "integer", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Top of the caret in the window", "integer", NO_Default, IS_Obligated ),
     ParamDoc( "width", "Width of the caret", "integer", NO_Default, IS_Obligated ),
     ParamDoc( "height", "Height of the caret", "integer", NO_Default, IS_Obligated ) ],
    NO_Returns
)

# }}}
# {{{ For the tests

FunctionDoc( "Window.scrollWheel", "Scrolls as the system does, for tests.",
    SeesDocs( "Window._onmousewheel|Canvas.scrollable" ), NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "x", "Horizontal position of the mouse", "integer", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Vertical position of the mouse", "integer", NO_Default, IS_Obligated ),
     ParamDoc( "dx", "Horizontal distance in points", "float", NO_Default, IS_Obligated ),
     ParamDoc( "dy", "Vertical distance in points", "float", NO_Default, IS_Obligated ),
     ParamDoc( "state", "0 starts a gesture, 1 moves, 2 ends it", "integer", "1", IS_Optional ),
     ParamDoc( "flags", "1 for a gesture, 3 for its momentum, 0 for a notch of a wheel", "integer", "0", IS_Optional ) ],
    NO_Returns
)

FunctionDoc( "Window.resizeByUser", "Gives the window several sizes one after the other, as a drag of its edge does, for tests.",
    SeesDocs( "Window.setSize" ),
    [ExampleDoc("""window.resizeByUser([800, 600, 820, 610, 840, 620]);""")],
    IS_Static, IS_Public, IS_Slow,
    [ParamDoc( "sizes", "Width and height of each step", "[integer]", NO_Default, IS_Obligated )],
    NO_Returns
)

FunctionDoc( "Window.dragsWindowAt", "Whether a press of the mouse at a point would move the window (a window without title bar is moved from the canvases that have `windowDrag`).",
    SeesDocs( "Canvas.windowDrag" ), NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "x", "Horizontal position in the window", "integer", NO_Default, IS_Obligated ),
     ParamDoc( "y", "Vertical position in the window", "integer", NO_Default, IS_Obligated ) ],
    ReturnDoc( "true when it would", "boolean" )
)

# }}}
# {{{ Navigator

NamespaceDoc( "Navigator", "What the web has to describe a browser. The values are the ones the libraries of npm look for.",
    SeesDocs("global.window|Window|Navigator|Window.navigator|Window.__nidium__"),
    [ExampleDoc("console.log(window.navigator.userAgent);")]
)

for name, typed, description in [
    ("language", "string", "The language of the user, as a BCP 47 tag (`en-US`)."),
    ("languages", "[string]", "The same, in an array."),
    ("platform", "string", "The system: `MacIntel` on macOS."),
    ("userAgent", "string", "Has `nidium/` and the version of nidium."),
    ("appVersion", "string", "The `userAgent` without its first word."),
    ("appName", "string", "Always `Netscape`, as in the browsers."),
    ("appCodeName", "string", "Always `Mozilla`, as in the browsers."),
    ("product", "string", "Always `Gecko`, as in the browsers."),
    ("vendor", "string", "Always `nidium`."),
    ("onLine", "boolean", "Always true: nothing watches the network."),
    ("cookieEnabled", "boolean", "Always false: there are no cookies."),
    ("maxTouchPoints", "integer", "Always 0."),
    ("gpu", "GPU", "WebGPU, `undefined` in a build without it."),
]:
    FieldDoc("Navigator." + name, description,
        SeesDocs("Navigator|Window.navigator"), NO_Examples,
        IS_Static, IS_Public, IS_Readonly, typed, NO_Default )

FunctionDoc( "Navigator.vibrate", "Does nothing: there is nothing to vibrate.",
    SeesDocs("Navigator|Window.navigator"), NO_Examples,
    IS_Static, IS_Public, IS_Fast, NO_Params,
    ReturnDoc( "Always false", "boolean" )
)

FieldDoc("Window.navigator", "What the web has to describe a browser.",
    SeesDocs("Navigator|Window.__nidium__"),
    NO_Examples,
    IS_Static, IS_Public, IS_Readonly, "Navigator", NO_Default
)

FieldDoc("Window.__nidium__", "What is about nidium itself.",
    SeesDocs("Navigator|Window.navigator|GPU"),
    [ExampleDoc("console.log(__nidium__.version);")],
    IS_Static, IS_Public, IS_Readonly,
    ObjectDoc([("version", "The version of nidium", "string"),
               ("build", "The commit it was built from", "string"),
               ("revision", "The same", "string"),
               ("gpu", "WebGPU, `undefined` in a build without it", "GPU")]),
    NO_Default
)

# }}}
