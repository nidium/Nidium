/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// What a Stream loads by its URL is kept and used again (Net::HTTPCache), with the rules of
// HTTP. Only the frontend keeps anything (the cache directory of the user), so this suite is
// one of its own. The server is a socket that answers exact bytes and counts what it's asked.
// The cache outlives a run : the URL is one nobody asked before, and the test ends with
// nothing kept.

const CACHE_PORT = 4280;

function cacheServer(handler) {
    var server = new Socket("127.0.0.1", CACHE_PORT).listen();

    server.url = "http://127.0.0.1:" + CACHE_PORT;
    server.requests = [];

    server.onaccept = function(client) {
        client.pending = "";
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

            client.pending = client.pending.substr(end + 4);

            var request = {method, url, headers};
            server.requests.push(request);

            var [status, answer, body] = handler(request, server.requests.length);
            var out = "HTTP/1.1 " + status + "\r\n";

            for (let name in answer) {
                out += name + ": " + answer[name] + "\r\n";
            }
            if (body !== undefined) {
                out += "Content-Length: " + body.length + "\r\n";
            }

            client.write(out + "\r\n");
            if (body) {
                client.write(body);
            }
        }
    };

    return server;
}

// The whole content at once (what an image, a font or a module is loaded with). Its function is
// called once the response ended, so once it's kept.
function readWhole(url, done) {
    File.read(url, {encoding: "utf8"}, function(err, text) {
        Assert(!err, "The URL should be read");
        done(text);
    });
}

// The same by packets, as the sources of audio and video read
function readPackets(url, done) {
    var stream = new Stream(url);
    var text = "";
    var ended = false;

    stream.onavailabledata = function() {
        while (!ended) {
            var packet = stream.getNextPacket();

            if (!packet) {
                return;
            }

            text += String.fromCharCode.apply(null, new Uint8Array(packet));

            // The last packet is the only one that is shorter
            if (packet.byteLength < 4096) {
                ended = true;
                done(text);
            }
        }
    };
    stream.onerror = function(code) {
        throw new Error("Stream error " + code);
    };

    stream.start(4096);
}

Tests.registerAsync("HTTP cache (kept while fresh, confirmed once old, removed when told)", function(next) {
    var path = "/kept-" + Date.now() + "-" + Math.floor(Math.random() * 1e9);

    var server = cacheServer(function(request, count) {
        Assert.equal(request.method, "GET");
        Assert.equal(request.url, path);

        if (count == 1) {
            // Good for a second at least (the times are whole seconds), then to confirm
            return ["200 OK", {"Cache-Control": "max-age=2", "ETag": '"v1"'}, "first"];
        }
        if (count == 2) {
            // It didn't change, and isn't to keep anymore
            return ["304 Not Modified", {"ETag": '"v1"', "Cache-Control": "no-store"}];
        }

        return ["200 OK", {"Cache-Control": "no-store"}, "second"];
    });

    var url = server.url + path;

    readWhole(url, function(text) {
        Assert.equal(text, "first");
        Assert.equal(server.requests.length, 1);
        Assert.equal(server.requests[0].headers["if-none-match"], undefined, "Nothing was kept for this URL");

        // Fresh : the server isn't asked
        readWhole(url, function(text) {
            Assert.equal(text, "first", "What was kept is what was received");
            Assert.equal(server.requests.length, 1, "A fresh response isn't asked again");

            readPackets(url, function(text) {
                Assert.equal(text, "first", "What was kept is read by packets too");
                Assert.equal(server.requests.length, 1);

                // Old (the times are seconds) : the server is asked whether it changed
                setTimeout(function() {
                    readWhole(url, function(text) {
                        Assert.equal(server.requests.length, 2, "An old response is confirmed");
                        Assert.equal(server.requests[1].headers["if-none-match"], '"v1"',
                                     "With the validator the server gave");
                        Assert.equal(text, "first", "A 304 gives what was kept");

                        // The 304 said no-store : nothing is kept, the server is asked as the first time
                        readWhole(url, function(text) {
                            Assert.equal(server.requests.length, 3, "What isn't to keep anymore is gone");
                            Assert.equal(server.requests[2].headers["if-none-match"], undefined);
                            Assert.equal(text, "second");

                            // And this one wasn't kept either
                            readWhole(url, function(text) {
                                Assert.equal(server.requests.length, 4);
                                Assert.equal(text, "second");

                                server.disconnect();
                                next();
                            });
                        });
                    });
                }, 3100);
            });
        });
    });
}, 10000);

Tests.registerAsync("HTTP cache and streams (a compressed response)", function(next) {
    // "nidium " 1000 times
    var gzip = new Uint8Array("1f8b08000000000002ffedc5310100000400b02ac2791c7cfa4ba0c1f66c2a6b3b46922449922449922449d2df01a10c7142581b0000".match(/../g).map((byte) => parseInt(byte, 16)));
    var text = "nidium ".repeat(1000);
    var path = "/gzip-" + Date.now() + "-" + Math.floor(Math.random() * 1e9);

    var server = cacheServer(function(request) {
        var headers = {"Cache-Control": request.url == path ? "max-age=2" : "no-store", "ETag": '"v1"',
                       "Vary": "Accept-Encoding"};

        if (request.headers["if-none-match"]) {
            // The same, and not to keep anymore
            return ["304 Not Modified", {"Cache-Control": "no-store", "Content-Encoding": "gzip"}];
        }

        if (request.headers["accept-encoding"] == "identity") {
            return ["200 OK", headers, text];
        }

        headers["Content-Encoding"] = "gzip";
        return ["200 OK", headers, gzip];
    });

    readWhole(server.url + path, function(got) {
        Assert(got === text, "The content is decoded");
        Assert.equal(server.requests[0].headers["accept-encoding"], "gzip, deflate");

        // What is kept is the content
        readPackets(server.url + path, function(got) {
            Assert(got === text, "What was kept is decoded");
            Assert.equal(server.requests.length, 1);

            // A reader of packets doesn't ask for anything compressed
            readPackets(server.url + path + "-packets", function(got) {
                Assert(got === text);
                Assert.equal(server.requests[1].headers["accept-encoding"], "identity");

                setTimeout(function() {
                    readWhole(server.url + path, function(got) {
                        Assert(got === text, "Confirmed, it's still the content");
                        Assert.equal(server.requests[2].headers["if-none-match"], '"v1"');
                        server.disconnect();
                        next();
                    });
                }, 3100);
            });
        });
    });
}, 10000);
