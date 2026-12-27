/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

const HTTP_TEST_DATA = "foobar";

function testResponse(ev) {
    Assert.equal(typeof ev.error, "undefined", "Error should be undefined");
    Assert.equal(typeof ev, "object", "Invalid event object");
}

Tests.register("HTTP.request (file URL)", function() {
    Assert.throws(function() {
        new HTTP("file:///tmp/");
    });
});

Tests.registerAsync("HTTP.request (errors)", function(next) {
    var h = new HTTP("http://127.0.0.1:1245/");

    h.addEventListener("error", function(ev) {
        Assert.notEqual(typeof ev.error, "undefined", "Error should be defined");
        next();
    });

    h.addEventListener("response", function(ev) {
        throw new Error("Was not expecting a response event " + JSON.stringify(ev));
    });

    h.request();
}, 5000);

Tests.registerAsync("HTTP.request (404 error)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/404");

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.addEventListener("response", function(ev) {
        Assert.equal(ev.statusCode, 404, "Status code received should be 404");
        next();
    });

    h.request();
}, 5000);

Tests.registerAsync("HTTP.request (header event)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/echo");

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.addEventListener("headers", function(ev) {
        Assert.equal(ev.statusCode, 200, "Status code received should be 200");
        Assert.equal(ev.headers.foo, "bar", "Headers key \"foo\" value should be \"bar\"");

        h.stop();

        next();
    });

    h.request({"headers": {"foo": "bar"}});
}, 5000);

Tests.registerAsync("HTTP.request (progress with event content-length)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/progress");
    var counter = 0;

    h.addEventListener("progress", function(ev) {
        counter++;
    });

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.addEventListener("response", function(ev) {
        testResponse(ev);
        Assert(counter >= 2, "Progress event should have been called at least twice");

        next();
    });

    h.request();
}, 5000);

Tests.registerAsync("HTTP.request (progress event without content-length)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/progress-no-content-length");
    var counter = 0;

    h.addEventListener("progress", function(ev) {
        counter++;
    });

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.addEventListener("response", function(ev) {
        testResponse(ev);
        Assert(counter >= 2, "Progress event should have been called at least twice");

        next();
    });

    h.request();
}, 5000);

Tests.registerAsync("HTTP (short hand)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/hello", function(ev) {
        testResponse(ev);
        Assert.equal(ev.data, "Hello World !", "Unexpected data");
        next();
    });
}, 5000);

Tests.registerAsync("HTTP.request (short hand HTTPS)", function(next) {
    // The certificate of the tests server isn't signed by an authority
    new HTTP(HTTP_TEST_SECURE_URL + "/hello", {rejectUnauthorized: false}, function(ev) {
        testResponse(ev);
        Assert.equal(ev.data, "Hello World !", "Unexpected data");
        next();
    });
}, 5000);

Tests.registerAsync("HTTP (short hand mode with options)", function(next) {
    new HTTP(HTTP_TEST_URL,{
        "headers": {
            "foo": "bar"
        },
        "path": "/http/echo?data=" + HTTP_TEST_DATA,
    }, function(ev) {
        testResponse(ev);

        Assert.equal(typeof ev.headers, "object", "Invalid header");
        Assert.equal(ev.headers.foo, "bar", "Invalid header value");
        Assert.equal(ev.data, "/http/echo?data=" + HTTP_TEST_DATA, "Invalid content");

        next();
    });
}, 5000);

Tests.registerAsync("HTTP.request (event response)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/hello");

    h.addEventListener("response", function(ev) {
        testResponse(ev);
        Assert.equal(ev.data, "Hello World !", "Unexpected data");
        next();
    });

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.request();
}, 5000);

Tests.registerAsync("HTTP.request (constructor options)", function(next) {
    var h = new HTTP(HTTP_TEST_URL, {
        "headers": {
            "foo": "bar"
        },
        "path": "/http/echo?data=" + HTTP_TEST_DATA,
    });

    h.addEventListener("response", function(ev) {
        testResponse(ev);

        Assert.equal(typeof ev.headers, "object", "Invalid header");
        Assert.equal(ev.headers.foo, "bar", "Invalid header value");
        Assert.equal(ev.data, "/http/echo?data=" + HTTP_TEST_DATA, "Invalid content");

        next();
    });

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.request();
}, 5000);

Tests.registerAsync("HTTP.request (GET with options)", function(next) {
    var h = new HTTP(HTTP_TEST_URL);

    h.addEventListener("response", function(ev) {
        testResponse(ev);

        Assert.equal(typeof ev.headers, "object", "Invalid header");
        Assert.equal(ev.headers.foo, "bar", "Invalid header value");
        Assert.equal(ev.data, "/http/echo?data=" + HTTP_TEST_DATA, "Invalid content");

        next();
    });

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.request({
        "headers": {
            "foo": "bar"
        },
        "path": "/http/echo?data=" + HTTP_TEST_DATA,
    });
}, 5000);

Tests.registerAsync("HTTP.request (POST with \"integer\" data)", function(next) {
    var h = new HTTP(HTTP_TEST_URL);

    h.addEventListener("response", function(ev) {
        testResponse(ev);

        Assert.equal(typeof ev.headers, "object", "Invalid header");
        Assert.equal(ev.headers.foo, "bar", "Invalid header value");
        Assert.equal(ev.data, 1234, "Invalid content");

        next();
    });

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.request({
        "headers": {
            "foo": "bar"
        },
        "method": "POST",
        "data": 1234,
        "path": "/http/echo"
    });
});

Tests.registerAsync("HTTP.request (POST with options)", function(next) {
    var h = new HTTP(HTTP_TEST_URL);

    h.addEventListener("response", function(ev) {
        testResponse(ev);

        Assert.equal(typeof ev.headers, "object", "Invalid header");
        Assert.equal(ev.headers.foo, "bar", "Invalid header value");
        Assert.equal(ev.data, HTTP_TEST_DATA, "Invalid content");

        next();
    });

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.request({
        "headers": {
            "foo": "bar"
        },
        "method": "POST",
        "data": HTTP_TEST_DATA,
        "path": "/http/echo"
    });
}, 5000);

/* A body doesn't make a PUT or a DELETE a POST: the method is kept, and the body is sent */
for (const method of ["PUT", "DELETE"]) {
    Tests.registerAsync(`HTTP.request (${method} with data)`, function(next) {
        var h = new HTTP(HTTP_TEST_URL);

        h.addEventListener("response", function(ev) {
            Assert.equal(ev.statusCode, 200, "Unexpected status");
            Assert.equal(ev.data, `${method} ${HTTP_TEST_DATA}`, "Unexpected method or body");

            next();
        });

        h.addEventListener("error", function(ev) {
            throw new Error("Was not expecting an error event " + JSON.stringify(ev));
        });

        h.request({ "method": method, "data": HTTP_TEST_DATA, "path": "/http/method", "eval": false });
    }, 5000);
}

