# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The guide is docs/apps/native/style.md

from dokumentor import *

NODE = "StyleNode|StyleRules"

ClassDoc("StyleNode", """A node of a tree that CSS selectors are matched against.

It has a name, an id, classes, attributes and states, and nothing else: what it stands for (a canvas, a row of a list, an element of a document) is yours to say. It needs no document, and exists in the frontend, in the server and in the threads.

A tree lasts as long as one of its nodes is kept.""",
    SeesDocs(NODE),
    [ExampleDoc("""const menu = new StyleNode("menu");
const open = new StyleNode("item"), save = new StyleNode("item");

menu.className = "main wide";
menu.appendChild(open);
menu.appendChild(save);
save.className = "primary";

console.log(save.matches("menu.main > item:last-child"));     // true
console.log(menu.querySelector(".primary") === save);         // true""")],
    products=["Frontend", "Server"])

ConstructorDoc("StyleNode", "A node that is nowhere. Only the name is needed, the rest can be set later.",
    SeesDocs(NODE),
    NO_Examples,
    [
        ParamDoc("name", "What a type selector compares (`item`)", "string", NO_Default, IS_Obligated),
        ParamDoc("id", "The id", "string", NO_Default, IS_Optional),
        ParamDoc("className", "The classes, separated by spaces", "string", NO_Default, IS_Optional),
        ParamDoc("foldsCase", "See `StyleNode.foldsCase`", "boolean", "false", IS_Optional),
        ParamDoc("data", "See `StyleNode.data`", "any", NO_Default, IS_Optional)
    ],
    ReturnDoc("The node", "StyleNode"))

for name, description, typed, default in [
    ("name", "What a type selector compares.", "string", NO_Default),
    ("id", "The id, what `#id` compares.", "string", NO_Default),
    ("className", "The classes, separated by spaces as in HTML.", "string", NO_Default),
    ("namespace", "Two nodes with the same name and different namespaces aren't of the same type (`:first-of-type`, `:nth-of-type()`). A type selector matches the name whatever the namespace.", "string", NO_Default),
    ("data", "Anything, for the application: what the node stands for, to find it from a node a query gives.", "any", NO_Default),
    ("foldsCase", "When true, selectors compare the names of types and attributes in lowercase with the ones of this node, which is what an element of HTML wants.", "boolean", "false"),
    ("hasContent", "Set to true when the node has something that isn't a node (text): it isn't `:empty` then.", "boolean", "false"),
]:
    FieldDoc("StyleNode." + name, description, SeesDocs(NODE), NO_Examples,
        IS_Dynamic, IS_Public, IS_ReadWrite, typed, default)

for name, description in [
    ("parent", "The node it's in, or null."),
    ("firstChild", "Its first child, or null."),
    ("lastChild", "Its last child, or null."),
    ("previousSibling", "The node before it in its parent, or null."),
    ("nextSibling", "The node after it in its parent, or null."),
]:
    FieldDoc("StyleNode." + name, description, SeesDocs(NODE), NO_Examples,
        IS_Dynamic, IS_Public, IS_Readonly, "StyleNode", NO_Default)

FunctionDoc("StyleNode.appendChild", "Puts a node at the end of this one. A node that is somewhere leaves it first. Throws when a node would be in itself.",
    SeesDocs("StyleNode.insertBefore|StyleNode.remove"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ParamDoc("child", "The node to add", "StyleNode", NO_Default, IS_Obligated)],
    ReturnDoc("The child", "StyleNode"))

FunctionDoc("StyleNode.insertBefore", "Puts a node in this one, before one of its children.",
    SeesDocs("StyleNode.appendChild|StyleNode.remove"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("child", "The node to add", "StyleNode", NO_Default, IS_Obligated),
        ParamDoc("before", "The child it goes before, null for the end", "StyleNode", NO_Default, IS_Obligated)
    ],
    ReturnDoc("The child", "StyleNode"))

