# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *


#NamespaceDoc("HTTP Client & Server", """Native implementation of HTTP Client & Server
#* HTTP : Connect to a HTTP server.
#* HTTPServer : Create an HTTP server where clients cant connect to.
#""")

# {{{ HTTPServer
ClassDoc( "HTTPServer", "Http server.",
    [ SeeDoc( "HTTPRequest" ), SeeDoc( "HTTP" ), SeeDoc( "HTTPServerResponse" ) ],
    [ ExampleDoc( """var http = new HTTPServer("127.0.0.1", 8080);
http.onrequest = function(request, response) {
    console.log(request.method + " " + request.url);
    console.log(JSON.stringify(request.headers));
    response.write("Hello! ");
    response.end("This is Nidium");
};""") ],
    NO_Inherrits,
    NO_Extends,
    section="HTTP Client & Server",
    products=["Frontend", "Server"]
)

EventDoc( "HTTPServer.onrequest", """Event that fires when the server has read the complete http request.

Without it the request is answered 404; when it throws, 500. The requests of a connection are answered one at a time: the next one is given once the response of the one before is ended.""",
    [ SeeDoc( "HTTPServer.stop" ) ],
    NO_Examples,
    [   ParamDoc( "request", "Client request", "HTTPRequest", NO_Default, IS_Obligated ),
        ParamDoc( "response", "Response object", "HTTPServerResponse", NO_Default, IS_Obligated ) ]
)

ConstructorDoc( "HTTPServer", "Constructor for HTTPServer object. The server listens at once, and is kept alive until `stop()`.",
    NO_Sees,
    NO_Examples,
    [
        ParamDoc( "ip", "The ip address to bind to", "string", NO_Default, IS_Obligated),
        ParamDoc( "port", "The port to listen to", "integer", NO_Default, IS_Obligated ),
        ParamDoc("options", "HTTPServer options",
            ObjectDoc([
                ("reusePort", "Allows multiple HTTPServer to bind to the same port,", "boolean", 'false'),
                ("binary", "The body of a request (`request.data`) is an `ArrayBuffer` instead of a string", "boolean", 'false'),
                ("maxBodySize", "The biggest body of a request, in bytes. A bigger one is answered 413", "integer", '67108864'),
                ("timeout", "How long a client can stay silent (between two requests, or in the middle of one) before its connection is closed, in milliseconds. 0 for no limit. It doesn't run while a response is prepared", "integer", '10000'),
        ]), NO_Default, IS_Optional)
    ],
    ReturnDoc( "HTTPServer instance", "HTTPServer" )
)

