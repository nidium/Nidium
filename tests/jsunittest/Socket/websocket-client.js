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
