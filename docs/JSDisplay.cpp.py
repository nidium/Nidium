# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

ClassDoc( "DisplayTree", """An interface made of nodes and styles, displayed in a canvas : elements that have a style, and texts, as a document describes them. Nidium makes their boxes (canvases laid out by Yoga, the paragraphs of the text, what each box paints) and keeps them up to date when the tree changes.

The canvas keeps its tree (`canvas.displayTree`). What the canvas draws itself is under the boxes.""",
    SeesDocs( "DisplayNode|DisplayStyle|BoxStyle|TextStyle" ),
    [ExampleDoc( """var tree = new DisplayTree(document.canvas);
var node = new DisplayNode();

node.setStyle(new DisplayStyle({
    layout: {paddingLeft: 12, paddingTop: 8},
    box: new BoxStyle({background: "#ffffff", radius: 8}),
    text: new TextStyle({size: 14, color: "#222222"})
}));
node.appendChild(new DisplayNode("Some text"));
tree.root.appendChild(node);""")],
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)

ConstructorDoc( "DisplayTree", "Creates a tree whose nodes are displayed in a canvas.",
    SeesDocs( "DisplayTree.root" ),
    NO_Examples,
    [ ParamDoc( "canvas", "The canvas, which has no other tree", "Canvas", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The tree", "DisplayTree" )
)

FieldDoc( "DisplayTree.root", "The node whose box is the canvas. It has no style.",
    SeesDocs( "DisplayNode" ), NO_Examples, IS_Dynamic, IS_Public, IS_Readonly, "DisplayNode", NO_Default )

FieldDoc( "DisplayTree.paragraphsBuilt", "The number of paragraphs made since the tree exists : a text that didn't change isn't made again.",
    NO_Sees, NO_Examples, IS_Dynamic, IS_Public, IS_Readonly, "integer", NO_Default )

FunctionDoc( "DisplayTree.flush", "Looks at what changed now, instead of at the next frame.",
    NO_Sees, NO_Examples, IS_Dynamic, IS_Public, IS_Fast, NO_Params,
    ReturnDoc( "False when nothing had changed", "boolean" )
)

FunctionDoc( "DisplayTree.nodeAt", "The node that displays what is at a point of the window, as it was at the last frame : the deepest one, a span of a text included.",
    NO_Sees, NO_Examples, IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "x", "Horizontal position in the window", "float", NO_Default, IS_Obligated ),
      ParamDoc( "y", "Vertical position in the window", "float", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The node, or null", "DisplayNode" )
)

ClassDoc( "DisplayNode", """A node of a `DisplayTree` : an element, which has a style and children, or a text.

A node keeps what it's in and what it has alive.""",
    SeesDocs( "DisplayTree|DisplayStyle" ),
    NO_Examples,
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)

ConstructorDoc( "DisplayNode", "Creates an element, or a text when a string is given.",
    SeesDocs( "DisplayNode.setStyle" ),
    NO_Examples,
    [ ParamDoc( "text", "The text of a text node. Nothing for an element", "string", NO_Default, IS_Optional ),
      ParamDoc( "data", "What the node stands for, for who makes it", "any", NO_Default, IS_Optional ) ],
    ReturnDoc( "The node", "DisplayNode" )
)

FunctionDoc( "DisplayNode.appendChild", "Puts a node at the end of this element. It's taken from where it was.",
    SeesDocs( "DisplayNode.insertBefore|DisplayNode.remove" ), NO_Examples, IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "node", "The node", "DisplayNode", NO_Default, IS_Obligated ) ],
    ReturnDoc( "The node", "DisplayNode" )
)

FunctionDoc( "DisplayNode.insertBefore", "Puts a node in this element, before one of its children.",
    SeesDocs( "DisplayNode.appendChild" ), NO_Examples, IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "node", "The node", "DisplayNode", NO_Default, IS_Obligated ),
      ParamDoc( "before", "A child of this element, or null for the end", "DisplayNode", "null", IS_Optional ) ],
    ReturnDoc( "The node", "DisplayNode" )
)

FunctionDoc( "DisplayNode.remove", "Takes the node out of what it's in.",
    NO_Sees, NO_Examples, IS_Dynamic, IS_Public, IS_Fast, NO_Params, NO_Returns )

FunctionDoc( "DisplayNode.setStyle", "Gives an element its style. Without one it isn't displayed, nor what it has.",
    SeesDocs( "DisplayStyle" ), NO_Examples, IS_Dynamic, IS_Public, IS_Fast,
    [ ParamDoc( "style", "The style, or null", "DisplayStyle", NO_Default, IS_Obligated ) ],
    NO_Returns
)

