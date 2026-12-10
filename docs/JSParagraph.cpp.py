# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

ClassDoc( "TextStyle", """How a part of a text is drawn : its font, its color, what is drawn on it and behind it.

A style can't be changed once it's created, and can be used by any number of paragraphs.""",
    SeesDocs( "Paragraph|Paragraph.begin|Paragraph.push" ),
    [ExampleDoc( """var normal = new TextStyle({family: "Helvetica Neue", size: 16, color: "#222222"});
var link = new TextStyle({family: "Helvetica Neue", size: 16, color: "#0066cc", decoration: 1});""")],
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)

ConstructorDoc( "TextStyle", "Creates a text style.",
    SeesDocs( "Paragraph.begin|Paragraph.push" ),
    NO_Examples,
    [ ParamDoc( "options", "What the style is made of, all optional", ObjectDoc([
        ("family", "The name of a font, or an array of names : the first one that exists is used, the fonts of the system give the characters it doesn't have (emojis...). A font loaded with `document.loadFont()` is found by its name", "string"),
        ("size", "Size of the font in pixels (16 by default)", "float"),
        ("weight", "Weight of the font, from 100 to 900 (400 by default, 700 is bold)", "integer"),
        ("italic", "Italic text", "boolean"),
        ("color", "Color of the text : a CSS color, or a number (0xAARRGGBB)", "string"),
        ("lineHeight", "Height of a line in pixels. What is over the height of the font goes above and under the text, in halves. The font gives it by default", "float"),
        ("letterSpacing", "Space added after each character, in pixels", "float"),
        ("wordSpacing", "Space added to each space, in pixels", "float"),
        ("baselineShift", "How far under its line the text is drawn, in pixels (negative : above)", "float"),
        ("decoration", "Lines drawn on the text : 1 under it, 2 over it, 4 through it, or a sum of them", "integer"),
        ("decorationColor", "Color of these lines (the one of the text by default)", "string"),
        ("decorationStyle", "'solid' (default), 'double', 'dotted', 'dashed' or 'wavy'", "string"),
        ("decorationThickness", "Thickness of these lines, relative to the one of the font (1 by default)", "float"),
        ("background", "Color drawn behind the text", "string"),
        ("shadows", "Shadows of the text : an array with the horizontal offset, the vertical offset, the radius of the blur and the color of each one", "[any]")
    ]), NO_Default, IS_Optional ) ],
    ReturnDoc( "The style", "TextStyle" )
)

ClassDoc( "Paragraph", """A text and its lines : fonts with fallback, ligatures, emojis, right-to-left scripts, lines broken where the language allows it.

A paragraph is made of text in several styles and of placeholders (boxes that take the place of a character). Once it's laid out for a width it tells where everything is : the lines, the rectangles of a range of text (a selection), where a caret goes, and what is at a point. A 2D context draws it with `drawParagraph()`, and a canvas gets its size from it with `Canvas.setMeasure()`.

The offsets are the ones of the strings of JavaScript (UTF-16 code units) : `paragraph.length` is the sum of the `length` of its strings, plus one per placeholder.""",
    SeesDocs( "TextStyle|CanvasRenderingContext2D.drawParagraph|Canvas.setMeasure" ),
    [ExampleDoc( """var style = new TextStyle({size: 18, color: "#000000"});
var bold = new TextStyle({size: 18, color: "#000000", weight: 700});
var p = new Paragraph();

p.begin(style, {align: "center"});
p.text("Hello ");
p.push(bold);
p.text("world");
p.pop();
p.text(" \\u{1F44B}");

var canvas = new Canvas(300, 100);
var ctx = canvas.getContext("2d");

document.canvas.add(canvas);
// 300 pixels wide : returns the height of its lines
var height = p.layout(300);
ctx.drawParagraph(p, 0, (100 - height) / 2);""")],
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)

ConstructorDoc( "Paragraph", "Creates an empty paragraph.",
    SeesDocs( "Paragraph.begin" ),
    NO_Examples,
    NO_Params,
    ReturnDoc( "The paragraph", "Paragraph" )
)

FunctionDoc( "Paragraph.begin", """Starts the content of the paragraph : what it had is dropped.

Everything added after the paragraph was laid out, drawn or asked for something is ignored, until `begin()` is called again.""",
    SeesDocs( "Paragraph.text|Paragraph.push|Paragraph.placeholder|Paragraph.layout" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "style", "The style of the text that has no other one", "TextStyle", NO_Default, IS_Obligated ),
      ParamDoc( "options", "How the lines are made, all optional", ObjectDoc([
        ("align", "'left', 'right', 'center', 'justify', 'start' (default) or 'end'", "string"),
        ("rtl", "The text is written from right to left ('start' is then the right)", "boolean"),
        ("wrap", "Lines are broken at the width given to `layout()` (default). False : only at the line feeds of the text", "boolean"),
        ("maxLines", "The lines after this one aren't made", "integer"),
        ("ellipsis", "What ends the last line when some text is left out (with `maxLines`)", "string")
      ]), NO_Default, IS_Optional ) ],
    NO_Returns
)

