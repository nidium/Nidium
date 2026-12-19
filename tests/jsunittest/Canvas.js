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
