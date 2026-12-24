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

/*
    The second one can only shrink to nothing, and the third one takes the rest of what is
    missing. Yoga worked out what the third one would lose from what the second one had left
    (nothing): it froze it at its minimum too, found space to spare, and shrank nothing
    (patch/yoga_flex_lengths.patch, as the four after it).
*/
check("flexShrink, when an item is at its minimum", {flexDirection: "row"},
      [{width: 120, flexShrink: 0}, {width: 40, flexShrink: 20, minWidth: 0}, {width: 100, flexShrink: 1, minWidth: 50}],
      ["0,0,120,20", "120,0,0,20", "120,0,80,20"]);

// The minimums only count for the items that would be narrower: the space isn't what is left once each has its own
check("flexGrow, with minimums that are smaller", {flexDirection: "row"},
      [{flexGrow: 1, flexBasis: 0, minWidth: 60}, {flexGrow: 1, flexBasis: 0, minWidth: 10}],
      ["0,0,100,20", "100,0,100,20"]);

check("flexGrow, with a minimum that is larger", {flexDirection: "row"},
      [{flexGrow: 1, flexBasis: 0, minWidth: 120}, {flexGrow: 1, flexBasis: 0, minWidth: 10}],
      ["0,0,120,20", "120,0,80,20"]);

// The second one is only stopped once the first one is
check("flexShrink, when an item stops another one", {flexDirection: "row"},
      [{width: 200, flexShrink: 1, minWidth: 150}, {width: 60, flexShrink: 1, minWidth: 40}, {width: 100, flexShrink: 1, minWidth: 0}],
      ["0,0,150,20", "150,0,40,20", "190,0,10,20"]);

check("minWidth over maxWidth", {flexDirection: "row"}, [{width: 100, maxWidth: 50, minWidth: 80}],
      ["0,0,80,20"]);

// A ratio only gives a size the style doesn't: a width of 100% stays the one of the column, not its flexed
// height times the ratio (patch/yoga_aspect_ratio_definite.patch)
check("aspectRatio of an item whose width is given", {flexDirection: "column"},
      [{width: 40, height: 20, flexShrink: 0}, {width: "100%", height: "auto", flexGrow: 1, minHeight: 0, aspectRatio: 2}],
      ["0,0,40,20", "0,20,200,80"]);

/*
    flex: 1 (a basis of 0%) in a column as high as what it has: the percentage is of a size the column
    doesn't have, so the basis is what the item has (CSS). Yoga took it of the space available, and the
    item got 0 (patch/yoga_flex_basis_percent.patch).
*/
Tests.registerAsync("Layout flexBasis in percents, in a container of no size", function(next) {
    var row = new Canvas({layout: {position: "absolute", left: 0, top: 0, width: 200, height: 100,
                                   flexDirection: "row", alignItems: "center"}});
    var column = new Canvas({layout: {flexDirection: "column", flexGrow: 1}});
    var item = new Canvas({layout: {flexGrow: 1, flexBasis: "0%", minHeight: 0}});
    var other = new Canvas({layout: {width: 40, height: 14}});

    item.add(new Canvas({layout: {width: 40, height: 20, flexShrink: 0}}));
    column.add(item);
    column.add(other);
    row.add(column);
    document.canvas.add(row);

    setTimeout(function() {
        var d = item.getDimensions(), c = column.getDimensions();
        row.removeFromParent();
        Assert.equal(Math.round(d.height) + " " + Math.round(c.height), "20 34", "Unexpected layout");
        next();
    }, 80);
}, 2000);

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

