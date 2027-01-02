/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Paragraph and TextStyle : the lines of a text, where its characters are, and what a canvas draws and
// measures with it. Offsets are UTF-16 code units, as in the strings of JS.

(function() {

// Pixels are read in device pixels, everything else is in logical ones
const RATIO = window.devicePixelRatio;

// Lines of 30 pixels, whatever the font is
const STYLE = new TextStyle({ size: 20, lineHeight: 30 });

function paragraph(text, options, style) {
    var p = new Paragraph();

    p.begin(style || STYLE, options || {});
    p.text(text);

    return p;
}

function near(actual, expected, msg) {
    Assert(Math.abs(actual - expected) <= 0.5, msg + " : expected " + expected + " but got " + actual);
}

Tests.register("Paragraph lines", function() {
    var p = paragraph("one two three four five six");

    Assert.equal(p.length, 27);
    Assert.equal(p.layout(1000), 30, "One line");
    Assert.equal(p.lineCount, 1);
    Assert.equal(p.height, 30);
    Assert(p.minWidth > 0 && p.minWidth < p.maxWidth, "The longest word is shorter than the text");
    near(p.longestLine, p.maxWidth, "The line is the text");

    // Each word on its line
    Assert.equal(p.layout(p.minWidth + 1), 180, "Six lines");
    Assert.equal(p.lineCount, 6);
    Assert(p.longestLine <= p.minWidth + 1, "No line is wider than what it was given");

    var lines = p.lines();

    Assert.equal(lines.length, 6 * 7, "start, end, left, top, width, height and baseline of each line");
    Assert.equal(lines[0], 0);
    Assert.equal(lines[7], 4, "The second line starts after 'one '");
    near(lines[7 + 3], 30, "under the first one");
    near(lines[5], 30, "The height of a line");
    Assert(lines[6] > 15 && lines[6] < 30, "The baseline is in the line");
    // lines() is a Float32Array, the baseline a double
    Assert(Math.abs(p.baseline - lines[6]) < 0.001, "The baseline of the first line : " + p.baseline + " and " + lines[6]);
});

Tests.register("Paragraph line breaks", function() {
    var p = paragraph("first\nsecond");

    p.layout(1000);
    Assert.equal(p.lineCount, 2);
    Assert.equal(p.lines()[7], 6, "The second line starts after the line feed");

    p = paragraph("no line breaks in this one", { wrap: false });
    Assert.equal(p.layout(50), 30, "One line, whatever the width");
    Assert(p.longestLine > 50);

    p = paragraph("a text that is cut at the end of its only line", { maxLines: 1, ellipsis: "…" });
    Assert.equal(p.layout(120), 30);
    Assert.equal(p.truncated, true);
    Assert(p.longestLine <= 120);
    p.layout(2000);
    Assert.equal(p.truncated, false);

    p = new Paragraph();
    p.begin(STYLE, {});
    Assert.equal(p.layout(100), 30, "An empty text is a line high");
    Assert.equal(p.length, 0);
    Assert.equal(p.caret(0).join(","), "0,0,30");
});

Tests.register("Paragraph long word", function() {
    var p = paragraph("an internationalization"), width;

    // Longer than a line, a word is broken, from the start of the next one
    p.layout(1000);
    width = p.minWidth * 0.7;
    p.layout(width);
    Assert.equal(p.lineCount, 3);
    Assert.equal(p.lines()[7], 3, "The word starts the second line");
    Assert(p.longestLine <= width, "No line is wider than what it was given");
});

Tests.register("Paragraph last line", function() {
    // A text that ends with a line break has an empty line after it, where the caret goes
    var p = paragraph("ab\n");
    var lines, end;

    p.layout(1000);
    lines = p.lines();

    Assert.equal(lines.length, 14, "Two lines");
    Assert.equal(lines[0] + "," + lines[1], "0,2", "The first line, without its line break");
    Assert.equal(lines[7] + "," + lines[8], "3,3", "The empty line starts after the line break");

    end = p.caret(3);
    Assert.equal(end[0], 0, "The caret is at the start of the empty line");
    Assert(end[1] > p.caret(2)[1], "Under the first one");
    Assert(p.caret(2)[0] > p.caret(1)[0], "Before the line break : at the end of the first line");

    // Without any text : a line for the caret
    p = paragraph("");
    Assert.equal(p.layout(1000), 30);
    Assert.equal(p.caret(0)[2], 30);
});

Tests.register("Paragraph characters", function() {
    // A family of 3 (5 code points, 8 code units) is one character
    var text = "a\u{1F468}‍\u{1F469}‍\u{1F467}b";
    var p = paragraph(text);

    Assert.equal(p.length, text.length);
    Assert.equal(p.length, 10);
    p.layout(1000);

    var start = p.caret(1), end = p.caret(9), last = p.caret(10);

    Assert(start[0] > 0 && end[0] > start[0] && last[0] > end[0], "Carets follow the text");
    /*
        As high as its line, which is what this checks : the line of a family is as high as the
        font that draws it, and a system with no emoji font at all falls back to one that is
        taller than the 30 of the style ("A line is as high as its highest text", below)
    */
    near(start[2], p.lines()[5], "A caret is as high as its line");

    var rects = p.rects(1, 9);

    Assert.equal(rects.length, 4, "One rectangle : x, y, width, height");
    near(rects[0], start[0], "The family starts at the caret before it");
    near(rects[0] + rects[2], end[0], "and ends at the one after it");

    Assert.equal(p.offsetAt(0, 15), 0);
    Assert.equal(p.offsetAt(5000, 15), 10);

    // A point in the family is before or after it, never inside
    var left = p.offsetAt(start[0] + rects[2] * 0.25, 15), right = p.offsetAt(start[0] + rects[2] * 0.75, 15);

    Assert.equal(left, 1);
    Assert.equal(right, 9);

    // The characters : what carets don't go into
    Assert.equal(p.cluster(0).slice(0, 2).join(","), "0,1");
    Assert.equal(p.cluster(4).slice(0, 2).join(","), "1,9", "Any code unit of the family gives it");
    near(p.cluster(4)[2], start[0], "with its box");
    Assert.equal(p.cluster(10), null, "Nothing at the end");
    Assert.equal(p.rects(2, 5).length, 0, "A range that is only a part of a character has no rectangle");
    near(p.caret(4)[0], end[0], "An offset inside a character is the end of it");

    // An emoji with its variation selector : a point in it is one of its sides, as for any character
    p = paragraph("a\u263A\uFE0Fb");
    p.layout(1000);

    var face = p.cluster(2), sides = {};

    Assert.equal(face.slice(0, 2).join(","), "1,3");

    for (var x = face[2]; x <= face[2] + face[4]; x += 0.5) {
        sides[p.offsetAt(x, 15)] = true;
    }

    Assert.equal(Object.keys(sides).join(","), "1,3", "Never between the emoji and its selector");

    p = paragraph("e\u0301a\nb");
    p.layout(1000);
    Assert.equal(p.cluster(1).slice(0, 2).join(","), "0,2", "A letter and its accent");
    Assert.equal(p.cluster(3).slice(0, 2).join(",") + "," + p.cluster(3)[4], "3,4,0", "A line feed has no width");
    near(p.caret(3)[0], p.caret(2)[0] + p.cluster(2)[4], "The caret before it is after the last character of the line");
    // The top of a line is a sum of floats : 30.000002 with some fonts
    Assert.equal(p.caret(4).map(Math.round).join(","), "0,30,30", "The caret after it starts the next line");
});

Tests.register("Paragraph styles", function() {
    var p = new Paragraph();

    p.begin(STYLE, { align: "center" });
    p.text("small ");
    p.push(new TextStyle({ size: 40, lineHeight: 60, weight: 700, italic: true, color: "#ff0000",
                           decoration: 1, letterSpacing: 2 }));
    p.text("big");
    p.pop();
    p.text(" small");

    Assert.equal(p.layout(1000), 60, "A line is as high as its highest text");

    var lines = p.lines();

    near(lines[2] + lines[4] / 2, 500, "The line is centered");
    Assert(p.rects(6, 9)[2] / 3 > p.rects(0, 5)[2] / 5 * 1.5, "The characters of the big text are wider");

    p = paragraph("right", { align: "right" });
    p.layout(300);
    lines = p.lines();
    near(lines[2] + lines[4], 300, "The line ends at the right");
});

Tests.register("TextStyle made of another one", function() {
    var base = new TextStyle({ size: 20, lineHeight: 30, weight: 700, letterSpacing: 2 });
    var same = paragraph("iiii", {}, new TextStyle({ base: base })), own = paragraph("iiii", {}, base);
    var plain = paragraph("iiii", {}, new TextStyle({ base: base, letterSpacing: 0 }));
    var small = paragraph("iiii", {}, new TextStyle({ base: base, size: 10 }));

    [same, own, plain, small].forEach(function(p) { p.layout(1000); });
    near(same.maxWidth, own.maxWidth, "What isn't given is the one of the base");
    near(plain.maxWidth, own.maxWidth - 8, "What is given isn't");
    Assert(small.maxWidth < own.maxWidth, "Smaller letters");
    Assert.equal(small.height, 30, "The height of its lines stays in pixels");
});

Tests.register("Paragraph placeholders", function() {
    var p = new Paragraph();

    p.begin(STYLE, {});
    p.text("before ");
    p.placeholder(50, 80, 80);
    p.text(" after");

    Assert.equal(p.length, 14, "A placeholder is one character");
    Assert(p.layout(1000) >= 80, "The line is as high as the box");

    var boxes = p.placeholders();

    Assert.equal(boxes.length, 4);
    Assert.equal(boxes[2] + "x" + boxes[3], "50x80");
    near(boxes[0], p.caret(7)[0], "It's after the text before it");
    near(boxes[1] + 80, p.baseline, "Its bottom is on the baseline");

    // In the middle of the line
    p.begin(STYLE, {});
    p.text("before ");
    p.placeholder(50, 80, 0, 1);
    p.layout(1000);
    boxes = p.placeholders();
    Assert(boxes[1] + 80 > p.baseline + 10, "Its middle is the one of the text");
});

Tests.register("Paragraph drawn", function() {
    var ctx = new Canvas(120, 100).getContext("2d");
    var p = paragraph("██", {}, new TextStyle({ size: 60, lineHeight: 60, color: "#0000ff", background: "#00ff00" }));
    var pixel = function(x, y) {
        return Array.from(ctx.getImageData(x * RATIO, y * RATIO, 1, 1).data).join(",");
    };

    p.layout(120);
    ctx.drawParagraph(p, 10, 20);

    var rect = p.rects(0, 1);

    Assert.equal(pixel(10 + rect[0] + rect[2] / 2, 20 + 30), "0,0,255,255", "The text");
    Assert.equal(pixel(5, 50), "0,0,0,0", "Nothing before it");
    Assert.equal(pixel(60, 90), "0,0,0,0", "Nothing under it");
});

Tests.registerAsync("Paragraph measures its canvas", function(next) {
    var container = new Canvas(200, 400);
    var text = new Canvas(), fit = new Canvas();
    var p = paragraph("one two three four five six seven eight nine ten eleven twelve");
    var q = paragraph("short");

    container.position = "absolute";
    container.left = 0;
    container.top = 0;
    text.setMeasure(p);
    fit.setMeasure(q);
    fit.alignSelf = "flex-start";
    container.add(text);
    container.add(fit);
    document.canvas.add(container);

    // The layout is computed with the next frame
    setTimeout(function() {
        var d = text.getDimensions(), f = fit.getDimensions();
        var height = p.layout(200);

        container.removeFromParent();

        Assert(p.lineCount > 1, "The text is on several lines");
        Assert.equal(d.width + "x" + d.height, "200x" + height, "The canvas is as wide as its parent, and as high as its text");
        Assert.equal(text.layoutWidth + "x" + text.layoutHeight, d.width + "x" + d.height);
        Assert.equal(f.top, height, "The next canvas is under it");
        Assert.equal(f.width + "x" + f.height, Math.ceil(q.maxWidth) + "x30", "A canvas that isn't stretched is as wide as its text");
        next();
    }, 80);
}, 2000);

})();
