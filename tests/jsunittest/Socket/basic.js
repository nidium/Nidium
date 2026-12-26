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


Tests.registerAsync("Socket lz4", function(next) {
    var server = new Socket("127.0.0.1", 9029).listen("tcp-lz4");
    var client = new Socket("127.0.0.1", 9029).connect("tcp-lz4");

    client.encoding = "utf8";
    server.encoding = "utf8";

    client.readline = true;

    const payload = "On sait depuis longtemps que travailler avec du texte lisible et contenant du sens est source de distractions, et empêche de se concentrer sur la mise en page elle-même. L'avantage du Lorem Ipsum sur un texte générique comme 'Du texte. Du texte. Du texte.' est qu'il possède une distribution de lettres plus ou moins normale, et en tout cas comparable avec celle du français standard. De nombreuses suites logicielles de mise en page ou éditeurs de sites Web ont fait du Lorem Ipsum leur faux texte par défaut, et une recherche pour 'Lorem Ipsum' vous conduira vers de nombreux sites qui n'en sont encore qu'à leur phase de construction. Plusieurs versions sont apparues avec le temps, parfois par accident, souvent intentionnellement (histoire d'y rajouter de petits clins d'oeil, voire des phrases embarassantes). On sait depuis longtemps que travailler avec du texte lisible et contenant du sens est source de distractions, et empêche de se concentrer sur la mise en page elle-même. L'avantage du Lorem Ipsum sur un texte générique comme 'Du texte. Du texte. Du texte.' est qu'il possède une distribution de lettres plus ou moins normale, et en tout cas comparable avec celle du français standard. De nombreuses suites logicielles de mise en page ou éditeurs de sites Web ont fait du Lorem Ipsum leur faux texte par défaut, et une recherche pour 'Lorem Ipsum' vous conduira vers de nombreux sites qui n'en sont encore qu'à leur phase de construction. Plusieurs versions sont apparues avec le temps, parfois par accident, souvent intentionnellement (histoire d'y rajouter de petits clins d'oeil, voire des phrases embarassantes).";

    console.log(payload.length);

    var done = 0;

    server.onaccept = function(new_client) {
        new_client.write(payload)
        new_client.write("\n");
    }

    client.onread = function(data) {
        console.log("Read", data.length);
        Assert.equal(data, payload);

        next();
    }

}, 500);

Tests.registerAsync("Socket lz4 sendFile", function(next) {
    var server = new Socket("127.0.0.1", 9031).listen("tcp-lz4");
    var client = new Socket("127.0.0.1", 9031).connect("tcp-lz4");

    client.encoding = "utf8";
    client.readline = true;

    server.onaccept = function(new_client) {
        // The file has to go through the compression like any other data
        new_client.sendFile(__dirname + "../File/doesexists/simplefile.txt");
        new_client.write("\n");
    }

    client.onread = function(data) {
        Assert.equal(data, "123456789");

        next();
    }

}, 1000);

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

// It said nothing, and never ended
Tests.register("Socket - a local port that is taken", function() {
    var server = new Socket("127.0.0.1", 9150).listen();

    Assert.throws(function() {
        new Socket("127.0.0.1", 9150).connect("tcp", 9150);
    });

    server.disconnect();
});
