# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

optionParam = ParamDoc("params", "object with details", ObjectDoc([
    ("method", "`GET`, `POST`, `PUT`, `DELETE`, `PATCH`, `HEAD` or `OPTIONS`, in any case. Another method throws", 'string'),
    ("headers", "The headers of the request. A name or a value that can't be a header (a line feed...) throws; `null` and `undefined` values are skipped", ObjectDoc([])),
    ("timeout", "How long nothing can be received before the request fails, in milliseconds. 0 for no limit", "integer", 15000),
    ("maxRedirects", "Maximum number of redirections of a request", "integer", 8),
    ("data", "The body: a string (sent as UTF-8), an `ArrayBuffer` or a typed array (their bytes), or another object, sent as JSON (`Content-Type: application/json` unless one is set). Makes a `GET` a `POST`", "string|ArrayBuffer|ArrayBufferView|object"),
    ("eval", "Convert the body from its `Content-Type` (see the `response` event). Otherwise it's always a string", "boolean", True),
    ("path", "Another path and query on the same server, read from the URL of the constructor", "string"),
    ("followLocation", "Follow the redirections (301, 302, 303, 307, 308)", "boolean", True),
    ("rejectUnauthorized", "Refuse the HTTPS servers without a valid certificate. Only disable it for tests: anybody on the network could impersonate the server", "boolean", True),
]), NO_Default, IS_Optional)

responseEventObject = [
    ("headers", "An object representing the response headers", ObjectDoc([])),
    ("statusCode", "HTTP status code", "integer", "integer"),
    ("data", "Response data. `null` when the response has no body", "null|object|string|ArrayBuffer|Image"),
    ("type", "The type of the data : `string`, `json`, `binary`, `image`, or `null` without body", "string")
]

# {{{ Constructor, Methods
ClassDoc("HTTP", "Fetch a resource over HTTP",
    [SeeDoc("Socket" ), SeeDoc( "HTTPServer")],
    [
        ExampleDoc( """new HTTP("http://www.example.com/", function(ev) {
    if (ev.error) {
        console.log("Error " + ev.errorCode + " : " + ev.error);
        return;
    }
    console.log(ev.data);
});""", title="Short hand mode"),
        ExampleDoc( """var h = new HTTP("http://www.example.com/");

h.addEventListener("error", function(ev) {
    console.log("Error " + ev.errorCode + " : " + ev.error);
});

h.addEventListener("response", function(ev) {
    console.log("Received headers", JSON.stringify(ev.headers));
    console.log("Status code is ", ev.statusCode);
    console.log("Received data ", ev.data);
});

h.request({
    method: "GET",
    headers: {"foo": "bar"}
});""", title="Full example")
    ],
    NO_Inherrits, NO_Extends,
    section="HTTP Client & Server",
    products=["Frontend", "Server"]
)

ConstructorDoc( "HTTP", """HTTP Object constructor.

With a `callback` the request is executed right away, and the callback gets the `response` event or the `error` one (it has an `error` field). Otherwise, you'll have to call the `request` method and listen for the `response` event.

An invalid URL throws.""",
    params=[
        ParamDoc("url", "The url to fetch", "string", NO_Default, IS_Obligated ),
        optionParam,
        CallbackDoc("callback", "Function called on error or when the request is finished", [
            ParamDoc("event", "Event Object or Error Event Object. See `error` and `response` event. ", ObjectDoc([]))
        ], NO_Default, IS_Optional)
    ],
    returns=ReturnDoc( "HTTP instance on success", "HTTP" )
)