FunctionDoc("StyleNode.remove", "Takes the node out of what it's in.",
    SeesDocs("StyleNode.appendChild|StyleNode.insertBefore"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast, NO_Params, NO_Returns)

FunctionDoc("StyleNode.setAttribute", "Gives an attribute to the node, for the selectors like `[name=value]`.",
    SeesDocs("StyleNode.getAttribute|StyleNode.removeAttribute|StyleNode.setInsensitiveAttributes"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("name", "Name of the attribute", "string", NO_Default, IS_Obligated),
        ParamDoc("value", "Its value", "string", NO_Default, IS_Obligated)
    ],
    NO_Returns)

FunctionDoc("StyleNode.getAttribute", "The value of an attribute.",
    SeesDocs("StyleNode.setAttribute|StyleNode.removeAttribute"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ParamDoc("name", "Name of the attribute", "string", NO_Default, IS_Obligated)],
    ReturnDoc("The value, or null without this attribute", "string", nullable=True))

FunctionDoc("StyleNode.removeAttribute", "Removes an attribute.",
    SeesDocs("StyleNode.setAttribute|StyleNode.getAttribute"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ParamDoc("name", "Name of the attribute", "string", NO_Default, IS_Obligated)],
    NO_Returns)

FunctionDoc("StyleNode.setState", """Says whether the node is in a state.

Any pseudo-class that isn't about the tree is a state, by its name: `:hover` asks for the state `hover`. None is built in.""",
    SeesDocs("StyleNode.getState|StyleRules.defineState"),
    [ExampleDoc("""const item = new StyleNode("item");
item.setState("hover", true);
console.log(item.matches(":hover"));     // true""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("name", "Name of the state", "string", NO_Default, IS_Obligated),
        ParamDoc("value", "true, false, or null when it isn't known anymore", "boolean", NO_Default, IS_Obligated)
    ],
    NO_Returns)

FunctionDoc("StyleNode.getState", "What `setState()` said of a state.",
    SeesDocs("StyleNode.setState"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ParamDoc("name", "Name of the state", "string", NO_Default, IS_Obligated)],
    ReturnDoc("true, false, or null when it wasn't set", "boolean", nullable=True))

SELECTOR = [ParamDoc("selector", "A list of CSS selectors. A `SyntaxError` is thrown when it isn't one", "string", NO_Default, IS_Obligated)]
QUERIES = "StyleNode.matches|StyleNode.closest|StyleNode.querySelector|StyleNode.querySelectorAll"

FunctionDoc("StyleNode.matches", "Whether the node matches one of the selectors of a list.",
    SeesDocs(QUERIES), NO_Examples, IS_Dynamic, IS_Public, IS_Fast, SELECTOR,
    ReturnDoc("true when it does", "boolean"))

FunctionDoc("StyleNode.closest", "The node, or the closest of its parents, that matches.",
    SeesDocs(QUERIES), NO_Examples, IS_Dynamic, IS_Public, IS_Fast, SELECTOR,
    ReturnDoc("The node found or null", "StyleNode", nullable=True))

FunctionDoc("StyleNode.querySelector", "The first node under this one that matches, in the order of the tree. `:scope` is this node.",
    SeesDocs(QUERIES), NO_Examples, IS_Dynamic, IS_Public, IS_Fast, SELECTOR,
    ReturnDoc("The node found or null", "StyleNode", nullable=True))

FunctionDoc("StyleNode.querySelectorAll", "All the nodes under this one that match, in the order of the tree.",
    SeesDocs(QUERIES), NO_Examples, IS_Dynamic, IS_Public, IS_Slow, SELECTOR,
    ReturnDoc("The nodes", "[StyleNode]"))

FunctionDoc("StyleNode.specificity", "The specificity of the first selector of a list.",
    SeesDocs(NODE),
    [ExampleDoc("""console.log(StyleNode.specificity("#main .wide item"));     // 1,1,1""")],
    IS_Static, IS_Public, IS_Fast, SELECTOR,
    ReturnDoc("How many ids, classes and names it has", "[integer]"))

FunctionDoc("StyleNode.setInsensitiveAttributes", "Names the attributes whose values are compared whatever their case, for the nodes that have `foldsCase`. One list for the whole process, to give once.",
    SeesDocs("StyleNode.foldsCase"),
    [ExampleDoc("""StyleNode.setInsensitiveAttributes(["type", "dir"]);""")],
    IS_Static, IS_Public, IS_Fast,
    [ParamDoc("names", "Names of the attributes", "[string]", NO_Default, IS_Obligated)],
    NO_Returns)

ClassDoc("StyleRules", """A list of rules: selectors, each known by the number it was added as. It tells which ones a node matches, in the order of the cascade of CSS.

What a rule declares isn't known here: keep it by number.""",
    SeesDocs(NODE),
    [ExampleDoc("""const rules = new StyleRules(), declared = [];
const rule = (selector, style) => { declared[rules.add(selector)] = style; };

rule("item", { color: "black", padding: 4 });
rule("item.primary", { color: "blue" });

const node = new StyleNode("item");
node.className = "primary";

const style = {};
for (const n of rules.match(node)) {
    Object.assign(style, declared[n]);       // the later ones win
}
console.log(JSON.stringify(style));          // {"color":"blue","padding":4}""")],
    products=["Frontend", "Server"])

ConstructorDoc("StyleRules", "An empty list of rules.", SeesDocs(NODE), NO_Examples, NO_Params,
    ReturnDoc("The rules", "StyleRules"))

FieldDoc("StyleRules.length", "How many rules there are.", SeesDocs("StyleRules.add|StyleRules.clear"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Readonly, "integer", NO_Default)

FunctionDoc("StyleRules.add", "Adds a rule. Throws a `SyntaxError`, and adds nothing, when the text isn't a selector.",
    SeesDocs("StyleRules.match|StyleRules.clear"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("selector", "A list of CSS selectors", "string", NO_Default, IS_Obligated),
        ParamDoc("layer", "The rules of a higher layer win over the others, whatever their specificity", "float", "0", IS_Optional)
    ],
    ReturnDoc("The number of the rule: 0, then 1...", "integer"))

PSEUDO = [
    ParamDoc("node", "The node", "StyleNode", NO_Default, IS_Obligated),
    ParamDoc("pseudoElement", "Only the rules for this pseudo-element (`\"before\"`)", "string", NO_Default, IS_Optional)
]

FunctionDoc("StyleRules.match", "The rules a node matches, the one that wins last: by layer, then specificity, then order.",
    SeesDocs("StyleRules.signature|StyleRules.matched"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast, PSEUDO,
    ReturnDoc("The numbers of the rules", "[integer]"))

FunctionDoc("StyleRules.signature", """A number for what a node matches: the same one for all the nodes that match the same rules by the same selectors.

What is worked out of the rules (a style) can then be made once per number. The numbers last until `clear()`.""",
    SeesDocs("StyleRules.match|StyleRules.matched"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast, PSEUDO,
    ReturnDoc("The number, 0 when no rule matches", "integer"))

FunctionDoc("StyleRules.matched", "What a number given by `signature()` stands for.",
    SeesDocs("StyleRules.signature"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast,
    [ParamDoc("signature", "What `signature()` returned", "integer", NO_Default, IS_Obligated)],
    ReturnDoc("`[rule, selector, rule, selector...]` in the order of the cascade: each rule, with which selector of its list matched", "[integer]"))

FunctionDoc("StyleRules.defineState", """Gives a function to ask for a state that isn't set on a node.

It's called while a node is matched by `match()` or `signature()`, maybe several times: it must not change the tree.""",
    SeesDocs("StyleNode.setState"),
    [ExampleDoc("""const rules = new StyleRules();
rules.defineState("enabled", (node) => !node.data.disabled);
rules.add("item:enabled");

console.log(rules.match(new StyleNode("item", "", "", false, { disabled: false })).length);     // 1""")],
    IS_Dynamic, IS_Public, IS_Fast,
    [
        ParamDoc("name", "Name of the state", "string", NO_Default, IS_Obligated),
        CallbackDoc("fn", "Tells whether the node is in the state. null: nobody to ask anymore", [
            ParamDoc("node", "The node", "StyleNode", NO_Default, IS_Obligated),
            ParamDoc("argument", "What the pseudo-class has between its parentheses (`:lang(fr)`)", "string", NO_Default, IS_Optional)
        ])
    ],
    NO_Returns)

FunctionDoc("StyleRules.clear", "Removes all the rules. The numbers start again from 0.",
    SeesDocs("StyleRules.add"), NO_Examples,
    IS_Dynamic, IS_Public, IS_Fast, NO_Params, NO_Returns)
