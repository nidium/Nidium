/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

Tests.registerVisual("Canvas.fillRect", function(shot) {
    var c = new Canvas(200, 200);
    var ctx = c.getContext("2d");

    document.canvas.add(c);

    ctx.fillStyle = "blue";
    ctx.fillRect(0, 0, 200, 200);

    shot();
});

Tests.registerVisual("Canvas.left", function(shot) {
    var c = new Canvas(200, 200);
    var ctx = c.getContext("2d");

    document.canvas.add(c);

    ctx.fillStyle = "blue";
    ctx.fillRect(0, 0, 200, 200);
	
	c.left = 20;

	Assert.equal(c.left, 20, "Unexpected left value for canvas");

    shot();
});


/*
    A canvas is kept by its parent once added (it traces its children), also when the parent was already
    marked by a collection in progress : the only other reference is dropped at once. Means something with
    the debug V8 and --stress-incremental-marking (notes/bindings.md)
*/
Tests.registerAsync("Canvas children added while the GC marks", function(next) {
    var parent = new Canvas(10, 10);
    var round = 0;

    document.canvas.add(parent);

    function step() {
        var pending = [];
        for (var i = 0; i < 50; i++) {
            pending.push(new Canvas(4, 4));
        }

        while (pending.length) {
            parent.add(pending.pop());

            // Something for the collector to do
            var garbage = [];
            for (var j = 0; j < 200; j++) {
                garbage.push({j});
            }
        }

        if (++round < 10) {
            setTimeout(step, 5);
            return;
        }

        var children = parent.getChildren();
        Assert.equal(children.length, 500, "Children were lost");
        for (var c of children) {
            Assert.equal(c.width, 4);
        }

        parent.removeFromParent();
        next();
    }

    step();
}, 10000);

// A canvas nothing refers to anymore can be found dead by a collection and deleted later, when the C++ heap is
// swept : until then its children still point to it. getParent() and the siblings gave that dead object to JS
// (a crash on V8) until 2026-12-20. They give null.
Tests.registerAsync("Canvas.getParent() of a parent found dead", function(next) {
    var children = [];

    (function() {
        for (var i = 0; i < 200; i++) {
            var parent = new Canvas(10, 10), a = new Canvas(10, 10), b = new Canvas(10, 10);

            parent.add(a);
            parent.add(b);
            children.push(a);
        }
    })();

    setTimeout(function() {
        // Garbage until a major collection comes by itself : gc() sweeps at once, which hides it
        var hold = [];

        for (var round = 0; round < 1500; round++) {
            var chunk = [];

            for (var j = 0; j < 2000; j++) {
                chunk.push({ a: j, b: "x" + j, c: [j] });
            }
            hold.push(chunk);
            if (hold.length > 60) {
                hold.shift();
            }
        }

        children.forEach(function(child) {
            var parent = child.getParent(), next = child.getNextSibling();

            Assert(parent === null || parent instanceof Canvas, "a parent, or null");
            Assert(next === null || next instanceof Canvas, "a sibling, or null");
            // What a dead object crashed on
            if (parent) {
                Assert.equal(typeof parent.width, "number");
            }
        });

        next();
    }, 50);
}, 20000);

Tests.registerAsync("Canvas size in points then in percents", function(next) {
    var parent = new Canvas(200, 100), child = new Canvas(50, 10);

    parent.add(child);
    document.canvas.add(parent);

    requestAnimationFrame(function() {
        Assert.equal(child.clientWidth, 50);
        child.width = "50%";

        requestAnimationFrame(function() {
            Assert.equal(child.clientWidth, 100, "50% of 200");
            child.width = 50;

            requestAnimationFrame(function() {
                Assert.equal(child.clientWidth, 50, "50 points again");
                parent.removeFromParent();
                next();
            });
        });
    });
}, 5000);

Tests.registerAsync("Canvas.setCoordinates() moves a canvas", function(next) {
    var canvas = new Canvas(20, 20);

    canvas.position = "absolute";
    document.canvas.add(canvas);
    canvas.setCoordinates(30, 50);

    requestAnimationFrame(function() {
        requestAnimationFrame(function() {
            var place = canvas.getVisibleRect();

            Assert.equal(place.left, 30);
            Assert.equal(place.top, 50);
            canvas.removeFromParent();
            next();
        });
    });
}, 5000);