Tests.registerAsync("HTTP.request (utf8)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/utf8", function(ev) {
        testResponse(ev);
        Assert.equal(ev.data, "♥ nidium ♥", "Unexpected data");
        next();
    });
}, 5000);

Tests.registerAsync("HTTP.request (json eval)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/json");

    h.addEventListener("response", function(ev) {
        testResponse(ev);
        Assert.equal(ev.data.hello, "world", "Invalid JSON data received");
        next();
    });

    h.addEventListener("error", function(ev) {
        throw new Error("Was not expecting an error event " + JSON.stringify(ev));
    });

    h.request({
        "eval": true,
    });
}, 5000);

Tests.registerAsync("HTTP.request (too small content length)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/toosmall-content-length", function(ev) {
        testResponse(ev);
        next();
    });
}, 5000);

Tests.registerAsync("HTTP.request (ArrayBuffer data)", function(next) {
    var data = new ArrayBuffer(8);
    var view = new Uint8Array(data);
    var start = 42;

    for (var i = 0; i < view.length; i++) {
        view[i] = start + i;
    }

    var h = new HTTP(HTTP_TEST_URL + "/echo", {
        method:"POST",
        data: data,
        eval: true,
        headers: {
            "content-type": "application/octet-stream" // Force binary response
        }
    }, function(ev) {
        testResponse(ev);

        Assert.equal(ev.data instanceof ArrayBuffer, true, "Response is not an ArrayBuffer " + typeof ev.data);

        var bufView = new DataView(ev.data);
        for (var i = 0; i < bufView.length; i++) {
            Assert.equal(bufView.getUint8(i), start + i, "Unexpected character at position " + i)
        }

        next();
    });
}, 5000);

Tests.registerAsync("HTTP.request (ArrayBuffer response)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/empty-content-type", function(ev) {
        testResponse(ev);

        Assert.equal(ev.data instanceof ArrayBuffer, true, "Response is not an ArrayBuffer");

        var bufView = new DataView(ev.data);
        var str = "This request has an empty content-type";
        for (var i = 0; i < str.length; i++) {
            Assert.equal(bufView.getUint8(i), str.charCodeAt(i), "Unexpected character at position " + i)
        }

        next();
    });
}, 5000);

Tests.registerAsync("HTTP.stop", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/progress");

    h.addEventListener("response", function(ev) {
        testResponse(ev);
        next();
    });

    h.addEventListener("error", function(ev) {
        Assert.equal(ev.code, 3, "Error code should be 3");
    });

    setTimeout(function() {
        h.stop();
        h.request();
    }, 20);
}, 4000);

