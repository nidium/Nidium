/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.registerAsync("WebSocket echo (plain)", function(next) {
    var done = false;
    var client = new WebSocket(WS_TEST_URL);

    client.onopen = function() {
        client.send("echo me");
    }

    client.onmessage = function(ev) {
        Assert.equal(ev.data, "echo me");
        client.close();
        done = true;
    }

    client.onclose = function() {
        Assert.equal(done, true, "Connection has been closed before the end of test");
        next();
    }
}, 3000);


Tests.registerAsync("WebSocket echo (Secure)", function(next) {
    var done = false;
    var client = new WebSocket(WS_TEST_SECURE_URL, {rejectUnauthorized: false});

    client.onopen = function() {
        client.send("echo me");
    }

    client.onmessage = function(ev) {
        Assert.equal(ev.data, "echo me");
        client.close();
        done = true;
    }

    client.onclose = function() {
        Assert.equal(done, true, "Connection has been closed before the end of test");
        next();
    }
}, 3000);

Tests.registerAsync("WebSocket (untrusted certificate)", function(next) {
    var client = new WebSocket(WS_TEST_SECURE_URL);

    client.onopen = function() {
        throw new Error("The certificate should have been refused");
    }

    client.onclose = function() {
        next();
    }
}, 3000);

Tests.registerAsync("WebSocket echo (binary)", function(next) {
    var done = false;
    var client = new WebSocket(WS_TEST_URL);

    client.onopen = function() {
        client.send(new Uint8Array([42, 90]).buffer);
    }

    client.onmessage = function(ev) {
        Assert.equal(ev.data instanceof ArrayBuffer, true, "Data should be an ArrayBuffer");
        Assert.equal(ev.data.byteLength, 2, "ArrayBuffer length should be 2");

        var v = new Uint8Array(ev.data);

        Assert.equal(v[0], 42);
        Assert.equal(v[1], 90);

        client.close();
        done = true;
    }

    client.onclose = function() {
        Assert.equal(done, true, "Connection has been closed before the end of test");
        next();
    }
}, 3000);

Tests.registerAsync("WebSocket send() leaves its ArrayBuffer as it is", function(next) {
    var done = false;
    var client = new WebSocket(WS_TEST_URL);
    var bytes = new Uint8Array(1000);

    for (var i = 0; i < bytes.length; i++) {
        bytes[i] = i & 0xff;
    }

    function check(what, v) {
        Assert.equal(v.length, bytes.length, what + " : length");

        for (var i = 0; i < v.length; i++) {
            if (v[i] != (i & 0xff)) {
                Assert.equal(v[i], i & 0xff, what + " : byte " + i);
            }
        }
    }

    client.onopen = function() {
        client.send(bytes.buffer);

        /* A client masks what it sends : in a copy, not in the buffer of the script */
        check("the buffer after send()", bytes);
    }

    client.onmessage = function(ev) {
        check("what came back", new Uint8Array(ev.data));

        client.close();
        done = true;
    }

    client.onclose = function() {
        Assert.equal(done, true, "Connection has been closed before the end of test");
        next();
    }
}, 3000);

Tests.registerAsync("WebSocket : the headers of the handshake", function(next) {
    var received = "";
    var server = new Socket("127.0.0.1", 9041).listen();

    server.onread = function(client, data) {
        received += data;

        if (received.indexOf("\r\n\r\n") == -1) {
            return;
        }

        var lines = received.split("\r\n");

        Assert(lines.indexOf("Authorization: Bearer abc") > 0, received);
        Assert(lines.indexOf("X-Number: 12") > 0, received);
        Assert(received.indexOf("X-Nothing") == -1, received);
        Assert(received.indexOf("Sec-WebSocket-Key: ") > 0, received);
        client.disconnect();
    };

    var client = new WebSocket("ws://127.0.0.1:9041/somewhere?a=b", {
        headers: {"Authorization": "Bearer abc", "X-Number": 12, "X-Nothing": undefined}
    });

    client.onclose = function() {
        Assert(received != "", "The server was asked");
        server.disconnect();
        next();
    };
}, 3000);

Tests.register("WebSocket : invalid headers", function() {
    [{"X-A": "b\r\nX-C: d"}, {"X A": "b"}, {"Host": "other"}, {"Sec-WebSocket-Key": "a"}, "X-A: b"].forEach(function(headers) {
        var error = null;

        try {
            new WebSocket("ws://127.0.0.1:9041/", {headers: headers});
        } catch (e) {
            error = e;
        }

        Assert(error !== null, JSON.stringify(headers) + " should have been refused");
    });
});

