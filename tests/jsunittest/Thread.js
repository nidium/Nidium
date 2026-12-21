/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.registerAsync("Thread (complete)", function(next) {
    var t = new Thread(function(args) {
        return args * 100;
    });

    t.oncomplete = function(e) {
        Assert.equal(e.data, 66600) ;
        next();
    };

    t.start(666);

}, 1000);

Tests.registerAsync("Thread (message)", function(next) {
    var t = new Thread(function(args) {

        this.send(args.foo);

        return true
    });

    t.onmessage = function(ev) {
        Assert.equal(ev.data, "bar");
        next();
    }

    t.start({"foo": "bar"});

}, 1000);

Tests.register("Thread (invalid function)", function() {
    Assert.throws(function() {
        var t = new Thread(1337);
        t.start();
    });
});

// XXX : This tests does not ensure that the error is actually propagated as
// this is not easily doable. We are only throwing an error just to ensure
// that the error reported is not crashing nidium.
Tests.registerAsync("Thread (threaded errors)", function(next) {
    var t = new Thread(function() {
        throw new Error("thread error");
    });

    t.start();

    setTimeout(function() {
        next();
    }, 300);

}, 1000);

Tests.registerAsync("Thread (utf8)", function(next) {
    var t = new Thread(function(arg) {
        return [arg, "héllo →"];
    });

    t.oncomplete = function(e) {
        Assert.strictEqual(e.data[0], "\u00e9\u2192");
        Assert.strictEqual(e.data[1], "h\u00e9llo \u2192");
        next();
    };

    t.start("\u00e9\u2192");
}, 1000);

Tests.registerAsync("Thread (console)", function(next) {
    var running = 4;

    for (var i = 0; i < 4; i++) {
        var t = new Thread(function() {
            for (var i = 0; i < 25; i++) {
                console.log("log from a thread");
            }
        });

        t.oncomplete = function() {
            if (--running == 0) {
                next();
            }
        };

        t.start();
        console.log("log from the main thread");
    }
}, 5000);

Tests.registerAsync("Thread (URL and text encoding)", function(next) {
    var t = new Thread(function(href) {
        var url = new URL(href);

        url.searchParams.set("n", new TextDecoder().decode(new TextEncoder().encode("é")));

        return url.href;
    });

    t.oncomplete = function(e) {
        Assert.equal(e.data, "http://example.org/a?n=%C3%A9");
        next();
    };

    t.start("http://example.org/a");
}, 1000);

// The source of these is "[native code]" : a native one was accepted, and failed in the thread
Tests.register("Thread (native and bound functions)", function() {
    Assert.throws(function() { new Thread(Math.max); });
    Assert.throws(function() { new Thread(function() {}.bind(null)); });
});
