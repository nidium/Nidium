/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.registerAsync("Websocket - Echo local server (plain)", function(next) {
    var server = new WebSocketServer("ws://127.0.0.1:9099/");
    var done = false;

    server.onopen = function(client) {
        client.send("hello !");
    }

    server.onmessage = function(client, ev) {
        Assert.equal(ev.data, "hello !");

        done = true;
        client.close();
    }

    server.onclose = function(client) {
        Assert.equal(done, true);
        next();
    }

    var wsclient = new WebSocket("ws://127.0.0.1:9099/");

    wsclient.onopen = function() {
        
    }

    wsclient.onmessage = function(ev) {
        Assert.equal(ev.data, "hello !");
        wsclient.send(ev.data);
    }

    wsclient.onclose = function() {
    }

}, 3000);


Tests.registerAsync("Websocket - Many clients (plain)", function(next) {
    var server = new WebSocketServer("ws://127.0.0.1:9101/");
    var count = 0;
    var close = 0;
    var total = 100;

    server.onopen = function(client) {
        client.send("hello !");
    }

    server.onmessage = function(client, ev) {
        Assert.equal(ev.data, "hello !");

        count++;
        client.close();
    }

    server.onclose = function(client) {
        
        close++;

        if (count == total && close == total) {
            next();
        }
    }

    for (var i = 0; i < total; i++) {
        let wsclient = new WebSocket("ws://127.0.0.1:9101/");

        wsclient.onopen = function() {
            
        }

        wsclient.onmessage = function(ev) {
            Assert.equal(ev.data, "hello !");

            this.send(ev.data);
        }

        wsclient.onclose = function() {

        }
    };


}, 1000);


Tests.registerAsync("Websocket - Client object used after close", function(next) {
    var server = new WebSocketServer("ws://127.0.0.1:9103/");

    server.onopen = function(client) {
        client.close();
    }

    server.onclose = function(client) {
        // The connection is gone, the object is still in the hands of the script
        setTimeout(function() {
            Assert.equal(client.send("too late"), -1);
            client.close();

            next();
        }, 50);
    }

    var wsclient = new WebSocket("ws://127.0.0.1:9103/");

}, 3000);

/*
    A client that is a socket, which sends what a browser does for a long
    message : several frames, the last one with FIN, and a ping between them.
*/
Tests.registerAsync("Websocket - A message in several frames", function(next) {
    var server = new WebSocketServer("ws://127.0.0.1:9100/");
    var messages = [];
    var sent = false;

    function frame(opcode, fin, text) {
        var key = [0x12, 0x34, 0x56, 0x78];
        var out = [(fin ? 0x80 : 0) | opcode, 0x80 | text.length].concat(key);

        for (var i = 0; i < text.length; i++) {
            out.push(text.charCodeAt(i) ^ key[i % 4]);
        }

        return out;
    }

    server.onmessage = function(client, ev) {
        messages.push(ev.data);

        if (messages.length == 2) {
            Assert.equal(messages[0], "hello world");
            Assert.equal(messages[1], "ok");

            raw.disconnect();
            next();
        }
    }

    var raw = new Socket("127.0.0.1", 9100).connect();

    raw.onconnect = function() {
        raw.write("GET / HTTP/1.1\r\nHost: 127.0.0.1:9100\r\nUpgrade: websocket\r\n"
                  + "Connection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                  + "Sec-WebSocket-Version: 13\r\n\r\n");
    }

    raw.onread = function(data) {
        if (sent) {
            return;
        }
        sent = true;

        Assert(data.indexOf(" 101 ") != -1, "The handshake was refused : " + data);

        raw.write(new Uint8Array([].concat(
            frame(0x1, false, "hello"),
            frame(0x0, false, " wor"),
            frame(0x9, true, ""),
            frame(0x0, true, "ld"),
            frame(0x1, true, "ok"))).buffer);
    }
}, 3000);

// It has no TLS : it used to accept this URL and to speak in clear
Tests.register("Websocket - a server with wss:// throws", function() {
    Assert.throws(function() { new WebSocketServer("wss://127.0.0.1:9102/"); });

    // Nothing listens there
    var server = new Socket("127.0.0.1", 9102).listen();
    server.disconnect();
});

// Both sides cut a string at its first NUL
Tests.registerAsync("Websocket - NUL in a string", function(next) {
    var text = "ab\0c\u00e9d", done = false;
    var server = new WebSocketServer("ws://127.0.0.1:9147/");
    var client = new WebSocket("ws://127.0.0.1:9147/");

    server.onopen = function(peer) {
        peer.send(text);
    };

    client.onmessage = function(ev) {
        Assert.strictEqual(ev.data, text, "from the server");
        client.send(text);
    };

    server.onmessage = function(peer, ev) {
        Assert.strictEqual(ev.data, text, "from the client");
        done = true;
        peer.close();
    };

    server.onclose = function() {
        Assert.equal(done, true);
        next();
    };
}, 3000);

// One request was enough to crash the server
Tests.registerAsync("Websocket - a key that is too long is refused", function(next) {
    var server = new WebSocketServer("ws://127.0.0.1:9149/");
    var client = new Socket("127.0.0.1", 9149).connect();
    var answer = "";

    server.onopen = function() {
        throw new Error("It isn't a handshake");
    };

    client.onconnect = function() {
        client.write("GET / HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                     + "Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + "A".repeat(40) + "\r\n\r\n");
    };

    client.onread = function(data) {
        answer += data;
        if (answer.includes("\r\n\r\n")) {
            Assert.equal(answer.startsWith("HTTP/1.1 426"), true, answer);
            client.disconnect();
            next();
        }
    };
}, 3000);
