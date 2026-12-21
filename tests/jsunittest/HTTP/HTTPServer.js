/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

var SERVER_PORT = 4241;

// A server on a new port
function serve(handler, options) {
    var port = SERVER_PORT++;
    var server = new HTTPServer("127.0.0.1", port, options);

    server.port = port;
    server.url = "http://127.0.0.1:" + port;

    if (handler) {
        server.onrequest = handler;
    }

    return server;
}

/*
    Sends |payload| as it is, and gives |done| everything the server
    answered : when the server closes the connection, or after |wait| ms
*/
function raw(server, payload, done, wait) {
    var client = new Socket("127.0.0.1", server.port).connect();
    var received = "", finished = false;

    function finish() {
        if (!finished) {
            finished = true;
            done(received, client);
        }
    }

    client.onconnect = function() {
        if (payload) {
            client.write(payload);
        }
    };

    client.onread = function(data) {
        received += data;
    };

    client.ondisconnect = finish;

    if (wait) {
        setTimeout(function() {
            finish();
            client.disconnect();
        }, wait);
    }

    return client;
}

function request(method, url, headers = {}, body = "") {
    var out = method + " " + url + " HTTP/1.1\r\nHost: test\r\n";

    for (let name in headers) {
        out += name + ": " + headers[name] + "\r\n";
    }

    return out + "\r\n" + body;
}

const CLOSE = {"Connection": "close"};

// The bodies of responses that say their length
function bodies(text) {
    var out = [];

    while (text.length) {
        var end = text.indexOf("\r\n\r\n");
        var length = /\r\nContent-Length: (\d+)\r\n/.exec(text.substr(0, end + 2));

        Assert(end != -1 && length, "Not a response with a length : " + JSON.stringify(text));

        out.push(text.substr(end + 4, parseInt(length[1])));
        text = text.substr(end + 4 + parseInt(length[1]));
    }

    return out;
}

Tests.register("HTTPServer constructor", function() {
    new HTTPServer("127.0.0.1", SERVER_PORT++).stop();
});