FunctionDoc( "HTTPServer.stop", "Stop listening, and close the connections of the clients. The port is free again.",
    [ SeeDoc( "HTTPServer.onrequest" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)
# }}}

# {{{ HTTPRequest
ClassDoc( "HTTPRequest", "HTTP request object spawned by HTTPServer.",
    [ SeeDoc( "HTTPServer" ), SeeDoc( "Socket" ), SeeDoc( "Http" ) ],
    NO_Examples,
    NO_Inherrits,
    NO_Extends,
    section="HTTP Client & Server",
)

FieldDoc( "HTTPRequest.method", "Http request Method that was received: 'GET', 'POST', 'PUT', 'DELETE', 'PATCH', 'HEAD', 'OPTIONS'...",
    [ SeeDoc( "HTTPRequest.data" ), SeeDoc( "HTTPRequest.method" ), SeeDoc( "HTTPRequest.headers" ), SeeDoc( "HTTPRequest.client" ), SeeDoc( "HTTPRequest.url" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Readonly,
    'string',
    NO_Default
)

FieldDoc( "HTTPRequest.url", "The url that was requested.",
    [ SeeDoc( "HTTPRequest.data" ), SeeDoc( "HTTPRequest.method" ), SeeDoc( "HTTPRequest.headers" ), SeeDoc( "HTTPRequest.client" ), SeeDoc( "HTTPRequest.url" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Readonly,
    'string',
    NO_Default
)

FieldDoc( "HTTPRequest.data", "The body of the request: a string (read as UTF-8), or an `ArrayBuffer` with the `binary` option of the server.",
    [ SeeDoc( "HTTPRequest.data" ), SeeDoc( "HTTPRequest.method" ), SeeDoc( "HTTPRequest.headers" ), SeeDoc( "HTTPRequest.client" ), SeeDoc( "HTTPRequest.url" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Readonly,
    'string|ArrayBuffer',
    'undefined, for a request without body that is neither a POST, a PUT nor a PATCH'
)

FieldDoc( "HTTPRequest.headers", "An object of key/value pairs describing the headers. The names are in lower case, the values of a header sent several times are joined with `, `.",
    [ SeeDoc( "HTTPRequest.data" ), SeeDoc( "HTTPRequest.method" ), SeeDoc( "HTTPRequest.headers" ), SeeDoc( "HTTPRequest.client" ), SeeDoc( "HTTPRequest.url" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Readonly,
    ObjectDoc([]),
     NO_Default
)

FieldDoc( "HTTPRequest.client", "An object that describes the connected client.",
    [ SeeDoc( "HTTPRequest.data" ), SeeDoc( "HTTPRequest.method" ), SeeDoc( "HTTPRequest.headers" ), SeeDoc( "HTTPRequest.client" ), SeeDoc( "HTTPRequest.url" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Readonly,
    ObjectDoc([]),
    NO_Default
)
# }}}

# {{{ HTTPServerResponse
NamespaceDoc( "HTTPServerResponse", "Object for handling HTTP response",
    SeesDocs( "HTTPServer|HTTPRequest|HTTP" ),
    NO_Examples,
    section="HTTP Client & Server",
)

FunctionDoc( "HTTPServerResponse.write", """Send a part of the body. The headers are sent first if they weren't.

The response is then sent in chunks (`Transfer-Encoding: chunked`) unless its `Content-Length` was set.""",
    [ SeeDoc( "HTTPServer" ), SeeDoc( "HTTPServerResponse.write"), SeeDoc( "HTTPServerResponse.end" ), SeeDoc( "HTTPServerResponse.writeHead" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "data", "The data to send out", "string|ArrayBuffer|ArrayBufferView", IS_Obligated ) ],
    ReturnDoc( "false when nothing was written: the response is ended, or the client is gone", "boolean" )
)

FunctionDoc( "HTTPServerResponse.end", """End a response to a client that made a request to the httpserver

If the headers were not send yet, a HTTP code 200 will be send. When nothing of the body was sent yet, the response is one message with its `Content-Length`.""",
    [ SeeDoc( "HTTPServer" ), SeeDoc( "HTTPServerResponse.write"), SeeDoc( "HTTPServerResponse.end" ), SeeDoc( "HTTPServerResponse.writeHead" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "data", "The data to send out", "string|ArrayBuffer|ArrayBufferView", IS_Optional ) ],
    ReturnDoc( "false when the response was already ended, or the client is gone", "boolean" )
)

FunctionDoc( "HTTPServerResponse.writeHead", """Set the status and the headers of a response. They are sent with the first `write()`, with `end()`, or when `onrequest` returns.

A status that isn't one (100 to 999) and a header that can't be one (a line feed in its value...) throw.""",
    [ SeeDoc( "HTTPServer" ), SeeDoc( "HTTPServerResponse.write"), SeeDoc( "HTTPServerResponse.end" ), SeeDoc( "HTTPServerResponse.setHeader" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "statuscode", "The HTTP code to set (e.g. 200)", "integer", IS_Obligated ),
      ParamDoc( "kvpairs", "Header data object. A value is converted to a string; an array sends the header once per value (`Set-Cookie`)", ObjectDoc([]), IS_Optional ) ],
    ReturnDoc( "false when the headers were already sent", "boolean" )
)

FunctionDoc( "HTTPServerResponse.setHeader", "Set a header of a response, before its headers are sent.",
    [ SeeDoc( "HTTPServer" ), SeeDoc( "HTTPServerResponse.writeHead" ) ],
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "name", "The name of the header", "string", IS_Obligated ),
      ParamDoc( "value", "Its value. An array sends the header once per value", "string|[string]", IS_Obligated ) ],
    ReturnDoc( "false when the headers were already sent", "boolean" )
)

EventDoc( "HTTPServerResponse.onclose", "Called when the client leaves before the response is ended: nothing more can be written.",
    [ SeeDoc( "HTTPServerResponse.end" ) ],
    NO_Examples,
    [ ParamDoc( "response", "The response", "HTTPServerResponse", NO_Default, IS_Obligated ) ]
)
# }}}
