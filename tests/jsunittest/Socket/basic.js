/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/


Tests.registerAsync("Socket connect", function(next) {
    var client = new Socket(TESTS_SERVER_HOST, TESTS_SERVER_PORT).connect();

    client.onconnect = function() {
        Assert.equal(client, this);
        client.disconnect();
        next();
    }
}, 500);

Tests.registerAsync("Socket listen", function(next) {
    var server = new Socket("127.0.0.1", 9027).listen();

    var client = new Socket("127.0.0.1", 9027).connect();
    var done = false;

    server.onaccept = function(new_client) {
        new_client.foo = "bar";
        new_client.write("data");

        Assert.equal(new_client.ip, "127.0.0.1");
    }

    client.onread = function(data) {
        Assert.equal(data, "data");
        this.write("reply");
    }

    server.onread = function(new_client, data) {
        Assert.equal(data, "reply");
        Assert.equal(new_client.foo, "bar");

        new_client.disconnect();
        done = true;
    }

    client.ondisconnect = function() {
        Assert.equal(done, true);
        next();
    }

}, 500);


Tests.registerAsync("Socket framing", function(next) {
    var server = new Socket("127.0.0.1", 9028).listen();
    var client = new Socket("127.0.0.1", 9028).connect();

    server.readline = true;
    client.readline = true;

    var done = 0;

    const datainc = "lastframe\n";

    server.onaccept = function(new_client) {
        new_client.write("data");
        setTimeout(function() {
            new_client.write("data2\nframe2\n");

            for (let i = 0; i < datainc.length; i++) {
                setTimeout(function(pos) {
                    new_client.write(datainc[pos]);
                }, 50 * i, i);
            }
        }, 100);
    }

    client.onread = function(data) {
        if (done == 0) {
            Assert.equal(data, "datadata2");

        } else if (done == 1) {
            Assert.equal(data, "frame2");
        } else if (done == 2) {
            Assert.equal(data, "lastframe");
            this.disconnect();
            next();
        }

        done++;
    }

    server.onread = function(new_client, data) {

    }

    client.ondisconnect = function() {

    }

}, 3000);


/*
    A client of a server handles its own reads when it has an onread of its
    own, and the server handles the reads of the clients that don't. Until
    2026-12-31 the server handled every one of them, and what a client had was
    never called (issue 76).
*/
Tests.registerAsync("Socket onread of the connection", function(next) {
    var server = new Socket("127.0.0.1", 9033).listen();
    var second = null;
    var ownHandler = true;
    var seen = [];

    server.onaccept = function(peer) {
        if (!ownHandler) {
            return;
        }

        peer.onread = function(data) {
            Assert.equal(this, peer, "the connection handles its own read");
            seen.push("peer:" + data);

            // The next one leaves its reads to the server
            ownHandler = false;
            second = new Socket("127.0.0.1", 9033).connect();
            second.onconnect = function() {
                this.write("b");
            };
        };
    };

    server.onread = function(peer, data) {
        Assert.equal(typeof peer.onread, "undefined",
            "the server reads for the connections that have no onread");
        seen.push("server:" + data);

        Assert.equal(seen.join(" "), "peer:a server:b");

        first.disconnect();
        second.disconnect();
        server.disconnect();
        next();
    };

    var first = new Socket("127.0.0.1", 9033).connect();
    first.onconnect = function() {
        this.write("a");
    };
}, 2000);

// The frames of readline are given out by a path of their own
Tests.registerAsync("Socket onread of the connection (readline)", function(next) {
    var server = new Socket("127.0.0.1", 9034).listen();
    var frames = [];
    var serverRead = 0;

    server.readline = true;

    server.onaccept = function(peer) {
        peer.onread = function(data) {
            Assert.equal(this, peer);
            frames.push(data);

            if (frames.length < 2) {
                return;
            }

            Assert.equal(frames.join(","), "one,two");
            Assert.equal(serverRead, 0, "the server read none of the frames");

            client.disconnect();
            server.disconnect();
            next();
        };
    };

    server.onread = function(peer, data) {
        serverRead++;
    };

    var client = new Socket("127.0.0.1", 9034).connect();
    client.onconnect = function() {
        this.write("one\ntwo\n");
    };
}, 2000);