Tests.registerAsync("HTTP.request (multiple request)", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/hello");
    var counter = 0;

    h.addEventListener("error", function(err) {
        throw new Error("Was not expecting an error event " + JSON.stringify(err));
    });

    h.addEventListener("response", function(ev) {
        testResponse(ev);

        if (counter == 0) {
            Assert.equal(ev.data, "Hello World !", "Unexpected data");

            h.request({path: "/http/echo", method: "POST", data: "hello"});
        } else {
            Assert.equal(ev.data, "hello", "Unexpected data");

            next();
        }

        counter++;
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP (untrusted certificate)", function(next) {
    var http = new HTTP(HTTP_TEST_SECURE_URL + "/hello");

    http.addEventListener("error", function(ev) {
        Assert(/certificate/i.test(ev.error), "Unexpected error : " + ev.error);
        next();
    });

    http.addEventListener("response", function() {
        throw new Error("The certificate should have been refused");
    });

    http.request();
}, 5000);

// The connection is kept alive, but it can't be reused if it wasn't verified
Tests.registerAsync("HTTP (untrusted certificate, after an unverified request)", function(next) {
    var http = new HTTP(HTTP_TEST_SECURE_URL + "/hello"), responses = 0;

    http.addEventListener("error", function(ev) {
        Assert.equal(responses, 1, "Unexpected number of responses");
        Assert(/certificate/i.test(ev.error), "Unexpected error : " + ev.error);
        next();
    });

    http.addEventListener("response", function() {
        responses++;
        setTimeout(function() {
            http.request({rejectUnauthorized: true});
        }, 10);
    });

    http.request({rejectUnauthorized: false});
}, 5000);

// The echo page sends back the headers of the request
function testRedirect(to, options, callback) {
    options.headers = {"Authorization": "secret", "Cookie": "secret", "Foo": "bar"};
    options.path = "/http/redirect?to=" + encodeURIComponent(to);

    new HTTP(HTTP_TEST_URL, options, function(ev) {
        Assert.equal(ev.statusCode, 200, "Unexpected status code " + ev.statusCode);
        Assert.equal(ev.data, "/http/echo?data=redirected", "Unexpected data " + ev.data);
        Assert.equal(ev.headers.foo, "bar", "Other headers must be kept");
        callback(ev.headers);
    });
}

Tests.registerAsync("HTTP redirect (same host)", function(next) {
    testRedirect("/http/echo?data=redirected", {}, function(headers) {
        Assert.equal(headers.authorization, "secret");
        next();
    });
}, 5000);

Tests.registerAsync("HTTP redirect (to HTTPS)", function(next) {
    testRedirect(HTTP_TEST_SECURE_URL + "/echo?data=redirected", {rejectUnauthorized: false}, function() {
        next();
    });
}, 5000);

Tests.registerAsync("HTTP redirect (to HTTPS, untrusted certificate)", function(next) {
    var http = new HTTP(HTTP_TEST_URL + "/redirect?to=" + encodeURIComponent(HTTP_TEST_SECURE_URL + "/hello"));

    http.addEventListener("error", function(ev) {
        Assert(/certificate/i.test(ev.error), "Unexpected error : " + ev.error);
        next();
    });

    http.addEventListener("response", function() {
        throw new Error("The certificate should have been refused");
    });

    http.request();
}, 5000);

// The secure server is another origin, as it has another port
Tests.registerAsync("HTTP redirect (credentials aren't sent to another server)", function(next) {
    testRedirect(HTTP_TEST_SECURE_URL + "/echo?data=redirected", {rejectUnauthorized: false}, function(headers) {
        Assert.equal(headers.authorization, undefined, "Authorization has been sent");
        Assert.equal(headers.cookie, undefined, "Cookie has been sent");
        next();
    });
}, 5000);

// {{{ Against servers that are sockets : what is sent and received is known to the byte

var FAKE_PORT = 4300;

/*
    A server on a new port, which gives each request it reads to
    |handler(request, client, server)| : { method, url, headers (names in
    lower case), lines (the header lines), body, connection (which one it
    came on) }. What it answers is what the handler writes to |client|.
*/
function fakeServer(handler) {
    var port = FAKE_PORT++;
    var server = new Socket("127.0.0.1", port).listen();

    server.url = "http://127.0.0.1:" + port;
    server.port = port;
    server.connections = 0;
    server.requests = [];

    server.onaccept = function(client) {
        client.pending = "";
        client.index = server.connections++;
        client.seen = 0;
    };

    server.onread = function(client, data) {
        client.pending += data;

        for (;;) {
            var end = client.pending.indexOf("\r\n\r\n");
            if (end == -1) {
                return;
            }

            var lines = client.pending.substr(0, end).split("\r\n");
            var [method, url] = lines.shift().split(" ");
            var headers = {};

            for (let line of lines) {
                let sep = line.indexOf(":");
                headers[line.substr(0, sep).toLowerCase()] = line.substr(sep + 1).trim();
            }

            var length = parseInt(headers["content-length"] || "0");
            if (client.pending.length < end + 4 + length) {
                return;
            }

            var request = {method, url, headers, lines,
                           body: client.pending.substr(end + 4, length), connection: client.index};

            client.pending = client.pending.substr(end + 4 + length);
            client.seen++;
            server.requests.push(request);

            handler(request, client, server);
        }
    };

    return server;
}

// A response with a body of ASCII, and its length
function reply(client, status, headers, body = "") {
    var out = "HTTP/1.1 " + status + "\r\n";

    for (let name in headers) {
        out += name + ": " + headers[name] + "\r\n";
    }

    client.write(out + "Content-Length: " + body.length + "\r\n\r\n" + body);
}

function unexpectedError(ev) {
    throw new Error("Was not expecting an error event " + JSON.stringify(ev));
}

Tests.registerAsync("HTTP timeout option", function(next) {
    // Accepts, and never answers
    var server = fakeServer(function() {});
    var start = Date.now();
    var h = new HTTP(server.url, {timeout: 200});

    h.addEventListener("response", function(ev) {
        throw new Error("Was not expecting a response");
    });

    h.addEventListener("error", function(ev) {
        var elapsed = Date.now() - start;

        Assert.equal(ev.errorCode, 1, "Unexpected error " + ev.error);
        Assert(elapsed >= 150 && elapsed < 2000, "Timed out after " + elapsed + " ms");
        server.disconnect();
        next();
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP timeout is about silence, not about the whole response", function(next) {
    // 5 parts, 100 ms apart : longer than the timeout as a whole
    var server = fakeServer(function(req, client) {
        client.write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 5\r\n\r\n");

        for (let i = 0; i < 5; i++) {
            setTimeout(() => client.write("" + i), 100 * (i + 1));
        }
    });

    new HTTP(server.url, {timeout: 300}, function(ev) {
        Assert.equal(ev.error, undefined, "Unexpected error " + ev.error);
        Assert.equal(ev.data, "01234");
        server.disconnect();
        next();
    });
}, 4000);

Tests.registerAsync("HTTP shorthand callback gets the errors", function(next) {
    new HTTP("http://127.0.0.1:1245/", function(ev) {
        Assert.equal(typeof ev.error, "string", "The callback should get an error");
        Assert.equal(typeof ev.errorCode, "number");
        next();
    });
}, 5000);

Tests.registerAsync("HTTP interim responses (100, 103) aren't the response", function(next) {
    var server = fakeServer(function(req, client) {
        client.write("HTTP/1.1 100 Continue\r\n\r\n" +
                     "HTTP/1.1 103 Early Hints\r\nLink: </style.css>; rel=preload\r\n\r\n");
        reply(client, "200 OK", {"Content-Type": "text/plain", "X-Final": "yes"}, "final");
    });
    var headersEvents = 0;
    var h = new HTTP(server.url);

    h.addEventListener("error", unexpectedError);
    h.addEventListener("headers", function(ev) {
        headersEvents++;
        Assert.equal(ev.statusCode, 200);
    });
    h.addEventListener("response", function(ev) {
        Assert.equal(ev.statusCode, 200, "Unexpected status " + ev.statusCode);
        Assert.equal(ev.data, "final");
        Assert.equal(ev.headers["x-final"], "yes");
        Assert.equal(ev.headers.link, undefined, "The headers of the interim response were kept");
        Assert.equal(headersEvents, 1);
        server.disconnect();
        next();
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP redirect (303 makes a GET, relative location)", function(next) {
    var server = fakeServer(function(req, client) {
        if (req.url == "/a/b/form") {
            // Never given to the application
            reply(client, "303 See Other", {"Location": "../done?x=1", "Content-Type": "text/plain"}, "moved");
        } else {
            reply(client, "200 OK", {"Content-Type": "text/plain"}, req.method + " " + req.url + " [" + req.body + "]");
        }
    });
    var progress = "";
    var h = new HTTP(server.url + "/a/b/form");

    h.addEventListener("error", unexpectedError);
    h.addEventListener("progress", (ev) => progress += ev.data);
    h.addEventListener("response", function(ev) {
        Assert.equal(ev.statusCode, 200);
        Assert.equal(ev.data, "GET /a/done?x=1 []");
        Assert.equal(progress, ev.data, "The body of the redirection was given as progress");
        Assert.equal(server.requests[1].headers["content-length"], undefined);
        Assert.equal(server.connections, 1, "The connection should have been kept");
        server.disconnect();
        next();
    });

    h.request({method: "POST", data: "payload"});
}, 4000);

for (const status of ["307 Temporary Redirect", "308 Permanent Redirect"]) {
    Tests.registerAsync("HTTP redirect (" + status + " keeps the method and the body)", function(next) {
        var server = fakeServer(function(req, client) {
            if (req.url == "/form") {
                reply(client, status, {"Location": "/done"});
            } else {
                reply(client, "200 OK", {"Content-Type": "text/plain"}, req.method + " " + req.url + " [" + req.body + "]");
            }
        });

        new HTTP(server.url + "/form", {method: "POST", data: "payload"}, function(ev) {
            Assert.equal(ev.error, undefined, "Unexpected error " + ev.error);
            Assert.equal(ev.data, "POST /done [payload]");
            server.disconnect();
            next();
        });
    }, 4000);
}

Tests.registerAsync("HTTP redirect (each request starts from the URL of the object)", function(next) {
    var server = fakeServer(function(req, client) {
        if (req.url == "/start") {
            reply(client, "302 Found", {"Location": "/end"});
        } else {
            reply(client, "200 OK", {"Content-Type": "text/plain"}, req.url);
        }
    });
    var responses = 0;
    var h = new HTTP(server.url + "/start", {maxRedirects: 1});

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        Assert.equal(ev.data, "/end");

        if (++responses == 3) {
            // Redirected each time : the count of redirections is the one of a request
            Assert.equal(server.requests.map((r) => r.url).join(" "), "/start /end /start /end /start /end");
            server.disconnect();
            next();
        } else {
            h.request();
        }
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP redirect (too many)", function(next) {
    var server = fakeServer(function(req, client) {
        reply(client, "302 Found", {"Location": "/again"});
    });

    new HTTP(server.url, {maxRedirects: 3}, function(ev) {
        Assert.equal(ev.errorCode, 6, "Unexpected result " + JSON.stringify(ev));
        Assert.equal(server.requests.length, 4);
        server.disconnect();
        next();
    });
}, 4000);

Tests.registerAsync("HTTP redirect (another server doesn't get the credentials of the URL)", function(next) {
    var target = fakeServer(function(req, client) {
        reply(client, "200 OK", {"Content-Type": "text/plain"},
              "auth=" + req.headers.authorization + " host=" + req.headers.host);
    });
    var server = fakeServer(function(req, client) {
        Assert.equal(req.headers.authorization, "Basic " + btoa("user:p@ss"));
        Assert.equal(req.headers.host, "first.example");
        reply(client, "302 Found", {"Location": target.url + "/"});
    });

    // Nor the Host the application gave for the first one
    new HTTP("http://user:p%40ss@127.0.0.1:" + server.port + "/", {headers: {"Host": "first.example"}}, function(ev) {
        Assert.equal(ev.data, "auth=undefined host=127.0.0.1:" + target.port);
        server.disconnect();
        target.disconnect();
        next();
    });
}, 4000);

Tests.registerAsync("HTTP request from the response callback (connection kept)", function(next) {
    var server = fakeServer(function(req, client) {
        reply(client, "200 OK", {"Content-Type": "text/plain"}, req.url);
    });
    var responses = [];
    var h = new HTTP(server.url);

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        responses.push(ev.data);

        if (responses.length < 4) {
            // No timer : the request is over when the listeners are called
            h.request({path: "/" + responses.length});
        } else {
            Assert.equal(responses.join(" "), "/ /1 /2 /3");
            Assert.equal(server.connections, 1, "One connection should have been used");
            server.disconnect();
            next();
        }
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP request() while a request is pending", function(next) {
    var server = fakeServer(function(req, client) {
        setTimeout(() => reply(client, "200 OK", {"Content-Type": "text/plain"}, req.url), 50);
    });
    var h = new HTTP(server.url + "/first");

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        // The request that was refused changed nothing of the one in progress
        Assert.equal(ev.data, "/first");
        Assert.equal(server.requests.length, 1);
        server.disconnect();
        next();
    });

    h.request();

    Assert.throws(function() {
        h.request({path: "/second", method: "POST", data: "x"});
    });
}, 4000);

Tests.registerAsync("HTTP keep-alive (a connection the server closed is replaced)", function(next) {
    // The first connection gets one answer : the next request on it finds it closed
    var server = fakeServer(function(req, client) {
        if (client.index == 0 && client.seen == 2) {
            client.disconnect();
            return;
        }
        reply(client, "200 OK", {"Content-Type": "text/plain"}, "connection " + client.index);
    });
    var responses = 0;
    var h = new HTTP(server.url);

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        if (++responses == 1) {
            Assert.equal(ev.data, "connection 0");
            h.request();
        } else {
            Assert.equal(ev.data, "connection 1");
            Assert.equal(server.requests.length, 3);
            server.disconnect();
            next();
        }
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP/1.0 response (the body ends with the connection)", function(next) {
    var server = fakeServer(function(req, client) {
        client.write("HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\nuntil the end");
        setTimeout(() => client.disconnect(), 20);
    });
    var responses = 0;
    var h = new HTTP(server.url);

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        Assert.equal(ev.data, "until the end");

        if (++responses == 2) {
            Assert.equal(server.connections, 2);
            server.disconnect();
            next();
        } else {
            h.request();
        }
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP HEAD (headers of a body that isn't sent)", function(next) {
    var server = fakeServer(function(req, client) {
        if (req.method == "HEAD") {
            client.write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 1000\r\n\r\n");
        } else {
            reply(client, "200 OK", {"Content-Type": "text/plain"}, "body");
        }
    });
    var h = new HTTP(server.url);

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        if (server.requests.length == 1) {
            Assert.equal(ev.headers["content-length"], "1000");
            Assert.equal(ev.data, null);
            h.request();
        } else {
            Assert.equal(ev.data, "body");
            Assert.equal(server.connections, 1, "The connection should have been kept");
            server.disconnect();
            next();
        }
    });

    h.request({method: "HEAD"});
}, 4000);

Tests.registerAsync("HTTP response that isn't HTTP", function(next) {
    var server = fakeServer(function(req, client) {
        client.write("SSH-2.0-OpenSSH_9.9\r\n\r\n");
    });

    new HTTP(server.url, function(ev) {
        Assert.equal(ev.errorCode, 2, "Unexpected result " + JSON.stringify(ev));
        Assert.equal(ev.error, "Invalid response");
        server.disconnect();
        next();
    });
}, 4000);

Tests.registerAsync("HTTP response followed by something nobody asked for", function(next) {
    var server = fakeServer(function(req, client) {
        // On the first connection, a response and the start of another
        reply(client, "200 OK", {"Content-Type": "text/plain"}, "connection " + client.index);

        if (client.index == 0) {
            client.write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 8\r\n\r\nsmug");
        }
    });
    var responses = 0;
    var h = new HTTP(server.url);

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        if (++responses == 1) {
            Assert.equal(ev.data, "connection 0");
            setTimeout(() => h.request(), 20);
        } else {
            // Such a connection isn't used again : its bytes would be the next response
            Assert.equal(ev.data, "connection 1");
            server.disconnect();
            next();
        }
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP objects are collected once their request is over", function(next) {
    var closed = 0, answered = 0, count = 20;
    var server = fakeServer(function(req, client) {
        reply(client, "200 OK", {"Content-Type": "text/plain"}, "ok");
    });

    // A connection is kept by its object : closed when the object is collected
    server.ondisconnect = () => closed++;

    for (let i = 0; i < count; i++) {
        new HTTP(server.url, {data: "x".repeat(1000)}, () => answered++);
    }

    var timer = setInterval(function() {
        // Something for the collector to do
        var garbage = [];
        for (let i = 0; i < 10000; i++) {
            garbage.push({i});
        }

        if (answered == count && closed == count) {
            clearInterval(timer);
            server.disconnect();
            next();
        }
    }, 250);
}, 20000);

Tests.registerAsync("HTTP response cut before its end", function(next) {
    var server = fakeServer(function(req, client) {
        client.write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 100\r\n\r\nonly this");
        setTimeout(() => client.disconnect(), 20);
    });
    var h = new HTTP(server.url);

    h.addEventListener("response", function(ev) {
        throw new Error("Half a body was given as a response");
    });
    h.addEventListener("error", function(ev) {
        Assert.equal(ev.errorCode, 3, "Unexpected error " + ev.error);
        server.disconnect();
        next();
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP request line and headers", function(next) {
    var server = fakeServer(function(req, client) {
        reply(client, "204 No Content", {});
    });
    var h = new HTTP(server.url + "?q=1#fragment");
    var step = 0;

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        var req = server.requests[step];

        Assert.equal(ev.statusCode, 204);
        Assert.equal(ev.data, null);

        switch (step++) {
            case 0:
                // A query without a path, and no fragment
                Assert.equal(req.method + " " + req.url, "GET /?q=1");
                Assert.equal(req.headers.host, "127.0.0.1:" + server.port);
                h.request({method: "post"});
                break;
            case 1:
                Assert.equal(req.method, "POST");
                Assert.equal(req.headers["content-length"], "0");
                h.request({method: "PATCH", data: "patch", path: "/item/1"});
                break;
            case 2:
                Assert.equal(req.method + " " + req.url + " " + req.body, "PATCH /item/1 patch");
                h.request({method: "OPTIONS", headers: {"Host": "example.org", "Content-Length": "999"}});
                break;
            case 3:
                // The options of the request before aren't the ones of this one
                Assert.equal(req.method + " " + req.url, "OPTIONS /?q=1");
                Assert.equal(req.lines.filter((line) => /^host:/i.test(line)).join(), "Host: example.org");
                Assert.equal(req.headers["content-length"], undefined);
                h.request({data: new Uint8Array([104, 105, 33])});
                break;
            case 4:
                Assert.equal(req.method + " " + req.body, "POST hi!");
                Assert.equal(req.headers["content-length"], "3");
                h.request({method: "PUT", data: {a: [1, "é"]}});
                break;
            case 5:
                Assert.equal(req.method, "PUT");
                Assert.equal(req.headers["content-type"], "application/json");
                Assert.equal(req.headers["content-length"], "14");
                server.disconnect();
                next();
                break;
        }
    });

    h.request();
}, 4000);

Tests.register("HTTP options that can't be sent", function() {
    var h = new HTTP("http://127.0.0.1:1245/");

    // A line feed in a header would start another header
    Assert.throws(() => h.request({headers: {"X-A": "1\r\nX-Injected: 1"}}));
    Assert.throws(() => h.request({headers: {"X A": "1"}}));
    Assert.throws(() => h.request({method: "GET /other HTTP/1.1\r\nX:"}));
    Assert.throws(() => h.request({method: "BREW"}));
    Assert.throws(() => h.request({path: "http://other.example/"}));
    Assert.throws(() => new HTTP("http://"));
    Assert.throws(() => new HTTP("http://host:99999/"));
});

function utf8Response(type, text) {
    var body = new TextEncoder().encode(text);

    return {
        head: "HTTP/1.1 200 OK\r\nContent-Type: " + type + "\r\nContent-Length: " + body.length + "\r\n\r\n",
        body: body
    };
}

Tests.registerAsync("HTTP JSON is UTF-8", function(next) {
    var server = fakeServer(function(req, client) {
        var res = utf8Response("application/json", JSON.stringify({text: "é ♥ 😀"}));

        client.write(res.head);
        client.write(res.body.buffer);
    });

    new HTTP(server.url, function(ev) {
        Assert.equal(ev.type, "json");
        Assert.equal(ev.data.text, "é ♥ 😀");
        server.disconnect();
        next();
    });
}, 4000);

Tests.registerAsync("HTTP JSON that isn't JSON is a string", function(next) {
    var server = fakeServer(function(req, client) {
        reply(client, "200 OK", {"Content-Type": "application/problem+json"}, "{not json");
    });
    var h = new HTTP(server.url);

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        Assert.equal(ev.type, "string");
        Assert.equal(ev.data, "{not json");
        server.disconnect();
        next();
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP charset (latin1)", function(next) {
    var server = fakeServer(function(req, client) {
        client.write("HTTP/1.1 200 OK\r\nContent-Type: text/plain; Charset=\"ISO-8859-1\"\r\nContent-Length: 4\r\n\r\n");
        client.write(new Uint8Array([0x63, 0x61, 0x66, 0xE9]).buffer);
    });

    new HTTP(server.url, function(ev) {
        Assert.equal(ev.data, "café");
        server.disconnect();
        next();
    });
}, 4000);

Tests.registerAsync("HTTP progress (text cut in the middle of a character)", function(next) {
    var text = "aé♥😀z";
    var server = fakeServer(function(req, client) {
        var res = utf8Response("text/plain", text);

        // One byte at a time
        client.write(res.head);
        for (let i = 0; i < res.body.length; i++) {
            setTimeout(() => client.write(res.body.slice(i, i + 1).buffer), 30 * (i + 1));
        }
    });
    var progress = "", events = 0;
    var h = new HTTP(server.url);

    h.addEventListener("error", unexpectedError);
    h.addEventListener("progress", function(ev) {
        events++;
        Assert.equal(ev.type, "string");
        Assert.equal(ev.data.indexOf("�"), -1, "Half a character was given");
        progress += ev.data;
    });
    h.addEventListener("response", function(ev) {
        Assert.equal(ev.data, text);
        Assert.equal(progress, text);
        Assert(events > 3, "Expected several progress events, got " + events);
        server.disconnect();
        next();
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP chunked response (trailers, headers sent twice)", function(next) {
    var server = fakeServer(function(req, client) {
        client.write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nX-Twice: one\r\nX-Twice: two\r\n" +
                     "X-Empty:\r\nTransfer-Encoding: chunked\r\nTrailer: X-Checksum\r\n\r\n" +
                     "5\r\nhello\r\n1;ext=1\r\n \r\n5\r\nworld\r\n0\r\nX-Checksum: abc\r\n\r\n");
    });
    var h = new HTTP(server.url);

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function(ev) {
        Assert.equal(ev.data, "hello world");
        Assert.equal(ev.headers["content-type"], "text/plain");
        Assert.equal(ev.headers["x-twice"], "one, two");
        Assert.equal(ev.headers["x-empty"], "");
        // What comes after the body isn't a header
        Assert.equal(ev.headers["x-checksum"], undefined);

        if (server.requests.length == 1) {
            // What follows the trailers is the next response
            h.request();
        } else {
            Assert.equal(server.connections, 1);
            server.disconnect();
            next();
        }
    });

    h.request();
}, 4000);

Tests.registerAsync("HTTP stop() from a progress event", function(next) {
    var server = fakeServer(function(req, client) {
        if (req.url == "/stream") {
            client.write("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nTransfer-Encoding: chunked\r\n\r\n" +
                         "1\r\na\r\n1\r\nb\r\n1\r\nc\r\n");
        } else {
            reply(client, "200 OK", {"Content-Type": "text/plain"}, "after");
        }
    });
    var events = 0;
    var h = new HTTP(server.url + "/stream");

    h.addEventListener("error", unexpectedError);
    h.addEventListener("progress", function(ev) {
        // The three chunks are read together : stopped at the first, the others aren't given
        if (++events == 1) {
            h.stop();
            setTimeout(() => h.request({path: "/"}), 50);
        }
    });
    h.addEventListener("response", function(ev) {
        Assert.equal(ev.data, "after");
        Assert.equal(events, 2, "Progress events went on after stop()");
        server.disconnect();
        next();
    });

    h.request();
}, 4000);

// }}}

// What fetch() reads : the reason of the status, the URL after the redirections, whether there was one
Tests.registerAsync("HTTP response : statusText, url, redirected", function(next) {
    new HTTP(HTTP_TEST_URL + "/redirect?to=" + encodeURIComponent(HTTP_TEST_URL + "/404"), {}, function(ev) {
        Assert.equal(ev.statusCode, 404);
        Assert.strictEqual(ev.statusText, "Not Found");
        Assert.strictEqual(ev.url, HTTP_TEST_URL + "/404");
        Assert.strictEqual(ev.redirected, true);
        next();
    });
}, 5000);

// raw : the bytes, whatever the Content-Type ; and the options of a request aren't the next one's (eval and
// the others were kept until 2026-12-20)
Tests.registerAsync("HTTP request : raw, and options for one request", function(next) {
    var h = new HTTP(HTTP_TEST_URL + "/json");

    h.request({ raw: true }, function(ev) {
        Assert.strictEqual(ev.type, "binary");
        Assert(ev.data instanceof ArrayBuffer);
        Assert.strictEqual(new TextDecoder().decode(ev.data), '{"hello":"world"}');

        setImmediate(function() {
            h.request({ eval: false }, function(ev) {
                Assert.strictEqual(ev.type, "string");

                setImmediate(function() {
                    h.request({}, function(ev) {
                        Assert.strictEqual(ev.type, "json", "eval of the request before isn't kept");
                        Assert.equal(ev.data.hello, "world");
                        next();
                    });
                });
            });
        });
    });
}, 5000);

// {{{ Compressed bodies

function fromHex(hex) {
    return new Uint8Array(hex.match(/../g).map((byte) => parseInt(byte, 16)));
}

// "h\u00e9llo " 20000 times (140000 bytes) : more than what is decoded at once
const GZIP_BODY = fromHex("1f8b08000000000002ffedc5210d00000800b02ac443b0918b1c14a306e237cf9daa8e94244992244992244992244992" +
                "244992244992244992244992244992244992244992244992244992244992244992244992244992244992244992244992" +
                "244992244992244992244992244992244992244992244992244992244992244992244992244992244992244992244992" +
                "244992244992244992244992244992244992244992244992244992244992244992244992244992244992244992244992" +
                "24499224499224499224499224499224499224499224499224499224499224499224499224499224499224499224e973" +
                "07282e9188e0220200");
const BROTLI_BODY = fromHex("5fdf2282df48e9e64dd4686ca9c30ae42d6e8b044e6a08701a");
const GZIP_TEXT = "h\u00e9llo ".repeat(20000);
// {"a":[1,2,3]}, with and without the header of zlib
const DEFLATE_BODIES = [fromHex("789cab564a54b28a36d431d2318ead0500181e037e"), fromHex("ab564a54b28a36d431d2318ead0500")];

function replyBytes(client, headers, bytes) {
    client.write("HTTP/1.1 200 OK\r\nContent-Length: " + bytes.length + "\r\n" + headers + "\r\n\r\n");
    client.write(bytes);
}

Tests.registerAsync("HTTP gzip", function(next) {
    var server = fakeServer(function(req, client) {
        Assert.equal(req.headers["accept-encoding"], "gzip, deflate");
        replyBytes(client, "Content-Type: text/plain\r\nContent-Encoding: gzip", GZIP_BODY);
    });
    var h = new HTTP(server.url), progress = "", left = 2;

    h.addEventListener("error", unexpectedError);
    h.addEventListener("progress", function(ev) {
        progress += ev.data;
        // What the response says is the size of what is compressed
        Assert.equal(ev.total, 0);
    });
    h.addEventListener("response", function(ev) {
        Assert(ev.data === GZIP_TEXT, "Unexpected body");
        Assert(progress === GZIP_TEXT, "Unexpected progress");
        Assert.equal(ev.headers["content-encoding"], "gzip");
        progress = "";

        // Again, on the same connection
        if (--left) {
            setImmediate(() => h.request());
            return;
        }
        Assert.equal(server.connections, 1);
        server.disconnect();
        next();
    });
    h.request();
}, 5000);

Tests.registerAsync("HTTP gzip, byte by byte in chunks", function(next) {
    var server = fakeServer(function(req, client) {
        client.write("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Type: text/plain\r\n" +
                     "Content-Encoding: gzip\r\n\r\n");
        for (let i = 0; i < GZIP_BODY.length; i++) {
            client.write("1\r\n");
            client.write(GZIP_BODY.slice(i, i + 1));
            client.write("\r\n");
        }
        client.write("0\r\n\r\n");
    });

    new HTTP(server.url, {}, function(ev) {
        Assert(ev.data === GZIP_TEXT, "Unexpected body");
        server.disconnect();
        next();
    });
}, 5000);

// Only asked for with TLS, but decoded from anybody
Tests.registerAsync("HTTP brotli", function(next) {
    var server = fakeServer(function(req, client) {
        replyBytes(client, "Content-Type: text/plain\r\nContent-Encoding: br", BROTLI_BODY);
    });

    new HTTP(server.url, {}, function(ev) {
        Assert(ev.data === GZIP_TEXT, "Unexpected body");
        server.disconnect();
        next();
    });
}, 5000);

Tests.registerAsync("HTTP deflate, with and without a header", function(next) {
    var server = fakeServer(function(req, client) {
        replyBytes(client, "Content-Type: application/json\r\nContent-Encoding: deflate",
                   DEFLATE_BODIES[parseInt(req.url.substr(1))]);
    });

    new HTTP(server.url + "/0", {}, function(ev) {
        Assert.equal(ev.data.a.length, 3);
        new HTTP(server.url + "/1", {}, function(ev) {
            Assert.equal(ev.data.a.length, 3);
            server.disconnect();
            next();
        });
    });
}, 5000);

Tests.registerAsync("HTTP compressed body : truncated, corrupt, empty, unknown", function(next) {
    var corrupt = GZIP_BODY.slice();
    corrupt[corrupt.length - 6] ^= 1;

    var bodies = {
        "/truncated": ["gzip", GZIP_BODY.slice(0, 200)],
        "/corrupt": ["gzip", corrupt],
        "/not": ["gzip", fromHex("61626364")],
        "/brotli-truncated": ["br", BROTLI_BODY.slice(0, -3)],
        "/empty": ["gzip", new Uint8Array(0)],
        "/unknown": ["zstd", fromHex("61626364")],
        "/plain": ["identity", fromHex("61626364")],
    };
    var server = fakeServer(function(req, client) {
        let [encoding, bytes] = bodies[req.url];
        replyBytes(client, "Content-Type: text/plain\r\nContent-Encoding: " + encoding, bytes);
    });
    var get = (path) => new Promise((done) => new HTTP(server.url + path, {}, done));

    (async function() {
        for (let path of ["/truncated", "/corrupt", "/not", "/brotli-truncated"]) {
            Assert.equal((await get(path)).errorCode, 2, path);
        }
        Assert.equal((await get("/empty")).error, undefined);
        // The same object, after a compressed response : nothing of it is left
        let h = new HTTP(server.url), ask = (path) => new Promise((done) => {
            setImmediate(() => h.request({path}, done));
        });
        Assert.equal((await ask("/truncated")).errorCode, 2);
        Assert.equal((await ask("/plain")).data, "abcd");
        // Not asked for : as it came
        Assert.equal((await get("/unknown")).data, "abcd");
        server.disconnect();
        next();
    })();
}, 5000);

Tests.registerAsync("HTTP gzip : stopped from a progress event", function(next) {
    var server = fakeServer(function(req, client) {
        replyBytes(client, "Content-Type: text/plain\r\nContent-Encoding: gzip", GZIP_BODY);
    });
    var h = new HTTP(server.url), events = 0;

    h.addEventListener("error", unexpectedError);
    h.addEventListener("response", function() {
        throw new Error("The request was stopped");
    });
    h.addEventListener("progress", function() {
        events++;
        h.stop();
        setTimeout(function() {
            Assert.equal(events, 1);
            server.disconnect();
            next();
        }, 50);
    });
    h.request();
}, 5000);

Tests.registerAsync("HTTP range : what is compressed isn't asked nor decoded", function(next) {
    var server = fakeServer(function(req, client) {
        Assert.equal(req.headers["accept-encoding"], "identity");
        // With and without the header that says which part it is
        client.write("HTTP/1.1 206 Partial Content\r\nContent-Length: 4\r\n" +
                     (req.url == "/" ? "Content-Range: bytes 10-13/100\r\n" : "") +
                     "Content-Type: text/plain\r\nContent-Encoding: gzip\r\n\r\nabcd");
    });

    new HTTP(server.url, {headers: {Range: "bytes=10-13"}}, function(ev) {
        Assert.equal(ev.data, "abcd");
        new HTTP(server.url + "/other", {headers: {Range: "bytes=10-13"}}, function(ev) {
            Assert.equal(ev.data, "abcd");
            server.disconnect();
            next();
        });
    });
}, 5000);

// }}}

// {{{ stream: true, the body is taken with read()
function text(bytes) {
    return new TextDecoder().decode(bytes);
}

/* What is left of a body : its size, the biggest chunk, and whether each byte is pattern(offset) */
async function readAll(http, pattern) {
    const ret = {total: 0, biggest: 0, ordered: true};

    for (let chunk; (chunk = await http.read()) !== null;) {
        for (let i = 0; i < chunk.length && ret.ordered; i += 97) {
            ret.ordered = chunk[i] === pattern(ret.total + i);
        }
        ret.total += chunk.length;
        ret.biggest = Math.max(ret.biggest, chunk.length);
    }

    return ret;
}

function patternBytes(size) {
    const bytes = new Uint8Array(size);

    for (let i = 0; i < size; i++) {
        bytes[i] = i % 251;
    }

    return bytes;
}

const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

/* More than a stream keeps, and than what the system does */
const STREAM_SIZE = 24 * 1024 * 1024 + 7;

Tests.registerAsync("HTTP stream, as it comes", function(next) {
    const server = fakeServer((req, client) => {
        client.write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nTransfer-Encoding: chunked\r\n\r\n");
        setTimeout(() => client.write("3\r\none\r\n"), 30);
        setTimeout(() => client.write("3\r\ntwo\r\n0\r\n\r\n"), 90);
    });
    const http = new HTTP(server.url + "/");
    const events = [];

    http.addEventListener("error", unexpectedError);
    http.addEventListener("progress", () => events.push("progress"));
    http.addEventListener("response", (ev) => events.push("response", ev.data, ev.type, ev.statusCode));
    http.addEventListener("headers", (ev) => {
        Assert.equal(ev.statusCode, 200);
        Assert.throws(() => http.read(), "Two reads at once");
        events.push("headers");
    });

    (async () => {
        http.request({stream: true});
        const first = await http.read();
        Assert.equal(first instanceof Uint8Array, true, "Not a Uint8Array");
        Assert.equal(text(first), "one");
        Assert.equal(events.join(), "headers", "Not only the headers before the end");
        Assert.equal(text(await http.read()), "two");
        Assert.equal(await http.read(), null);
        Assert.equal(await http.read(), null, "The end is told once");
        Assert.equal(JSON.stringify(events), '["headers","response",null,null,200]');
        server.disconnect();
        next();
    })();
}, 5000);

/* Whoever doesn't read makes the server wait, for as long as it takes, and gets everything */
Tests.registerAsync("HTTP stream, read slowly", async function(next) {
    const bytes = patternBytes(STREAM_SIZE);
    const server = fakeServer((req, client) => {
        client.write("HTTP/1.1 200 OK\r\nContent-Length: " + (req.url === "/big" ? STREAM_SIZE : 2) + "\r\n\r\n");
        client.write(req.url === "/big" ? bytes : "ok");
    });
    const http = new HTTP(server.url + "/big");
    let ended = 0;

    http.addEventListener("error", unexpectedError);
    http.addEventListener("response", () => ended++);

    /* A silence that is ours isn't one of the server */
    http.request({stream: true, timeout: 150});
    await wait(500);
    Assert.equal(ended, 0, "The whole body was read before it was asked for");

    const got = await readAll(http, (i) => i % 251);

    Assert.equal(got.total, STREAM_SIZE);
    Assert.equal(got.ordered, true, "Not what was sent");
    Assert.equal(got.biggest <= 1536 * 1024, true, "Too much was kept: " + got.biggest);
    Assert.equal(ended, 1);

    /* The connection isn't left paused */
    http.request({stream: true, path: "/small"});
    Assert.equal(text(await http.read()), "ok");
    Assert.equal(await http.read(), null);
    Assert.equal(server.connections, 1, "The connection wasn't kept");
    server.disconnect();
    next();
}, 10000);

/* The end of the connection is the one of the body, and came long before it's read */
Tests.registerAsync("HTTP stream, until the connection ends", async function(next) {
    const bytes = patternBytes(3 * 1024 * 1024);
    const server = fakeServer((req, client) => {
        client.write("HTTP/1.1 200 OK\r\n\r\n");
        client.write(bytes);
        client.disconnect();
    });
    const http = new HTTP(server.url + "/");

    http.addEventListener("error", unexpectedError);
    http.request({stream: true});
    await wait(200);

    const got = await readAll(http, (i) => i % 251);

    Assert.equal(got.total, bytes.length);
    Assert.equal(got.ordered, true, "Not what was sent");
    server.disconnect();
    next();
}, 5000);

/* 64 MB of zeros */
const BROTLI_ZEROS = fromHex("cfffff7ff82700e2b14020f7fe9ffffffff04f00c4610180eefd3fffffffe19f0088c32200ddfbfffcffffc73f0110870500baf7ff");

Tests.registerAsync("HTTP stream, a few bytes that decode to a lot", async function(next) {
    const server = fakeServer((req, client) => replyBytes(client, "Content-Encoding: br", BROTLI_ZEROS));
    const http = new HTTP(server.url + "/");
    let ended = false;

    http.addEventListener("error", unexpectedError);
    http.addEventListener("response", () => { ended = true; });
    http.request({stream: true});
    await wait(100);
    Assert.equal(ended, false, "All of it was decoded before it was asked for");

    const got = await readAll(http, () => 0);

    Assert.equal(got.total, 64 * 1024 * 1024);
    Assert.equal(got.ordered, true, "Not zeros");
    Assert.equal(got.biggest <= 1536 * 1024, true, "Too much was kept: " + got.biggest);
    server.disconnect();
    next();
}, 10000);

Tests.registerAsync("HTTP stream, cut", async function(next) {
    const server = fakeServer((req, client) => {
        client.write("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nhello");
        setTimeout(() => client.disconnect(), 50);
    });
    const http = new HTTP(server.url + "/");
    let errors = 0;

    http.addEventListener("error", () => errors++);
    http.addEventListener("response", () => { throw new Error("A body that was cut isn't a response"); });
    http.request({stream: true});
    Assert.equal(text(await http.read()), "hello");

    for (let i = 0; i < 2; i++) {
        let error = null;

        try {
            await http.read();
        } catch (e) {
            error = e;
        }

        Assert.equal(error instanceof Error, true, "The end was told instead of the error");
        Assert.equal(error.errorCode, 3);
    }

    Assert.equal(errors, 1);
    server.disconnect();
    next();
}, 5000);

Tests.registerAsync("HTTP stream, stopped", async function(next) {
    const server = fakeServer((req, client) => {
        if (req.url === "/whole") {
            reply(client, "200 OK", "", "whole");
        } else {
            client.write("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nhello");
        }
    });
    const http = new HTTP(server.url + "/");

    http.addEventListener("error", unexpectedError);
    http.request({stream: true});
    Assert.equal(text(await http.read()), "hello");

    /* While a read waits, and from what a read led to */
    setTimeout(() => http.stop(), 20);
    let stopped = null;
    await http.read().catch((e) => { stopped = e; });
    Assert.equal(stopped instanceof Error, true, "The read wasn't told");

    http.request({stream: true, path: "/whole"});
    Assert.equal(text(await http.read()), "whole");
    http.stop();

    /* The next request doesn't have the option of this one */
    http.addEventListener("response", (ev) => {
        Assert.equal(ev.data, "whole");
        Assert.throws(() => http.read(), "read() without a stream");
        server.disconnect();
        next();
    });
    http.request({path: "/whole", eval: false});
}, 5000);

/* What came before the error is given, however slowly it's read, then the error */
Tests.registerAsync("HTTP stream, cut and read slowly", async function(next) {
    const bytes = patternBytes(3 * 1024 * 1024);
    const server = fakeServer((req, client) => {
        if (req.url === "/cut") {
            client.write("HTTP/1.1 200 OK\r\nContent-Length: 10000000\r\n\r\n");
            client.write(bytes);
            client.disconnect();
        } else {
            /* A chunk, then what isn't one */
            client.write("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n" + bytes.length.toString(16) + "\r\n");
            client.write(bytes);
            client.write("\r\nnot a size\r\n");
        }
    });

    for (const [path, code] of [["/cut", 3], ["/corrupt", 2]]) {
        const http = new HTTP(server.url + path);
        let total = 0, ordered = true, error = null;

        http.addEventListener("response", () => { throw new Error("Not a whole response"); });
        http.request({stream: true});
        await wait(100);

        try {
            for (let chunk; (chunk = await http.read()) !== null;) {
                ordered = ordered && chunk[0] === total % 251;
                total += chunk.length;
                await wait(20);
            }
        } catch (e) {
            error = e;
        }

        Assert.equal(total, bytes.length, "Not all that came before the error: " + path);
        Assert.equal(ordered, true, "Not what was sent");
        Assert.equal(error && error.errorCode, code);
    }

    server.disconnect();
    next();
}, 10000);

Tests.registerAsync("HTTP stream, gzip read slowly", async function(next) {
    /* A gzip can be several */
    const count = 30;
    const server = fakeServer((req, client) => {
        client.write("HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\nContent-Length: " + count * GZIP_BODY.length + "\r\n\r\n");
        for (let i = 0; i < count; i++) {
            client.write(GZIP_BODY);
        }
    });
    const http = new HTTP(server.url + "/");
    const expected = new TextEncoder().encode(GZIP_TEXT);

    http.addEventListener("error", unexpectedError);
    http.request({stream: true});
    await wait(100);

    const got = await readAll(http, (i) => expected[i % expected.length]);

    Assert.equal(got.total, count * expected.length);
    Assert.equal(got.ordered, true, "Not what was sent");
    Assert.equal(got.biggest <= 1536 * 1024, true, "Too much was kept: " + got.biggest);
    server.disconnect();
    next();
}, 5000);

/* From what a read led to, with some of the first response still to decode */
Tests.registerAsync("HTTP stream, another request instead of the rest", async function(next) {
    const server = fakeServer((req, client) => {
        if (req.url === "/zeros") {
            replyBytes(client, "Content-Encoding: br", BROTLI_ZEROS);
        } else {
            reply(client, "200 OK", "", "another");
        }
    });
    const http = new HTTP(server.url + "/zeros");

    http.addEventListener("error", unexpectedError);
    http.request({stream: true});
    await wait(50);
    await http.read();
    await http.read();
    http.stop();
    http.request({stream: true, path: "/another"});
    Assert.equal(text(await http.read()), "another");
    Assert.equal(await http.read(), null);
    server.disconnect();
    next();
}, 5000);

/* What OpenSSL has decrypted when the socket is paused has no event of its own */
Tests.registerAsync("HTTP stream, https read slowly", async function(next) {
    const bytes = patternBytes(6 * 1024 * 1024 + 7);
    const http = new HTTP(HTTP_TEST_SECURE_URL + "/echo");

    http.addEventListener("error", unexpectedError);
    http.request({stream: true, rejectUnauthorized: false, method: "POST", data: bytes});

    /* The first part, so that the rest comes while nothing is read */
    const first = await http.read();
    Assert.equal(first[0], 0);
    await wait(200);

    const got = await readAll(http, (i) => (first.length + i) % 251);

    Assert.equal(first.length + got.total, bytes.length);
    Assert.equal(got.ordered, true, "Not what was sent");
    next();
}, 10000);
// }}}