FunctionDoc( "Paragraph.text", "Adds text, in the last style that was pushed. A line feed ends a line.",
    SeesDocs( "Paragraph.begin|Paragraph.push" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "text", "The text", "string", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "Paragraph.push", "The text added from now on has this style, until `pop()` is called.",
    SeesDocs( "Paragraph.pop|Paragraph.text" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "style", "The style", "TextStyle", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "Paragraph.pop", "Ends the last style that was pushed : the text added from now on has the one before it.",
    SeesDocs( "Paragraph.push" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    NO_Returns
)

FunctionDoc( "Paragraph.placeholder", """Adds a box in the text : a place that is kept in a line, for something that is drawn apart (an image, another canvas).

It counts as one character.""",
    SeesDocs( "Paragraph.placeholders" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "width", "Width of the box", "float", NO_Default, IS_Obligated ),
      ParamDoc( "height", "Height of the box", "float", NO_Default, IS_Obligated ),
      ParamDoc( "baseline", "How far under the top of the box its baseline is, which is put on the one of the text (its bottom by default)", "float", NO_Default, IS_Optional ),
      ParamDoc( "align", "0 : the baselines are aligned (default). 1 : the middle of the box is the one of the text. 2 : its top is the one of the line. 3 : its bottom is the one of the line", "integer", 0, IS_Optional ) ],
    NO_Returns
)

FunctionDoc( "Paragraph.layout", "Makes the lines of the paragraph for a width. Nothing is done when they were already made for this width.",
    SeesDocs( "Paragraph.height|Paragraph.lines|Paragraph.maxWidth" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "width", "The width of the lines", "float", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The height of the lines", "float" )
)

FunctionDoc( "Paragraph.lines", "The lines of the paragraph.",
    SeesDocs( "Paragraph.layout|Paragraph.lineCount" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc( "7 numbers per line : the offsets of its start and of its end, its left, its top, its width, its height, and how far under the top of the paragraph its baseline is", "[float]" )
)

FunctionDoc( "Paragraph.rects", """The rectangles of a range of text : what a selection covers. One per line, more where the direction of the text changes.

The range has to be made of whole characters (see `cluster()`) : a part of one has no rectangle.""",
    SeesDocs( "Paragraph.cluster|Paragraph.caret" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "start", "Offset of the start of the range", "integer", NO_Default, IS_Obligated ),
      ParamDoc( "end", "Offset of its end", "integer", NO_Default, IS_Obligated ) ],
    ReturnDoc( "4 numbers per rectangle : left, top, width and height", "[float]" )
)

FunctionDoc( "Paragraph.placeholders", "Where the lines put the boxes added with `placeholder()`, in the order they were added.",
    SeesDocs( "Paragraph.placeholder" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    NO_Params,
    ReturnDoc( "4 numbers per box : left, top, width and height", "[float]" )
)

FunctionDoc( "Paragraph.caret", "Where a caret is drawn before the character at an offset (after the last one, for the length of the text).",
    SeesDocs( "Paragraph.offsetAt|Paragraph.cluster" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "offset", "Offset in the text", "integer", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The horizontal position of the caret, its top and its height", "[float]" )
)

FunctionDoc( "Paragraph.cluster", """The character that has a code unit : what a caret doesn't go into, like a letter with its accents or an emoji made of several ones.

A caret that moves by one character goes to the start or to the end of this range.""",
    SeesDocs( "Paragraph.caret|Paragraph.rects" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "offset", "Offset of one of its code units", "integer", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The offsets of its start and of its end, then its left, top, width and height (a line feed has no width). null at the end of the text", "[float]" )
)

FunctionDoc( "Paragraph.offsetAt", "The offset of the closest place for a caret to a point.",
    SeesDocs( "Paragraph.caret" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x", "Horizontal position, from the left of the paragraph", "float", NO_Default, IS_Obligated ),
      ParamDoc( "y", "Vertical position, from its top", "float", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The offset", "integer" )
)

for name, description, kind in [
    ("height", "Height of the lines.", "float"),
    ("longestLine", "Width of the longest line.", "float"),
    ("minWidth", "The width under which a word doesn't fit on a line.", "float"),
    ("maxWidth", "The width from which the text isn't broken in lines.", "float"),
    ("baseline", "How far under the top of the paragraph the baseline of its first line is.", "float"),
    ("lineCount", "Number of lines.", "integer"),
    ("length", "Length of the content : the one of its strings, and one per placeholder.", "integer"),
    ("truncated", "True when some text was left out (`maxLines`).", "boolean"),
    ("revision", "A number that changes each time the lines are made again : what was read from them has to be read again.", "integer")]:
    FieldDoc( "Paragraph." + name, description + ("" if name in ("length", "revision") else " Known once the paragraph is laid out."),
        SeesDocs( "Paragraph.layout" ),
        NO_Examples,
        IS_Dynamic, IS_Public, IS_Readonly,
        kind,
        NO_Default
    )

FunctionDoc( "CanvasRenderingContext2D.drawParagraph", "Draws a paragraph, as it was laid out. The transformations and the clip of the context apply, not its styles.",
    SeesDocs( "Paragraph|Paragraph.layout" ),
    NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "paragraph", "The paragraph", "Paragraph", NO_Default, IS_Obligated ),
      ParamDoc( "x", "Left of the paragraph", "float", NO_Default, IS_Obligated ),
      ParamDoc( "y", "Top of the paragraph", "float", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "Canvas.setMeasure", """The size of the canvas comes from a paragraph : the layout gives it the width it would give any canvas, and asks the paragraph for the height of its lines at that width. A canvas that isn't stretched is as wide as the text.

The canvas can't have children. Call it again when the content of the paragraph changes, and draw the paragraph in the `paint` event of the canvas.""",
    SeesDocs( "Paragraph|CanvasRenderingContext2D.drawParagraph" ),
    [ExampleDoc( """var p = new Paragraph();
var canvas = new Canvas();

p.begin(new TextStyle({size: 16}), {});
p.text("A text that is as high as the lines it needs");
canvas.setMeasure(p);
canvas.addEventListener("paint", function() {
    var ctx = canvas.getContext("2d");

    canvas.clear();
    p.layout(canvas.getDimensions().width);
    ctx.drawParagraph(p, 0, 0);
});
document.canvas.add(canvas);""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "paragraph", "The paragraph, or null for a canvas that has its own size again", "Paragraph", NO_Default, IS_Obligated ) ],
    NO_Returns
)