/*
    A connection is told when its socket took what was written, and when it
    closed. A server had no drain at all until 2026-12-31 : it was turned off
    (a TODO of the initial import) because the one callback reads whichever
    socket drained, and it read every one of them as the socket of a server.
*/
Tests.registerAsync("Socket ondrain and ondisconnect of the connection", function(next) {
    var server = new Socket("127.0.0.1", 9035).listen();
    // More than a socket takes at once : the rest waits, and drains
    var big = new Uint8Array(16 * 1024 * 1024);
    var drained = false;
    var serverTold = 0;

    server.onaccept = function(peer) {
        peer.ondrain = function() {
            Assert.equal(this, peer, "the connection is what drained");
            drained = true;
            this.disconnect();
        };

        peer.ondisconnect = function() {
            Assert.equal(this, peer);
            Assert.equal(drained, true, "it drained before it closed");
            Assert.equal(serverTold, 0, "the server was told of neither");

            client.disconnect();
            server.disconnect();
            next();
        };

        /*
            In four parts, as the sendFile test writes it : Windows takes a
            whole write while its buffer isn't full, and makes the next ones
            wait. Whichever of them waits, the socket drains once it's sent.
        */
        var quarter = big.length / 4;
        var queued = 0;

        for (let i = 0; i < 4; i++) {
            queued = Math.max(queued,
                peer.write(big.buffer.slice(i * quarter, (i + 1) * quarter)));
        }

        Assert(queued > 0, "16 MB went out without any of it waiting");
    };

    server.ondrain = function(peer) {
        serverTold++;
    };

    server.ondisconnect = function(peer) {
        serverTold++;
    };

    var client = new Socket("127.0.0.1", 9035).connect();

    client.binary = true;
    client.onread = function(data) {
        // Read it and drop it : the server drains once this has it all
    };
}, 20000);

Tests.registerAsync("Socket sendFile between two writes", function(next) {
    // 2 MB : more than a socket takes at once, the rest is read as it's sent
    var path = __dirname + "../AV/test.mp3";
    var file = new Uint8Array(File.readSync(path, {encoding: null}));
    /*
        16 MB, written in four parts: more than the socket takes (Windows
        takes a whole write while its buffer isn't full: the next ones wait)
    */
    var big = new Uint8Array(16 * 1024 * 1024);
    for (let i = 0; i < big.length; i++) big[i] = (i * 7 + (i >> 12)) & 0xFF;

    var lt = new Uint8Array(["<".charCodeAt(0)]), gt = new Uint8Array([">".charCodeAt(0)]);
    var join = function(parts) {
        var len = 0, pos = 0;
        parts.forEach(function(p) { len += p.length; });
        var all = new Uint8Array(len);
        parts.forEach(function(p) { all.set(p, pos); pos += p.length; });
        return all;
    };

    // What each step sends, and what the client must get for it
    var steps = [
        { send: function(c) { c.write("<"); c.sendFile(path); c.write(">"); },
          expected: join([lt, file, gt]) },
        { send: function(c) { writeBig(c); },
          expected: big },
        { send: function(c) { c.sendFile(path); writeBig(c); c.sendFile(path); },
          expected: join([file, big, file]) },
    ];
    var writeBig = function(c) {
        var quarter = big.length / 4;
        for (let i = 0; i < 4; i++) {
            c.write(big.buffer.slice(i * quarter, (i + 1) * quarter));
        }
    };
    var step = 0, received = null, got = 0, peer = null;

    var start = function() {
        received = new Uint8Array(steps[step].expected.length);
        got = 0;
        steps[step].send(peer);
    };

    var server = new Socket("127.0.0.1", 9032).listen();
    var client = new Socket("127.0.0.1", 9032).connect();

    client.binary = true;

    server.onaccept = function(new_client) {
        peer = new_client;
        start();
    }

    client.onread = function(data) {
        var bytes = new Uint8Array(data);
        var expected = steps[step].expected;

        Assert(got + bytes.length <= received.length, "More than what was sent at step " + step);
        received.set(bytes, got);
        got += bytes.length;

        if (got < received.length) {
            return;
        }

        for (let i = 0; i < expected.length; i++) {
            if (received[i] != expected[i]) {
                throw new Error("Step " + step + ": the data differs at byte " + i);
            }
        }

        if (++step < steps.length) {
            start();
            return;
        }

        client.disconnect();
        server.disconnect();
        next();
    }
}, 15000);

Tests.register("Socket listen twice on the same port fails", function() {
    var first = new Socket("127.0.0.1", 9043).listen();
    var second = new Socket("127.0.0.1", 9043);
    var failed = false;
    try {
        second.listen();
    } catch (e) {
        failed = true;
    }
    Assert.strictEqual(failed, true, "the second listen() throws");

    /*
        A socket whose listen() failed has nothing left of it, and listens once
        the port is free. Until 2026-12-19 it kept its native socket until it
        was collected, and the loop then closed its descriptor a second time :
        the one of whatever the process had opened since (the loop has the test
        of that, Socket.ListenThatFailsClosesItsDescriptorOnce).
    */
    first.disconnect();
    Assert.strictEqual(second.listen(), second, "listen() again, once the port is free");
    second.disconnect();
});

/*
    A server that is closed has no native socket anymore. Until 2026-12-25 it
    kept a pointer to the one the loop had freed : it couldn't listen() again,
    and the application crashed when it ended.
*/
Tests.registerAsync("Socket listen again once closed", function(next) {
    var server = new Socket("127.0.0.1", 9044).listen();

    server.disconnect();
    Assert.strictEqual(server.disconnect(), -1, "it's closed already");

    // The loop frees the native socket
    setTimeout(function() {
        Assert.strictEqual(server.listen(), server);

        server.onaccept = function(peer) {
            peer.disconnect();
            server.disconnect();
            next();
        };

        new Socket("127.0.0.1", 9044).connect();
    }, 50);
}, 2000);