Tests.register("Canvas id given to another canvas", function() {
    var first = new Canvas(10, 10), second = new Canvas(10, 10);

    first.id = "twice";
    second.id = "twice";
    first.id = "other";

    Assert(document.getCanvasById("twice") === second, "the one that has it");
    Assert(document.getCanvasById("other") === first);
});

// A value that can't be a text throws, as in a browser, and the property stays as it was
Tests.register("Canvas properties that can't be a text", function() {
    var canvas = new Canvas(10, 10), ctx = canvas.getContext("2d");

    ctx.lineCap = "round";

    ["shadowColor", "fontStyle", "textBaseline", "textAlign", "fontFamily", "globalCompositeOperation", "lineCap",
     "lineJoin", "flexBasis"].forEach(function(name) {
        [Symbol("x"), { toString: function() { throw new TypeError("mine"); } }].forEach(function(value) {
            var thrown = null, object = name == "flexBasis" ? canvas : ctx;

            try {
                object[name] = value;
            } catch (e) {
                thrown = e;
            }

            Assert(thrown instanceof TypeError, name + " should throw");
        });
    });

    Assert.equal(ctx.lineCap, "round");
});

/*
    #40 : a canvas that takes its size from the layout has none before the first one, and the
    cached value is NaN until then. The int32 of that NaN was -2147483648, which is what JS got
    (2026-12-30); 0 is what the web answers for what isn't rendered.
*/
Tests.register("Canvas.clientWidth of a canvas no layout has seen", function() {
    var sized = new Canvas(100, 100);

    /* Its own size, so it has it right away */
    Assert.equal(sized.clientWidth, 100, "the width it was made with");
    Assert.equal(sized.clientHeight, 100, "the height it was made with");

    var auto = new Canvas();

    Assert.equal(auto.clientWidth, 0, "no width of its own, and no layout yet");
    Assert.equal(auto.clientHeight, 0, "no height of its own, and no layout yet");
});

/*
    The colors of CSS that a context takes (SkiaContext::ParseColor) : nothing covered any of them
    until 2026-12-30, when a name with a capital in it was found to give black
*/
Tests.register("Canvas2D fillStyle, the colors it reads", function() {
    var ctx = new Canvas(10, 10).getContext("2d");
    var read = function(value) {
        /* Something else first : what isn't read leaves the one before it, which would pass by itself */
        ctx.fillStyle = "#010203";
        ctx.fillStyle = value;
        return ctx.fillStyle;
    };
    /* A name is case-insensitive in CSS, and so is the one of a canvas : the table of Skia is in lower case */
    [["moccasin", "#ffe4b5"], ["Moccasin", "#ffe4b5"], ["MOCCASIN", "#ffe4b5"],
     ["red", "#ff0000"], ["Red", "#ff0000"], ["RED", "#ff0000"], ["SteelBlue", "#4682b4"],
     /* Around a name as around the rest : only what came before it was skipped */
     ["  red", "#ff0000"], ["red  ", "#ff0000"], ["\tred\t", "#ff0000"], [" \t Red \t ", "#ff0000"],
     /* Neither a name nor anything else it can read: black, and a canvas keeps nothing of the text */
     ["notacolor", "#000000"], ["", "#000000"], ["#", "#000000"], ["rgb(", "rgba(0, 0, 0, 0.00)"],
     /* The forms of the documentation, which were never asserted */
     ["transparent", "rgba(0, 0, 0, 0.00)"], ["TRANSPARENT", "rgba(0, 0, 0, 0.00)"],
     ["#abc", "#aabbcc"], ["#abcd", "rgba(170, 187, 204, 0.87)"],
     ["#ffe4b5", "#ffe4b5"], ["#FFE4B5", "#ffe4b5"], ["#ffe4b580", "rgba(255, 228, 181, 0.50)"],
     ["rgb(220, 20, 60)", "#dc143c"], ["RGB(220, 20, 60)", "#dc143c"], ["rgb(220 20 60)", "#dc143c"],
     ["rgba(220, 20, 60, 0.5)", "rgba(220, 20, 60, 0.50)"], ["rgb(50%, 10%, 20%)", "#7f1a33"],
     ["hsl(348, 83%, 47%)", "#dc143c"], ["HSL(348, 83%, 47%)", "#dc143c"],
     ["hsla(348, 83%, 47%, 0.5)", "rgba(220, 20, 60, 0.50)"]
    ].forEach(function(test) {
        Assert.equal(read(test[0]), test[1], JSON.stringify(test[0]));
    });
});
