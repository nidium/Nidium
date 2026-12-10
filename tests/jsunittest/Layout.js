/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Flexbox layout (Yoga) : check the position and the size of the children of a container

(function() {

// |style| : properties of the container, |children| : properties of each child
function layout(style, children, callback) {
    var container = new Canvas(200, 100);
    container.position = "absolute";
    container.left = 0;
    container.top = 0;
    Object.assign(container, style);

    var canvases = children.map(function(props) {
        var canvas = new Canvas(40, 20);
        Object.assign(canvas, props);
        container.add(canvas);
        return canvas;
    });

    document.canvas.add(container);

    // The layout is computed with the next frame
    setTimeout(function() {
        var boxes = canvases.map(function(canvas) {
            var d = canvas.getDimensions();
            return [d.left, d.top, d.width, d.height].map(Math.round).join(",");
        });
        container.removeFromParent();
        callback(boxes);
    }, 80);
}

function check(name, style, children, expected) {
    Tests.registerAsync("Layout " + name, function(next) {
        layout(style, children, function(boxes) {
            Assert.equal(boxes.join(" "), expected.join(" "), "Unexpected layout");
            next();
        });
    }, 2000);
}

check("row", {flexDirection: "row"}, [{}, {}, {flexGrow: 1}],
      ["0,0,40,20", "40,0,40,20", "80,0,120,20"]);

check("column", {flexDirection: "column", alignItems: "center"}, [{}, {}],
      ["80,0,40,20", "80,20,40,20"]);

check("justifyContent", {flexDirection: "row", justifyContent: "space-between"}, [{}, {}, {}],
      ["0,0,40,20", "80,0,40,20", "160,0,40,20"]);

check("justifyContent space-evenly", {flexDirection: "row", justifyContent: "space-evenly"}, [{}, {}, {}],
      ["20,0,40,20", "80,0,40,20", "140,0,40,20"]);

check("gap", {flexDirection: "row", gap: 10}, [{}, {}, {flexGrow: 1}],
      ["0,0,40,20", "50,0,40,20", "100,0,100,20"]);

check("gap in percents", {flexDirection: "row", gap: "10%"}, [{}, {}],
      ["0,0,40,20", "60,0,40,20"]);

check("rowGap & columnGap", {flexDirection: "row", flexWrap: "wrap", rowGap: 6, columnGap: 20},
      [{width: 90}, {width: 90}, {width: 90}],
      ["0,0,90,20", "110,0,90,20", "0,26,90,20"]);

check("flexWrap", {flexDirection: "row", flexWrap: "wrap"}, [{width: 120}, {width: 120}],
      ["0,0,120,20", "0,20,120,20"]);

check("flexWrap nowrap", {flexDirection: "row", flexWrap: "nowrap"}, [{width: 120}, {width: 120}],
      ["0,0,120,20", "120,0,120,20"]);

check("alignContent", {flexDirection: "row", flexWrap: "wrap", alignContent: "flex-end"},
      [{width: 120}, {width: 120}],
      ["0,60,120,20", "0,80,120,20"]);

check("alignContent space-between", {flexDirection: "row", flexWrap: "wrap", alignContent: "space-between"},
      [{width: 120}, {width: 120}],
      ["0,0,120,20", "0,80,120,20"]);

// The percentages of a child out of the flow are relative to the padding box of its parent, like in CSS
check("absolute child in percents", {paddingLeft: 10, paddingTop: 10, paddingRight: 10, paddingBottom: 10},
      [{position: "absolute", left: 0, top: 0, width: "100%", height: "50%"}, {}],
      ["0,0,200,50", "10,10,40,20"]);

// Without left nor top, a child out of the flow starts at the edge of its parent, not after its padding
check("child out of the flow without position", {paddingLeft: 10, paddingTop: 6, paddingRight: 10, paddingBottom: 6},
      [{position: "relative"}, {}, {position: "relative", width: "100%", height: "100%"}],
      ["0,0,40,20", "10,6,40,20", "0,0,200,100"]);

// A canvas inserted before another is laid out before it too (it was laid out last)
Tests.registerAsync("Layout insertBefore", function(next) {
    var container = new Canvas(200, 100);
    var first = new Canvas(40, 20), second = new Canvas(40, 20), third = new Canvas(40, 20);

    container.position = "absolute";
    container.left = 0;
    container.top = 0;
    container.flexDirection = "row";
    container.add(second);
    container.insertBefore(first, second);
    container.add(third);
    document.canvas.add(container);

    setTimeout(function() {
        var lefts = [first, second, third].map(function(canvas) {
            return Math.round(canvas.getDimensions().left);
        });

        container.removeFromParent();
        Assert.equal(lefts.join(","), "0,40,80", "The canvases should be laid out in their order");
        next();
    }, 80);
}, 1000);

// The style Yoga gets with the names and the meanings of CSS : what the boxes of the DOM use
Tests.registerAsync("Layout setLayout", function(next) {
    var container = new Canvas();
    var child = new Canvas(), copy = new Canvas(), absolute = new Canvas();

    container.setLayout({
        position: "absolute", left: 0, top: 0, width: 200, height: 100, boxSizing: "border-box",
        paddingLeft: 10, paddingTop: 10, borderLeftWidth: 5, borderTopWidth: 5
    });
    child.setLayout({ width: "40%", height: 20, marginLeft: "auto", boxSizing: "border-box" });
    // The style of another canvas
    copy.setLayout(child);
    // Without left nor top : after the padding of its parent, as CSS says
    absolute.setLayout({ position: "absolute", width: 10, height: 10 });
    container.add(child);
    container.add(copy);
    container.add(absolute);
    document.canvas.add(container);

    setTimeout(function() {
        var boxes = [child, copy, absolute].map(function(canvas) {
            var d = canvas.getDimensions();
            return [d.left, d.top, d.width, d.height].map(Math.round).join(",");
        });

        container.removeFromParent();
        Assert.equal(boxes.join(" "), "126,15,74,20 126,35,74,20 15,15,10,10",
                     "The borders, the automatic margin and the copied style should be applied");
        next();
    }, 80);
}, 1000);

Tests.register("Layout properties", function() {
    var canvas = new Canvas(10, 10);

    Assert.equal(canvas.gap, undefined, "gap isn't set by default");

    canvas.gap = 4;
    canvas.rowGap = 6;
    Assert.equal(canvas.gap, 4);
    Assert.equal(canvas.rowGap, 6);
    Assert.equal(canvas.columnGap, undefined);

    canvas.gap = undefined;
    Assert.equal(canvas.gap, undefined, "gap can be unset");

    canvas.alignContent = "space-around";
    Assert.equal(canvas.alignContent, "space-around");
    Assert.equal(canvas.alignItems, "stretch", "alignContent doesn't change alignItems");

    canvas.justifyContent = "space-evenly";
    Assert.equal(canvas.justifyContent, "space-evenly");

    canvas.flexWrap = "wrap-reverse";
    Assert.equal(canvas.flexWrap, "wrap-reverse");
});

// The framework only asks for frames while an animation runs
Tests.registerAsync("setAnimation (one after the other)", function(next) {
    var canvas = new Canvas(40, 20);

    canvas.position = "absolute";
    canvas.left = 0;
    canvas.top = 0;
    document.canvas.add(canvas);

    var first = setAnimation(function(c) { c.left = 100; }, 100, Easing.Exponential.Out, canvas);

    first.onFinish = function() {
        Assert.equal(canvas.left, 100);

        // Nothing is animated for a while : the next one starts the loop again
        setTimeout(function() {
            var second = setAnimation(function(c) { c.left = 20; }, 100, Easing.Exponential.Out, canvas);

            second.onFinish = function() {
                Assert.equal(canvas.left, 20);
                canvas.removeFromParent();
                next();
            };
        }, 150);
    };
}, 3000);

// A framework element only has a 2D context (a surface on the GPU) once it has something to paint
Tests.registerAsync("Element context (created when there is something to paint)", function(next) {
    var plain = document.createElement("section");
    var painted = document.createElement("section");

    for (var el of [plain, painted]) {
        el.style.position = "absolute";
        el.style.left = 0;
        el.style.top = 0;
        el.style.width = 50;
        el.style.height = 50;
    }

    painted.style.backgroundColor = "#ff0000";

    document.canvas.add(plain);
    document.canvas.add(painted);

    // They are loaded and painted with the next frame
    setTimeout(function() {
        Assert.equal(plain.__ctx, undefined, "An element without anything to paint shouldn't have a context");
        Assert.notEqual(painted.__ctx, undefined, "An element with a background should have a context");

        var data = painted.__ctx.getImageData(10, 10, 1, 1).data;
        Assert.equal(Array.from(data).join(","), "255,0,0,255", "The background should be painted");

        // Something to paint : it gets its context with the next frame
        plain.style.backgroundColor = "#0000ff";

        setTimeout(function() {
            Assert.notEqual(plain.__ctx, undefined, "The element now has a background, it should have a context");

            data = plain.__ctx.getImageData(10, 10, 1, 1).data;
            Assert.equal(Array.from(data).join(","), "0,0,255,255", "The new background should be painted");

            plain.removeFromParent();
            painted.removeFromParent();
            next();
        }, 80);
    }, 80);
}, 3000);

})();
