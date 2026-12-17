# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

NamespaceDoc( "NidiumDocument", """Document class.

It is not possible to create an instance of this class. 'global.document' is already available.""",
    SeesDocs( "Window|Canvas|NidiumDocument|global.document|global.window" ),
    NO_Examples,
    products=["Frontend"]
)

FunctionDoc( "NidiumDocument.getCanvasById", "Select an canvas element for further manipulation.",
    SeesDocs("global.document|NidiumDocument.getScreenData|NidiumDocument.getCanvasById" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "id", "Canvas identifier", "string", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The selected element or null", "Canvas", nullable=True )
)

FunctionDoc( "NidiumDocument.getScreenData", "Provides information about an canvas object.",
    SeesDocs("global.document|NidiumDocument.getScreenData|NidiumDocument.getCanvasById" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "element", "Canvas instance", "Canvas", NO_Default, IS_Obligated ) ],
    ReturnDoc( "dimensions", ObjectDoc([("width", "The width", "integer"),
                                        ("height", "The height", "integer"),
                                        ("data", "The content", "ArrayBuffer")]))
)

FunctionDoc( "NidiumDocument.getFrameStats", """Counts the frames since the application started.

A frame is run when something may have changed (some JavaScript ran, an event arrived, a `requestAnimationFrame()` callback waits), but the window is only drawn if what it displays changed: `drawn` doesn't change while the JavaScript that runs changes nothing that is visible.

A frame that is drawn only draws the parts of the window that changed, when the platform can do it (macOS): `partial` counts these frames and `pixels` what all the frames drew, in device pixels.""",
    SeesDocs( "global.document|NidiumDocument.getScreenData|NidiumDocument.showFPS" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc( "counters", ObjectDoc([("frames", "The frames that were run", "integer"),
                                      ("drawn", "The ones of them that drew the window", "integer"),
                                      ("partial", "The ones of them that only drew a part of the window", "integer"),
                                      ("pixels", "The pixels drawn by all the frames", "integer"),
                                      ("backdrops", "How many times what is behind a canvas was filtered for its `BackgroundEffect`", "integer"),
                                      ("mismatches", "With `NIDIUM_VERIFY_REDRAW=1`: the frames whose window wasn't the one a full redraw gives", "integer")]))
)

FunctionDoc( "NidiumDocument.setPasteBuffer", "Puts a text in the clipboard of the system.",
    SeesDocs( "global.document|NidiumDocument.getPasteBuffer|NidiumDocument.setPasteBuffer" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "content", "PasteBuffer text", "string", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "NidiumDocument.getPasteBuffer", "The text of the clipboard of the system.",
    SeesDocs( "global.document|NidiumDocument.getPasteBuffer|NidiumDocument.setPasteBuffer" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc( "The text, or null when there is none", "string", nullable=True )
)

FunctionDoc( "NidiumDocument.showFPS", "Display the number of frames per second.",
    SeesDocs( "global.document|NidiumDocument.showFPS|NidiumDocument.run" ),
    [ExampleDoc("""var canvas = new Canvas(200, 100);
var ctx = canvas.getContext("2d");
document.showFPS(true);
""")],
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "show", "Show it or hide it", "boolean", "false", IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "NidiumDocument.run", "Stops the application and starts the one of another NML file.",
    SeesDocs( "global.document|NidiumDocument.showFPS|NidiumDocument.run" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "location", "The NML file", "string", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "NidiumDocument.loadFont", "Load a certain font.",
    SeesDocs( "global.document|NidiumDocument.parseNML|NidiumDocument.loadFont" ),
    [ExampleDoc("""document.loadFont({
    file: "private://assets/fonts/onesize.ttf",
    name: "OneSize"
});
"""), ExampleDoc("""document.loadFont({
    file : "private://modules/fontawesome/fontawesome.ttf",
    name : "fontAwesome"
});""")],
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "name", "Fontname or font filename", "string", NO_Default, IS_Obligated ) ],
    ReturnDoc( "success", "boolean" )
)

FunctionDoc( "NidiumDocument.parseNML", "The tree of a string of NML, as nidium reads the `<layout>` of an application (it's XML). Nothing is displayed.",
    SeesDocs( "global.document|NidiumDocument.run" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "nml", "The markup", "string", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The elements, each with its children", "[Object]" )
)

FunctionDoc( "NidiumDocument.addToRootCanvas", """Adds a canvas to the window.

Keep a reference to it: a canvas of the window that nothing refers to is collected, and disappears.""",
    SeesDocs( "Canvas.add|NidiumDocument.canvas" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "canvas", "The canvas", "Canvas", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FieldDoc( "NidiumDocument.canvas", "The root canvas: a canvas that fills the window and follows its size, to add others to. Only in an application without the DOM (`<application dom=\"none\">`).",
    SeesDocs( "Canvas|Canvas.add" ),
    [ExampleDoc("""document.canvas.add(new Canvas(200, 100));""")],
    IS_Static, IS_Public, IS_Readonly,
    "Canvas",
    NO_Default
)

FunctionDoc( "NidiumDocument.getCanvasByIdx", "The canvas that has a number.",
    SeesDocs( "Canvas.idx|NidiumDocument.getCanvasById" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "idx", "The `idx` of the canvas", "integer", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The canvas or null", "Canvas", nullable=True )
)

FunctionDoc( "NidiumDocument.toDataArray", "What the window shows, as a PNG.",
    SeesDocs( "NidiumDocument.getScreenData|Canvas.toDataURL" ),
    NO_Examples,
    IS_Static, IS_Public, IS_Slow,
    NO_Params,
    ReturnDoc( "The picture", ObjectDoc([("width", "Width in pixels", "integer"),
                                         ("height", "Height in pixels", "integer"),
                                         ("data", "The bytes of the PNG", "Uint8ClampedArray")]) )
)