Tests.registerAsync("Socket ssl (untrusted certificate)", function(next) {
    var connect = function(options, callback) {
        var socket = new Socket(TESTS_SERVER_HOST, TESTS_SERVER_SECURE_PORT), data = "";

        socket.encoding = "utf8";
        socket.onconnect = function() {
            socket.write("GET /http/hello HTTP/1.0\r\n\r\n");
        };
        socket.onread = function(chunk) {
            data += chunk;
        };
        socket.ondisconnect = function() {
            callback(data);
        };
        socket.connect("ssl", 0, options);
    };

    connect({}, function(data) {
        Assert.equal(data, "", "The certificate should have been refused");

        connect({rejectUnauthorized: false}, function(data) {
            Assert(/Hello World/.test(data), "Unexpected response : " + data);
            next();
        });
    });
}, 5000);

// There is no TLS server : it listened in clear
Tests.register("Socket listen (protocol that isn't supported)", function() {
    ["ssl", "foo"].forEach(function(protocol) {
        Assert.throws(function() {
            new Socket("127.0.0.1", 9148).listen(protocol);
        });
    });

    var server = new Socket("127.0.0.1", 9148).listen("tcp");
    server.disconnect();
});

/*
    The strings go whole, whatever they contain (they stopped at their first
    NUL), and a view sends the bytes it shows, not its whole buffer
*/
Tests.registerAsync("Socket write (NUL in a string, typed arrays)", function(next) {
    var send = function(socket) {
        var bytes = new Uint8Array([9, 1, 0, 2, 9]);

        socket.write("a\0\u00e9\0");
        socket.write(bytes.subarray(1, 4));
        socket.write(new DataView(bytes.buffer, 3, 1));
        socket.write(new Uint16Array([0x0303]));
        socket.write(bytes.buffer);
    };
    var expected = "97,0,195,169,0,1,0,2,2,3,3,9,1,0,2,9";
    var server = new Socket("127.0.0.1", 9149).listen();
    var client = new Socket("127.0.0.1", 9149).connect();
    var fromServer = [], fromClient = [];

    server.binary = true;
    client.binary = true;

    var check = function() {
        if (fromServer.length < 16 || fromClient.length < 16) {
            return;
        }

        Assert.equal(fromServer.join(), expected, "what a client of the server sends");
        Assert.equal(fromClient.join(), expected, "what a client sends");

        [{}, [1, 2], 12, null].forEach(function(data) {
            Assert.throws(function() { client.write(data); });
        });

        client.disconnect();
        server.disconnect();
        next();
    };

    server.onaccept = function(peer) {
        send(peer);
    };
    client.onconnect = function() {
        send(client);
    };
    server.onread = function(peer, data) {
        fromClient.push(...new Uint8Array(data));
        check();
    };
    client.onread = function(data) {
        fromServer.push(...new Uint8Array(data));
        check();
    };
}, 2000);

Tests.registerAsync("Socket sendTo (a string is UTF-8)", function(next) {
    var server = new Socket("127.0.0.1", 9152).listen("udp");
    var receiver = new Socket("127.0.0.1", 9153).listen("udp");

    receiver.binary = true;
    receiver.onmessage = function(data) {
        Assert.equal(new TextDecoder().decode(data), "h\u00e9 \u20ac \ud83d\ude00\0!");

        server.disconnect();
        receiver.disconnect();
        next();
    };

    server.sendTo("127.0.0.1", 9153, "h\u00e9 \u20ac \ud83d\ude00\0!");
}, 2000);

Tests.registerAsync("Socket sendTo (typed array)", function(next) {
    var server = new Socket("127.0.0.1", 9150).listen("udp");
    var receiver = new Socket("127.0.0.1", 9151).listen("udp");

    receiver.binary = true;
    receiver.onmessage = function(data) {
        Assert.equal(new Uint8Array(data).join(), "1,0,2");
        Assert.throws(function() { server.sendTo("127.0.0.1", 9151, {}); });

        server.disconnect();
        receiver.disconnect();
        next();
    };

    server.sendTo("127.0.0.1", 9151, new Uint8Array([9, 1, 0, 2, 9]).subarray(1, 4));
}, 2000);

// It said nothing, and never ended. (Windows lets a port be taken on all the
// addresses when it's only taken on one)
if (process.platform != "win32") Tests.register("Socket - a local port that is taken", function() {
    var server = new Socket("127.0.0.1", 9150).listen();

    Assert.throws(function() {
        new Socket("127.0.0.1", 9150).connect("tcp", 9150);
    });

    server.disconnect();
});

// It spoke in clear, whatever was asked
Tests.register("Socket - a protocol that doesn't exist", function() {
    Assert.throws(function() {
        new Socket("127.0.0.1", 9151).connect("tls");
    });
});