Tests.registerAsync("HTTPServer response ended at once", function(next) {
    var server = serve(function(req, res) {
        Assert.equal(req.method, "GET");
        Assert.equal(req.url, "/hello?a=1");
        Assert.equal(req.headers["x-test"], "1");
        Assert.equal(req.client.ip, "127.0.0.1");
        Assert.equal(req.data, undefined);

        // One message, which says its length
        Assert.equal(res.writeHead(201, {"Content-Type": "text/plain", "X-Number": 42, "X-None": undefined}), true);
        Assert.equal(res.end("hello"), true);
    });

    raw(server, request("GET", "/hello?a=1", {"X-Test": "1", "Connection": "close"}), function(text) {
        Assert(text.startsWith("HTTP/1.1 201 Created\r\n"), text);
        Assert(/\r\nContent-Length: 5\r\n/.test(text), text);
        Assert(/\r\nContent-Type: text\/plain\r\n/.test(text), text);
        Assert(/\r\nX-Number: 42\r\n/.test(text), text);
        Assert(/\r\nConnection: close\r\n/.test(text), text);
        Assert(/\r\nDate: /.test(text), text);
        Assert(!/Transfer-Encoding|X-None/i.test(text), text);
        Assert(text.endsWith("\r\n\r\nhello"), text);

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer response written in parts", function(next) {
    var server = serve(function(req, res) {
        res.writeHead(200, {"Content-Type": "text/plain"});
        res.write("a");

        setTimeout(function() {
            Assert.equal(res.write(new Uint8Array([98]).buffer), true);
            Assert.equal(res.write(new Uint8Array([0, 99, 0]).subarray(1, 2)), true);
            Assert.equal(res.end("d"), true);
        }, 20);
    });

    new HTTP(server.url, function(ev) {
        Assert.equal(ev.error, undefined, "Unexpected error " + ev.error);
        Assert.equal(ev.headers["transfer-encoding"], "chunked");
        Assert.equal(ev.data, "abcd");

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer headers sent when the handler returns", function(next) {
    var server = serve(function(req, res) {
        res.writeHead(200, {"Content-Type": "text/event-stream"});
        setTimeout(() => res.end("data: late\n\n"), 300);
    });
    var start = Date.now();
    var h = new HTTP(server.url);

    h.addEventListener("headers", function(ev) {
        // Not with the body
        Assert(Date.now() - start < 200, "The headers waited for the body");
    });

    h.addEventListener("response", function(ev) {
        Assert.equal(ev.data, "data: late\n\n");
        server.stop();
        next();
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTPServer requests sent ahead are answered in order", function(next) {
    var events = [];
    var server = serve(function(req, res) {
        events.push("request " + req.url);

        // The first one takes its time
        setTimeout(function() {
            events.push("end " + req.url);
            res.end(req.url);
        }, req.url == "/1" ? 100 : 0);
    });

    raw(server, request("GET", "/1") + request("GET", "/2") + request("GET", "/3", CLOSE), function(text) {
        Assert.equal(bodies(text).join(" "), "/1 /2 /3");
        Assert.equal(events.join(", "), "request /1, end /1, request /2, end /2, request /3, end /3");

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer response used after its end", function(next) {
    var server = serve(function(req, res) {
        Assert.equal(res.setHeader("X-Before", "1"), true);
        Assert.equal(res.end("once"), true);
        Assert.equal(res.end("twice"), false);
        Assert.equal(res.write("more"), false);
        Assert.equal(res.writeHead(500), false);
        Assert.equal(res.setHeader("X-After", "1"), false);

        // And later, when the connection doesn't know it anymore
        setTimeout(() => Assert.equal(res.end("later"), false), 50);
    });

    raw(server, request("GET", "/"), function(text) {
        Assert.equal(bodies(text).join(), "once");
        Assert(/X-Before: 1/.test(text) && !/X-After/.test(text), text);

        server.stop();
        next();
    }, 200);
}, 4000);

Tests.registerAsync("HTTPServer HEAD (no body, the connection goes on)", function(next) {
    var server = serve(function(req, res) {
        if (req.url == "/declared") {
            res.writeHead(200, {"Content-Length": "1234"});
            res.end();
        } else if (req.url == "/parts") {
            res.write("in parts");
            res.end();
        } else {
            res.end("body of " + req.url);
        }
    });

    raw(server, request("HEAD", "/a") + request("HEAD", "/declared") + request("HEAD", "/parts")
                + request("GET", "/b", CLOSE), function(text) {
        var responses = text.split("HTTP/1.1 200 OK\r\n");

        Assert.equal(responses.length, 5, text);
        Assert(/Content-Length: 10\r\n[^]*\r\n\r\n$/.test(responses[1]), responses[1]);
        Assert(/Content-Length: 1234\r\n[^]*\r\n\r\n$/.test(responses[2]), responses[2]);
        Assert(/Transfer-Encoding: chunked\r\n[^]*\r\n\r\n$/.test(responses[3]), responses[3]);
        Assert(responses[4].endsWith("\r\n\r\nbody of /b"), responses[4]);

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer response without content (204)", function(next) {
    var server = serve(function(req, res) {
        res.writeHead(204);
        res.end("ignored");
    });

    raw(server, request("GET", "/") + request("GET", "/", CLOSE), function(text) {
        Assert.equal(text.split("HTTP/1.1 204 No Content\r\n").length, 3, text);
        Assert(!/Content-Length|Transfer-Encoding|ignored/.test(text), text);

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer HTTP/1.0 client", function(next) {
    var server = serve(function(req, res) {
        if (req.url == "/parts") {
            res.write("a");
            res.end("b");
        } else {
            res.end("whole");
        }
    });

    // No chunks for such a client : the body ends with the connection
    raw(server, "GET /parts HTTP/1.0\r\n\r\n", function(text) {
        Assert(/\r\nConnection: close\r\n/.test(text), text);
        Assert(!/Transfer-Encoding/.test(text), text);
        Assert(text.endsWith("\r\n\r\nab"), text);

        raw(server, "GET / HTTP/1.0\r\n\r\n", function(text) {
            Assert(/\r\nConnection: close\r\n/.test(text), text);
            Assert.equal(bodies(text).join(), "whole");

            // It can ask to keep the connection
            raw(server, "GET / HTTP/1.0\r\nConnection: keep-alive\r\n\r\nGET / HTTP/1.0\r\n\r\n", function(text) {
                Assert.equal(bodies(text).join(), "whole,whole");
                Assert(/\r\nConnection: keep-alive\r\n/.test(text), text);

                server.stop();
                next();
            });
        });
    });
}, 4000);

Tests.registerAsync("HTTPServer requests that are refused (400, 413, 431)", function(next) {
    var called = 0;
    var server = serve(function(req, res) {
        called++;
        res.end("ok");
    }, {maxBodySize: 10});

    raw(server, "NOT HTTP AT ALL\r\n\r\n", function(text) {
        Assert(text.startsWith("HTTP/1.1 400 Bad Request\r\n"), text);

        raw(server, request("GET", "/", {"X-Big": "a".repeat(70000)}), function(text) {
            Assert(text.startsWith("HTTP/1.1 431 "), text);

            raw(server, request("POST", "/", {"Content-Length": 11}, "01234567890"), function(text) {
                Assert(text.startsWith("HTTP/1.1 413 "), text);

                // Without a length : refused when it gets too big
                raw(server, request("POST", "/", {"Transfer-Encoding": "chunked"}, "6\r\n012345\r\n6\r\n012345\r\n0\r\n\r\n"), function(text) {
                    Assert(text.startsWith("HTTP/1.1 413 "), text);

                    raw(server, request("POST", "/", {"Content-Length": 10, "Connection": "close"}, "0123456789"), function(text) {
                        Assert.equal(bodies(text).join(), "ok");
                        Assert.equal(called, 1);

                        server.stop();
                        next();
                    });
                });
            });
        });
    });
}, 4000);

Tests.registerAsync("HTTPServer upgrade to a protocol it doesn't speak", function(next) {
    var server = serve(function(req, res) {
        res.end(req.url);
    });

    // What curl --http2 sends : answered as HTTP/1.1, and the connection goes on
    raw(server, request("GET", "/first", {"Connection": "Upgrade, HTTP2-Settings", "Upgrade": "h2c",
                                          "HTTP2-Settings": "AAMAAABkAAQAoAAAAAIAAAAA"})
                + request("GET", "/second", CLOSE), function(text) {
        Assert.equal(bodies(text).join(" "), "/first /second");

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer methods and bodies", function(next) {
    var server = serve(function(req, res) {
        res.end(req.method + ":" + (req.data === undefined ? "none" : req.data));
    });

    raw(server, request("PUT", "/", {"Content-Length": 3}, "put")
                + request("DELETE", "/")
                + request("DELETE", "/", {"Content-Length": 4}, "body")
                + request("PATCH", "/", {"Content-Length": 5}, "patch")
                + request("OPTIONS", "*")
                + request("POST", "/")
                + request("POST", "/", {"Transfer-Encoding": "chunked"}, "3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n")
                + request("GET", "/", CLOSE), function(text) {
        Assert.equal(bodies(text).join(" "),
                     "PUT:put DELETE:none DELETE:body PATCH:patch OPTIONS:none POST: POST:abcde GET:none");

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer trailers aren't headers", function(next) {
    var server = serve(function(req, res) {
        res.end(req.data + " from " + req.headers["x-forwarded-for"] + " " + Object.keys(req.headers).length);
    });

    // What a client adds after its body can't be what a proxy set before it
    raw(server, request("POST", "/", {"X-Forwarded-For": "10.0.0.1", "Transfer-Encoding": "chunked", "Connection": "close"},
                        "3\r\nabc\r\n0\r\nX-Forwarded-For: 127.0.0.1\r\nX-Admin: 1\r\n\r\n"), function(text) {
        Assert.equal(bodies(text).join(), "abc from 10.0.0.1 4");

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer CONNECT", function(next) {
    var called = 0;
    var server = serve(function(req, res) {
        called++;
        res.end("ok");
    });

    // Not a proxy : and what follows isn't read as another request
    raw(server, "CONNECT example.org:443 HTTP/1.1\r\nHost: example.org:443\r\nContent-Length: 38\r\n\r\n"
                + request("GET", "/admin"), function(text) {
        Assert(text.startsWith("HTTP/1.1 405 Method Not Allowed\r\n"), text);
        Assert.equal(text.split("HTTP/1.1 ").length, 2, text);
        Assert.equal(called, 0);

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer too many headers", function(next) {
    var server = serve(function(req, res) {
        res.end("" + Object.keys(req.headers).length);
    });
    var headers = {}, many = {"Connection": "close"};

    for (let i = 0; i < 5000; i++) {
        headers["h" + i] = "";
    }

    for (let i = 0; i < 400; i++) {
        many["h" + i] = "";
    }

    // Under the size that is allowed, but a lot to look through
    raw(server, request("GET", "/", headers), function(text) {
        Assert(text.startsWith("HTTP/1.1 431 "), text);

        raw(server, request("GET", "/", many), function(text) {
            Assert.equal(bodies(text).join(), "402");

            server.stop();
            next();
        });
    });
}, 4000);

Tests.registerAsync("HTTPServer Content-Length set by the application", function(next) {
    var server = serve(function(req, res) {
        switch (req.url) {
            case "/exact":
                res.setHeader("Content-Length", 5);
                res.write("he");
                res.end("llo");
                break;
            case "/short":
                // The length of the string, not the one of its bytes
                res.setHeader("Content-Length", "caf\u00e9".length);
                res.end("caf\u00e9");
                break;
            case "/invalid":
                res.writeHead(200, {"Content-Length": "-1"});
                res.end("counted");
                break;
        }
    });

    raw(server, request("GET", "/exact") + request("GET", "/invalid") + request("GET", "/short") + request("GET", "/never"), function(text) {
        // Nothing after what was announced, and the connection ends there
        Assert.equal(bodies(text).join(), "hello,counted,caf\u00c3");
        Assert(text.endsWith("\r\n\r\ncaf\u00c3"), text);
        Assert(/Content-Length: 7\r\n/.test(text) && !/-1/.test(text), text);

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer binary option", function(next) {
    var server = serve(function(req, res) {
        Assert(req.data instanceof ArrayBuffer, "The body should be an ArrayBuffer");
        Assert.equal(new Uint8Array(req.data).join(), "0,255,128,10");

        res.writeHead(200, {"Content-Type": "application/octet-stream"});
        res.end(req.data);
    }, {binary: true});

    new HTTP(server.url, {data: new Uint8Array([0, 255, 128, 10])}, function(ev) {
        Assert(ev.data instanceof ArrayBuffer, "The response should be an ArrayBuffer");
        Assert.equal(new Uint8Array(ev.data).join(), "0,255,128,10");

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer without handler, and with one that throws", function(next) {
    var server = serve();

    raw(server, request("GET", "/", CLOSE), function(text) {
        Assert(text.startsWith("HTTP/1.1 404 Not Found\r\n"), text);

        server.onrequest = function(req, res) {
            res.writeHead(200);

            // Reported as any exception nobody catches : not a failure of this test
            Tests.expectUncaught = true;
            setTimeout(() => Tests.expectUncaught = false, 0);

            throw new Error("Thrown on purpose by the test");
        };

        raw(server, request("GET", "/", CLOSE), function(text) {
            Assert(text.startsWith("HTTP/1.1 500 Internal Server Error\r\n"), text);

            server.stop();
            next();
        });
    });
}, 4000);

Tests.registerAsync("HTTPServer response headers", function(next) {
    var server = serve(function(req, res) {
        // A line feed in a header would start another one
        Assert.throws(() => res.writeHead(200, {"X-A": "1\r\nX-Injected: 1"}));
        Assert.throws(() => res.setHeader("X A", "1"));
        Assert.throws(() => res.writeHead(99));

        res.setHeader("x-replaced", "old");
        res.writeHead(200, {"Set-Cookie": ["a=1", "b=2"], "X-Replaced": "new", "content-type": "text/plain"});
        res.end("ok");
    });

    raw(server, request("GET", "/", CLOSE), function(text) {
        Assert(text.startsWith("HTTP/1.1 200 OK\r\n"), text);
        Assert(/\r\nSet-Cookie: a=1\r\nSet-Cookie: b=2\r\n/.test(text), text);
        Assert(/\r\nX-Replaced: new\r\n/.test(text) && !/old|Injected/.test(text), text);
        Assert(/\r\nContent-Type: text\/plain\r\n/.test(text), text);

        server.stop();
        next();
    });
}, 4000);

Tests.registerAsync("HTTPServer client that leaves before the end (onclose)", function(next) {
    var server = serve(function(req, res) {
        res.writeHead(200);
        res.write("partial");

        res.onclose = function(response) {
            Assert.equal(response, res);
            Assert.equal(res.write("more"), false);
            Assert.equal(res.end(), false);

            server.stop();
            next();
        };
    });

    raw(server, request("GET", "/"), function(text) {
        Assert(/partial/.test(text), text);
    }, 100);
}, 4000);

Tests.registerAsync("HTTPServer stop()", function(next) {
    var server = serve(function(req, res) {
        // From a handler too : the clients are closed, this one included
        server.stop();
        Assert.equal(res.end("too late"), false);

        setTimeout(function() {
            new HTTP(server.url, function(ev) {
                Assert.equal(typeof ev.error, "string", "Nobody should listen");

                // The port is free
                new HTTPServer("127.0.0.1", server.port).stop();
                next();
            });
        }, 50);
    });

    raw(server, request("GET", "/"), function(text) {
        Assert.equal(text, "");
    });
}, 4000);

Tests.registerAsync("HTTPServer Expect: 100-continue", function(next) {
    var server = serve(function(req, res) {
        res.end("got " + req.data);
    });
    var client = raw(server, request("POST", "/", {"Expect": "100-continue", "Content-Length": 4, "Connection": "close"}), function(text) {
        Assert(text.startsWith("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\n"), text);
        Assert(text.endsWith("got body"), text);

        server.stop();
        next();
    });
    var sent = false;

    // The body is only sent once the server said to
    var onread = client.onread;
    client.onread = function(data) {
        onread.call(this, data);

        if (!sent) {
            sent = true;
            Assert.equal(data, "HTTP/1.1 100 Continue\r\n\r\n");
            client.write("body");
        }
    };
}, 4000);

Tests.registerAsync("HTTPServer connection kept between the requests", function(next) {
    var clients = new Set();
    var server = serve(function(req, res) {
        clients.add(req.client);
        res.writeHead(200, {"Content-Type": "text/plain"});
        res.end(req.url);
    });
    var count = 0;
    var h = new HTTP(server.url);

    h.addEventListener("response", function(ev) {
        if (++count < 3) {
            h.request({path: "/" + count});
            return;
        }

        Assert.equal(ev.data, "/2");
        Assert.equal(clients.size, 1, "One connection should have been used");

        server.stop();
        next();
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTPServer timeout option", function(next) {
    var server = serve(function(req, res) {
        // Longer than the timeout : it's about the client, not about the response
        setTimeout(() => res.end("late"), 500);
    }, {timeout: 200});
    var start = Date.now();

    // Says nothing : closed. On Linux such a client is only accepted after a
    // few seconds (TCP_DEFER_ACCEPT), and timed from there
    raw(server, null, function(text) {
        var elapsed = Date.now() - start;

        Assert.equal(text, "");
        Assert(elapsed >= 150 && elapsed < 6000, "Closed after " + elapsed + " ms");

        // Half a request : told so
        raw(server, "GET / HTTP/1.1\r\nHost: te", function(text) {
            Assert(text.startsWith("HTTP/1.1 408 Request Timeout\r\n"), text);

            raw(server, request("GET", "/", CLOSE), function(text) {
                Assert.equal(bodies(text).join(), "late");

                server.stop();
                next();
            });
        });
    });
}, 12000);

Tests.registerAsync("WebSocketServer asked for something else than a WebSocket", function(next) {
    var port = SERVER_PORT++;
    var server = new WebSocketServer("ws://127.0.0.1:" + port + "/");

    raw({port: port}, request("GET", "/", CLOSE), function(text) {
        Assert(text.startsWith("HTTP/1.1 426 Upgrade Required\r\n"), text);
        Assert(/\r\nUpgrade: websocket\r\n/.test(text), text);

        // And it still serves WebSockets
        server.onopen = function(client) {
            client.send("hello");
        };

        var ws = new WebSocket("ws://127.0.0.1:" + port + "/");

        ws.onmessage = function(ev) {
            Assert.equal(ev.data, "hello");
            ws.close();
            next();
        };
    });
}, 4000);

// The callback of a request was called again by the next one, when that one had none
Tests.registerAsync("HTTP.request() without a callback", function(next) {
    var server = new HTTPServer("127.0.0.1", 9047);
    var http = new HTTP("http://127.0.0.1:9047/"), called = 0, responses = 0;

    server.onrequest = function(request, response) {
        response.end("ok");
    };

    http.addEventListener("response", function() {
        if (++responses == 1) {
            setImmediate(function() { http.request(); });
        } else {
            setImmediate(function() {
                Assert.equal(called, 1);
                next();
            });
        }
    });

    http.request(function() { called++; });
}, 5000);
