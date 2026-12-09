/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// A Stream over HTTP, read by packets (what the audio and video sources do)

function readHTTPStream(url, packetSize, done) {
    var stream = new Stream(url);
    var packets = [];
    var ended = false;

    function read() {
        while (!ended) {
            var packet = stream.getNextPacket();

            if (!packet) {
                // Not enough data yet, onavailabledata will be called again
                return;
            }

            packets.push(new Uint8Array(packet));

            // The last packet is the only one that is shorter. After it, getNextPacket()
            // throws "Stream has ended" (the tests runner reports caught exceptions too)
            if (packet.byteLength < packetSize) {
                ended = true;
                done(packets);
            }
        }
    }

    stream.onavailabledata = read;
    stream.onerror = function(code) {
        throw new Error("Stream error " + code);
    };

    stream.start(packetSize);
}

function checkProgressBody(packets, packetSize) {
    var total = 0;

    for (var i = 0; i < packets.length; i++) {
        var packet = packets[i];

        if (i < packets.length - 1) {
            Assert.equal(packet.length, packetSize, "Only the last packet can be shorter");
        }

        for (var j = 0; j < packet.length; j++, total++) {
            // 4096 "a" then 4096 "b"
            if (packet[j] != (total < 4096 ? 97 : 98)) {
                throw new Error("Unexpected byte " + packet[j] + " at " + total);
            }
        }
    }

    Assert.equal(total, 8192, "The whole body should have been read");
}

Tests.registerAsync("Stream over HTTP (packets, with content-length)", function(next) {
    readHTTPStream(HTTP_TEST_URL + "/progress", 1000, function(packets) {
        checkProgressBody(packets, 1000);
        Assert.equal(packets.length, 9);

        next();
    });
}, 5000);

Tests.registerAsync("Stream over HTTP (packets, without content-length)", function(next) {
    readHTTPStream(HTTP_TEST_URL + "/progress-no-content-length", 1000, function(packets) {
        // The size is only known once the response is complete : the last packet is the rest
        checkProgressBody(packets, 1000);
        Assert.equal(packets.length, 9);

        next();
    });
}, 5000);

Tests.registerAsync("Stream over HTTP (packets bigger than the body)", function(next) {
    readHTTPStream(HTTP_TEST_URL + "/no-content-length", 4096, function(packets) {
        Assert.equal(packets.length, 1);
        Assert.equal(String.fromCharCode.apply(null, packets[0]),
                     "This request does not have any content-length header");

        next();
    });
}, 5000);
