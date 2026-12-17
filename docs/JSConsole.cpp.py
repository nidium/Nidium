# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

NamespaceDoc( "Console", "Output, profile and logging functions.",
    [SeeDoc("global.console")],
    [ ExampleDoc( "console.log( 'Nidium' );" ) ],
    products=["Frontend", "Server"]
)
FunctionDoc( "Console.hide", "Hides the console.",
    [ SeeDoc( "Console.show" ) ],
    [ExampleDoc( "console.hide( );" )],
    IS_Static, 
    products=["Frontend"]
)

FunctionDoc( "Console.show", "Opens the console.",
    [ SeeDoc( "Console.hide" ) ],
    [ExampleDoc( "console.show( );" )],
    IS_Static,
    products=["Frontend"]
)

FunctionDoc( "Console.clear", "Clears the console.",
    [ SeeDoc( "Console.log" ), SeeDoc( "Console.info" ), SeeDoc( "Console.warn" ), SeeDoc( "Console.write" ) ],
    [ExampleDoc( "console.clear( );" )],
    IS_Static,
    products=["Frontend"]
)

FunctionDoc( "Console.log", "Logs output to the console.",
    [ SeeDoc( "Console.info" ), SeeDoc( "Console.info" ), SeeDoc( "Console.warn" ), SeeDoc( "Console.write" ), SeeDoc( "Console.clear" ) ],
    [ExampleDoc( "console.log( 'Nidium' );" )],
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "text", "The string that should be logged", "string", NO_Default, IS_Optional )],
    NO_Returns
)

FunctionDoc( "Console.info", "Logs output to the console, marked as info.",
    [ SeeDoc( "Console.log" ), SeeDoc( "Console.info" ), SeeDoc( "Console.warn" ), SeeDoc( "Console.write" ), SeeDoc( "Console.clear" ) ],
    [ExampleDoc( "console.info( 'Nidium, A new breed of browser' );" )],
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "text", "The string that should be logged", "string", NO_Default, IS_Optional )],
    NO_Returns
)

FunctionDoc( "Console.error", "Logs output to the console, marked as error.",
    [ SeeDoc( "Console.log" ), SeeDoc( "Console.info" ), SeeDoc( "Console.warn" ), SeeDoc( "Console.write" ), SeeDoc( "Console.clear" ) ],
    [ExampleDoc( "console.error( 'Nidium says \"no\"' );" )],
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "text", "The string that should be logged", "string", NO_Default, IS_Optional )],
    NO_Returns
)

FunctionDoc( "Console.warn", "Logs output to the console, marked as warn.",
    [ SeeDoc( "Console.log" ), SeeDoc( "Console.info" ), SeeDoc( "Console.info" ), SeeDoc( "Console.write" ), SeeDoc( "Console.clear" ) ],
    [ExampleDoc( "console.warn( 'Nidium, Improving the web' );" )],
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "text", "The string that should be logged", "string", NO_Default, IS_Optional )],
    NO_Returns
)

FunctionDoc( "Console.write", """Log output to the console without processing.

The string printed will not contain the JS file or line number and new line at the end of the string.""",
    [ SeeDoc( "Console.log" ), SeeDoc( "Console.info" ), SeeDoc( "Console.warn" ), SeeDoc( "Console.clear" ) ],
    [ExampleDoc( "console.write( 'Nidium', 'A new breed of browser' );" )],
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc( "text", "The string that should be logged", "string", NO_Default, IS_Optional ) ],
    NO_Returns
)

# {{{ Added by the frontend (src/Embed/dom/platform.js, src/Embed/additions/console.js)

TEXT = ParamDoc( "data", "What to write", "any", NO_Default, IS_Optional )
LABEL = ParamDoc( "label", "Its name", "string", "\"default\"", IS_Optional )

for name, description, params in [
    ("debug", "The same as `console.log()`.", [TEXT]),
    ("dir", "The same as `console.log()`.", [TEXT]),
    ("dirxml", "The same as `console.log()`.", [TEXT]),
    ("table", "The same as `console.log()`: there are no columns.", [TEXT]),
    ("trace", "Writes what it's given, then the stack.", [TEXT]),
    ("assert", "Writes a message when a condition isn't true.", [ParamDoc( "condition", "The condition", "any", NO_Default, IS_Obligated ), TEXT]),
    ("count", "Writes how many times it was called with this label.", [LABEL]),
    ("countReset", "Starts the count of a label again.", [LABEL]),
    ("time", "Starts a timer.", [LABEL]),
    ("timeLog", "Writes the time since `console.time()`.", [LABEL, TEXT]),
    ("timeEnd", "Writes the time since `console.time()`, and ends the timer.", [LABEL]),
    ("group", "Writes a title. What follows isn't indented.", [TEXT]),
    ("groupCollapsed", "The same as `console.group()`.", [TEXT]),
    ("groupEnd", "Does nothing: groups aren't indented.", NO_Params),
    ("dump", "Writes values with what they have, objects and arrays included.", [TEXT]),
]:
    FunctionDoc( "Console." + name, description,
        SeesDocs( "Console.log" ), NO_Examples,
        IS_Static, IS_Public, IS_Fast, params, NO_Returns,
        products=["Frontend"]
    )

FunctionDoc( "Console.parse", "The text `console.dump()` writes for a value.",
    SeesDocs( "Console.dump" ),
    [ExampleDoc("""console.log(console.parse({ a: [1, 2] }));""")],
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "value", "The value", "any", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The text", "string" ),
    products=["Frontend"]
)

# }}}