// new Canvas({ width, height, layout }) : the size of new Canvas(width, height), the layout of setLayout()
Tests.registerAsync("Layout new Canvas(options)", function(next) {
    var sized = new Canvas({ width: 40, height: 20 });

    Assert.equal(sized.width, 40);
    Assert.equal(sized.height, 20);
    Assert.equal(new Canvas({}).width, new Canvas().width, "No size : as new Canvas()");
    Assert.equal(new Canvas({ width: 30 }).width, 30);
    Assert.equal(new Canvas({ width: 30, height: undefined, layout: null }).height, new Canvas(30).height);

    // The same tree as the test of setLayout()
    var container = new Canvas({ layout: {
        position: "absolute", left: 0, top: 0, width: 200, height: 100, boxSizing: "border-box",
        paddingLeft: 10, paddingTop: 10, borderLeftWidth: 5, borderTopWidth: 5
    } });
    var child = new Canvas({ layout: { width: "40%", height: 20, marginLeft: "auto", boxSizing: "border-box" } });
    // The style of another canvas
    var copy = new Canvas({ layout: child });
    var absolute = new Canvas({ layout: { position: "absolute", width: 10, height: 10 } });
    // A size and no layout : as new Canvas(width, height)
    var plain = new Canvas({ width: 40, height: 20 }), reference = new Canvas(40, 20);
    // The layout is the whole style, as setLayout() : it replaces the size
    var replaced = new Canvas({ width: 40, height: 20, layout: { height: 8 } });

    var sizes = new Canvas({ layout: { position: "absolute", left: 0, top: 100, width: 200, height: 100 } });

    [child, copy, absolute].forEach(function(canvas) {
        container.add(canvas);
    });
    [plain, reference, replaced].forEach(function(canvas) {
        sizes.add(canvas);
    });
    document.canvas.add(container);
    document.canvas.add(sizes);

    // What isn't a layout, and a layout that throws : no canvas
    var thrown = [];

    [12, "row", true].forEach(function(layout) {
        try {
            new Canvas({ layout: layout });
        } catch (e) {
            thrown.push(layout);
        }
    });
    Assert.equal(thrown.length, 3, "A layout that isn't an object should throw");

    try {
        new Canvas({ layout: { get width() { throw new Error("thrown by the layout"); } } });
        thrown = null;
    } catch (e) {
        thrown = e.message;
    }
    Assert.equal(thrown, "thrown by the layout");

    setTimeout(function() {
        var boxes = [child, copy, absolute, plain, reference, replaced].map(function(canvas) {
            var d = canvas.getDimensions();
            return [d.left, d.top, d.width, d.height].map(Math.round).join(",");
        });

        container.removeFromParent();
        sizes.removeFromParent();
        Assert.equal(boxes.slice(0, 3).join(" "), "126,15,74,20 126,35,74,20 15,15,10,10",
                     "The layout of the options should be the one setLayout() gives");
        Assert.equal(boxes[3].split(",").slice(2).join(), boxes[4].split(",").slice(2).join(),
                     "The size of the options should be the one of new Canvas(width, height)");
        Assert.equal(boxes[3].split(",").slice(2).join(), "40,20");
        Assert.equal(boxes[5].split(",").slice(2).join(), "200,8", "A layout replaces the size");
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

    canvas.gap = "12.5%";
    Assert.strictEqual(canvas.gap, "12.5%", "gap keeps its unit");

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

})();

// The ends of lines are the ones of XML, "\n", whatever the text has : a file written on Windows has "\r\n"
// (kept until 2026-12-20)
Tests.register("NML line ends", function() {
    var text = JSON.stringify(NML.parse("<section>\r\n<span>one\r\ntwo\rthree\nfour</span>\r\n</section>"));

    Assert.ok(text.indexOf("one\\ntwo\\nthree\\nfour") >= 0, "one line feed for each : " + text);
    Assert.equal(text.indexOf("\\r"), -1, "no carriage return is left");
});

// It read the size that was asked (NaN, or the number of a percentage), and the place before the layout
Tests.registerAsync("Canvas.getVisibleRect()", function(next) {
    var rect = function(canvas) {
        var r = canvas.getVisibleRect();
        return [r.left, r.top, r.width, r.height].join();
    };
    var clip = new Canvas(200, 100), half = new Canvas(10, 50), over = new Canvas(50, 50), out = new Canvas(20, 20);

    Assert.equal(rect(clip), "0,0,0,0", "not in the window");

    clip.position = "relative";
    clip.left = 30;
    clip.top = 40;
    clip.overflow = false;
    clip.flexDirection = "row";
    half.width = "50%";
    [over, out].forEach(function(canvas) { canvas.position = "relative"; clip.add(canvas); });
    over.left = 180;
    over.top = 10;
    out.left = 500;
    clip.add(half);
    document.canvas.add(clip);

    setTimeout(function() {
        var rects = [clip, half, over].map(rect), gone = out.getVisibleRect(), root = document.canvas.getVisibleRect();
        clip.removeFromParent();

        Assert.equal(rects[0], "30,40,200,100");
        Assert.equal(rects[1], "30,40,100,50", "placed by the layout, with a size in percents");
        Assert.equal(rects[2], "210,50,20,50", "clipped by its parent");
        Assert.equal(gone.width, 0, "out of its parent");
        Assert.equal(root.width, window.innerWidth, "the canvas of the window");
        next();
    }, 80);
}, 1000);