/* In the frontend WebSocket is the one of the web, over the native one */
if (typeof EventTarget == "function" && WebSocket.prototype instanceof EventTarget) {
    Tests.registerAsync("WebSocket : the interface of the web", function(next) {
        var seen = [];
        var client = new WebSocket(WS_TEST_URL);

        Assert.equal(client.readyState, WebSocket.CONNECTING);
        Assert.equal(client.url.indexOf("ws://"), 0, client.url);
        Assert.throws(function() { client.send("too early"); });

        client.addEventListener("open", function() {
            seen.push("open");
            Assert.equal(client.readyState, client.OPEN);
            client.send(new Uint8Array([0, 42, 90, 0]).subarray(1, 3));
        });

        client.addEventListener("message", function(ev) {
            seen.push("message");
            Assert(ev instanceof MessageEvent);
            Assert.equal(new Uint8Array(ev.data).join(), "42,90");
            client.close();
            Assert.equal(client.readyState, WebSocket.CLOSING);
        });

        client.addEventListener("error", function() { seen.push("error"); });

        client.addEventListener("close", function(ev) {
            seen.push("close");
            Assert(ev instanceof CloseEvent && ev.wasClean);
            Assert.equal(client.readyState, WebSocket.CLOSED);
            Assert.equal(seen.join(), "open,message,close");
            client.send("nothing, and no error");
            next();
        });
    }, 3000);

    Tests.registerAsync("WebSocket : a connection that fails", function(next) {
        var seen = [];
        var client = new WebSocket("ws://127.0.0.1:1/");

        client.onopen = client.onerror = function(ev) { seen.push(ev.type); };
        client.onclose = function(ev) {
            Assert.equal(seen.join(), "error");
            Assert.equal(ev.wasClean, false);
            Assert.equal(ev.code, 1006);
            next();
        };
    }, 3000);

    Tests.registerAsync("WebSocket : closed before it's connected", function(next) {
        var client = new WebSocket(WS_TEST_URL);

        client.onopen = function() { throw new Error("It was closed"); };
        client.onclose = function() { next(); };
        client.close();
    }, 3000);
}

Tests.registerAsync("WebSocket : the protocols of the handshake", function(next) {
    var server = new Socket("127.0.0.1", 9042).listen();
    var received = "";

    server.onread = function(client, data) {
        received += data;

        if (received.indexOf("\r\n\r\n") > 0) {
            client.disconnect();
        }
    };

    var ws = new WebSocket("ws://127.0.0.1:9042/", typeof EventTarget == "function" ? ["a", "b"] : "a, b");

    ws.onclose = function() {
        Assert(received.indexOf("\r\nSec-WebSocket-Protocol: a, b\r\n") > 0, received);
        server.disconnect();
        next();
    };
}, 3000);

// There is no socket to write to yet : it crashed
Tests.registerAsync("WebSocket - close() and ping() before the connection", function(next) {
    var server = new WebSocketServer("ws://127.0.0.1:9148/");
    var client = new WebSocket("ws://127.0.0.1:9148/");
    var returned = false;

    client.onopen = function() {
        throw new Error("It was closed before");
    };

    client.onclose = function() {
        Assert.equal(returned, true, "not called by close() itself");
        next();
    };

    client.ping();
    client.close();
    client.close();
    returned = true;
}, 3000);

// The answer of the server is on its way when it's closed
Tests.registerAsync("WebSocket - close() before the end of the handshake", function(next) {
    var server = new WebSocketServer("ws://127.0.0.1:9152/");
    var client = new WebSocket("ws://127.0.0.1:9152/");
    var opened = false;

    client.onopen = function() {
        opened = true;
    };

    client.onclose = function() {
        Assert.equal(opened, false);
        next();
    };

    server.onopen = function() {
        client.close();
    };
}, 3000);

// connect() fails at once : the object thought it had a socket
Tests.registerAsync("WebSocket - an address that can't be reached", function(next) {
    var client = new WebSocket("ws://255.255.255.255:1/");

    client.onclose = function() {
        client.close();
        next();
    };
}, 3000);

// The other end refuses a text that isn't UTF-8, which half a pair of surrogates can't be
Tests.registerAsync("WebSocket - half a pair of surrogates", function(next) {
    var server = new WebSocketServer("ws://127.0.0.1:9153/");
    var client = new WebSocket("ws://127.0.0.1:9153/");
    var got = [];

    server.onmessage = function(peer, ev) {
        peer.send(ev.data + "\ud83d");
    };
    client.onopen = function() {
        client.send("a\ud83db \u00e9\ud83d\ude00");
    };
    client.onmessage = function(ev) {
        got.push(ev.data);
        client.close();
    };
    client.onclose = function() {
        Assert.equal(got[0], "a\ufffdb \u00e9\ud83d\ude00\ufffd");
        next();
    };
}, 3000);