FunctionDoc( "DisplayNode.getBounds", "Where the node is displayed, as of the last frame. For a span, what its text covers.",
    NO_Sees, NO_Examples, IS_Dynamic, IS_Public, IS_Fast, NO_Params,
    ReturnDoc( "Its place in the window, or null when it isn't displayed", ObjectDoc([
        ("left", "Left", "float"), ("top", "Top", "float"), ("width", "Width", "float"), ("height", "Height", "float") ]) )
)

for name, description, kind, readonly in [
    ("text", "The text of a text node, null for an element.", "string", False),
    ("data", "What the node stands for, for who makes it.", "any", False),
    ("lineBreak", "True for an element that ends a line of the text it's in, and displays nothing else.", "boolean", False),
    ("parent", "The element it's in, or null.", "DisplayNode", True),
    ("firstChild", "Its first child, or null.", "DisplayNode", True),
    ("lastChild", "Its last child, or null.", "DisplayNode", True),
    ("previousSibling", "The node before it, or null.", "DisplayNode", True),
    ("nextSibling", "The node after it, or null.", "DisplayNode", True),
    ("isText", "True for a text.", "boolean", True),
    ("isSpan", "True for an inline element that is a part of the text of the box it's in : it has no canvas.", "boolean", True),
    ("hasCanvas", "True for an element that has a box of its own.", "boolean", True)]:
    FieldDoc( "DisplayNode." + name, description,
        NO_Sees, NO_Examples, IS_Dynamic, IS_Public, IS_Readonly if readonly else IS_ReadWrite, kind, NO_Default )

ClassDoc( "DisplayStyle", """The style of an element of a `DisplayTree` : the kind of box it is, its layout, what it paints, its text.

A style can't be changed once it's created : the same one is given to every node that looks like this.""",
    SeesDocs( "DisplayNode.setStyle|BoxStyle|TextStyle|Canvas.setLayout" ),
    NO_Examples,
    NO_Extends,
    NO_Inherrits,
    products=["Frontend"]
)

ConstructorDoc( "DisplayStyle", "Creates a style.",
    SeesDocs( "DisplayNode.setStyle" ),
    NO_Examples,
    [ ParamDoc( "options", "What the style is made of, all optional", ObjectDoc([
        ("display", "'block' (default), 'flex', 'inline', 'inline-block', 'inline-flex' or 'contents'", "string"),
        ("layout", "The layout of the box, as `Canvas.setLayout()` takes it. `block`, `flex` and `atom` are the ones of a box that is a child of a block, an item of a flex container, or a box in a text", "any"),
        ("box", "What the box paints", "BoxStyle"),
        ("text", "The style of its text", "TextStyle"),
        ("opacity", "From 0 to 1", "float"),
        ("outOfFlow", "True for a box that its layout places : it isn't a part of the text around it", "boolean"),
        ("plain", "False for an inline element that has something of a box : it's then a box in the text, not a span of it", "boolean"),
        ("ownsText", "False for a box whose text has its own canvas", "boolean"),
        ("row", "True for a flex container in a row : its texts get narrower", "boolean"),
        ("scrollX", "The wheel scrolls what it has, horizontally", "boolean"),
        ("scrollY", "The wheel scrolls what it has, vertically", "boolean"),
        ("decoration", "Lines drawn on its text : 1 under it, 2 over it, 4 through it", "integer"),
        ("decorationColor", "Color of these lines", "string"),
        ("decorationStyle", "'solid', 'double', 'dotted', 'dashed' or 'wavy'", "string"),
        ("background", "As a span : the color behind its text", "string"),
        ("baselineShift", "As a span : how far under its line its text is", "float"),
        ("hidden", "No line nor background on its text", "boolean"),
        ("align", "'left', 'right', 'center', 'justify', 'start' or 'end'", "string"),
        ("rtl", "Right to left", "boolean"),
        ("wrap", "False keeps each paragraph on one line", "boolean"),
        ("maxLines", "The most lines a paragraph has : what is left out ends with an ellipsis", "integer"),
        ("collapse", "Several white spaces are one (true by default)", "boolean"),
        ("newlines", "New lines are kept", "boolean"),
        ("nowrap", "Its text doesn't break, in a paragraph that does", "boolean"),
        ("transform", "'uppercase', 'lowercase' or 'capitalize'", "string"),
        ("atomTop", "As a box in a text : its top margin", "float"),
        ("atomWidth", "The sum of its left and right margins", "float"),
        ("atomHeight", "The sum of its top and bottom margins", "float"),
        ("atomAlign", "How it's placed in its line : 0 on the baseline, 1 in the middle, 2 at the top, 3 at the bottom", "integer")
    ]), NO_Default, IS_Optional ) ],
    ReturnDoc( "The style", "DisplayStyle" )
)