FunctionDoc( "HTTP.request", """Perform the HTTP request

Once a request is finished (from the `response` or the `error` listener on), you can call the `request` method again to run a new HTTP request, which reuses the connection when it can. Each request starts from the URL of the constructor and the options it's given: nothing is kept from the request before.

Throws when a request is pending, and when an option can't be sent (an unknown method, a header with a line feed, a path on another server).""",
    SeesDocs("HTTP.error|HTTP.progress|HTTP.response|HTTP.stop"),
    [ExampleDoc( """var h = new HTTP("http://www.example.com/");

h.addEventListener("error", function(ev) {
    console.log("Error " + ev.errorCode + " : " + ev.error);
});

h.addEventListener("response", function(ev) {
    console.log("Received headers", JSON.stringify(ev.headers));
    console.log("Status code is ", ev.statusCode);
    console.log("Received data ", ev.data);
});

h.request({
    method: "GET",
    headers: {"foo": "bar"}
});""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [optionParam,
     CallbackDoc("callback", "Function called on error or when the request is finished", [
            ParamDoc("event", "Event Object or Error Event Object. See `error` and `response` event. ", ObjectDoc([]))
        ], NO_Default, IS_Optional)],
    ReturnDoc( "HTTP instance", "HTTP" )
)

FunctionDoc("HTTP.stop", "Stop a pending request, and close the connection.\n\n No event is fired.",
    SeesDocs("HTTP.request"),
    [ExampleDoc("""var h = new HTTP("http://www.example.com");

h.request();

setImmediate(function() {
    h.stop();
});
""")],
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc( "HTTP instance", "HTTP" )
)
# }}}

# {{{ Events
EventDoc("HTTP.error", """Event called if an error occurs.

The error codes: 1 timeout, 2 invalid response (not HTTP), 3 disconnected (connection refused, or closed before the end of the response), 4 socket error, 6 too many redirections, 7 invalid certificate.""",
    SeesDocs("HTTP.response|HTTP.progress"),
    NO_Examples,
    [
        ParamDoc("event", "Error Event Object", ObjectDoc([
            ("error", "The error string.", "string"),
            ("errorCode", "The error code.", "integer"),
        ]), NO_Default, IS_Obligated )
    ]
)

EventDoc("HTTP.response", """Event called when all the data has been read.

A status of 404 or 500 is a response, not an error. Interim responses (100, 103) and the redirections that are followed aren't given.

`event.data` and `event.type` depend on the `Content-Type` of the response:
* `text/*`, `application/javascript`, XML: event.type='string' and event.data is the text, read as UTF-8 unless the charset is `iso-8859-1`.
* `application/json` (and `+json`) and valid data: event.type='json' and event.data is the parsed javascript value.
* `application/json` and invalid data: event.type='string' and event.data is the original string.
* `image/jpeg`, `image/png`, `image/webp`, `image/gif`: event.type='image' and event.data is set to an Image object. (Frontend only)
* anything else, or no `Content-Type`: event.type='binary' and event.data is set to an ArrayBuffer object.
* no body: both are `null`.
""",
	#todo audio
    SeesDocs("HTTP.error|HTTP.progress|HTTP.response"),
    NO_Examples,
    [ParamDoc("event", "Event object with keys", ObjectDoc(responseEventObject),  NO_Default, IS_Obligated )]
)

EventDoc("HTTP.headers", "Event called when all the headers has been received.",
    SeesDocs("HTTP.error|HTTP.progress"),
    [ExampleDoc("""var h = new HTTP("http://www.example.com");
h.addEventListener("headers", function(ev) {
    console.log("Received headers", JSON.stringify(ev.headers));
    console.log("Status code is ", ev.statusCode);
});

h.request();""")],
    params = [ParamDoc("event", "Event object with keys", ObjectDoc([
        ("headers", "An object representing the response headers: names in lower case, the values of a header sent several times joined with `, `", ObjectDoc([])),
        ("statusCode", "HTTP status code", "integer"),
    ]), NO_Default, IS_Obligated)]
)

EventDoc("HTTP.progress", "Event called whenever new data is received (after the headers).",
        SeesDocs("HTTP.error|HTTP.response|HTTP.headers"),
        NO_Examples,
        [
            ParamDoc( "event", "Event object", ObjectDoc([
                ("total","Total bytes (retrieved from the content-length or if no content-length is providen 0) ", "integer"),
                ("read", "Number of bytes read so far", "integer"),
                ("type", "The type of the data : `string` or `binary`", "string"),
                ("data", "What was just received: a string (never cut in the middle of a character) or an ArrayBuffer", "string|ArrayBuffer")
            ]),  NO_Default, IS_Obligated )
        ]
)
# }}}

FunctionDoc( "HTTP.get", "A GET request in one call. Frontend only.",
    SeesDocs( "HTTP.request" ),
    [ExampleDoc("""HTTP.get("https://example.com/", (error, response) => {
    console.log(error || response.data);
});""", run_code=False)],
    IS_Static, IS_Public, IS_Fast,
    [ ParamDoc( "url", "The URL", "string", NO_Default, IS_Obligated ),
      CallbackDoc( "callback", "Called once", [ ParamDoc( "error", "What the `error` event gives, `undefined` when it worked", "Object", NO_Default, IS_Obligated ),
                                                ParamDoc( "response", "What the `response` event gives", "Object", NO_Default, IS_Obligated ) ] ) ],
    NO_Returns
)
