/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    StyleNode : a tree of nodes that selectors are matched against, without any document
    (src/Style, tests/gunittest/style.cpp has the tests of the selectors themselves).
*/

function tree() {
    const root = new StyleNode("root"), list = new StyleNode("list");
    const items = [new StyleNode("item"), new StyleNode("item"), new StyleNode("item")];

    root.appendChild(list);
    list.id = "main";
    list.className = "menu  wide";

    for (const item of items) {
        list.appendChild(item);
    }

    items[1].className = "on";
    items[1].setAttribute("lang", "en-US");

    return { root, list, items };
}

Tests.register("StyleNode: what a node is", function() {
    const { list, items } = tree();

    Assert.equal(typeof StyleNode, "function");
    Assert.equal(list.name, "list");
    Assert.equal(list.id, "main");
    Assert.equal(list.className, "menu wide");
    Assert.equal(new StyleNode().name, "");

    list.name = "menu";
    Assert.equal(list.name, "menu");
    Assert(list.matches("menu#main.wide"));

    Assert.equal(items[1].getAttribute("lang"), "en-US");
    Assert.equal(items[1].getAttribute("other"), null);
    items[1].removeAttribute("lang");
    Assert.equal(items[1].getAttribute("lang"), null);

    Assert.equal(items[0].getState("hover"), null);
    items[0].setState("hover", true);
    Assert.equal(items[0].getState("hover"), true);
    Assert(items[0].matches(":hover"));
    Assert(items[1].matches(":hover + .on"));
    items[0].setState("hover", false);
    Assert.equal(items[0].getState("hover"), false);
    Assert(!items[0].matches(":hover"));
    items[0].setState("hover", null);
    Assert.equal(items[0].getState("hover"), null);

    Assert.equal(list.foldsCase, false);
    Assert(!list.matches("MENU"));
    list.foldsCase = true;
    Assert(list.matches("MENU"));

    Assert(items[0].matches(":empty"));
    items[0].hasContent = true;
    Assert(!items[0].matches(":empty"));
});

Tests.register("StyleNode: the tree", function() {
    const { root, list, items } = tree();

    Assert.strictEqual(list.parent, root);
    Assert.strictEqual(root.parent, null);
    Assert.strictEqual(list.firstChild, items[0]);
    Assert.strictEqual(list.lastChild, items[2]);
    Assert.strictEqual(items[1].previousSibling, items[0]);
    Assert.strictEqual(items[1].nextSibling, items[2]);
    Assert.strictEqual(items[2].nextSibling, null);

    /* A node that is put somewhere leaves where it was */
    Assert.strictEqual(list.insertBefore(items[2], items[0]), items[2]);
    Assert.strictEqual(list.firstChild, items[2]);
    Assert.strictEqual(items[2].nextSibling, items[0]);
    Assert.strictEqual(list.lastChild, items[1]);

    items[2].remove();
    Assert.strictEqual(items[2].parent, null);
    Assert.strictEqual(list.firstChild, items[0]);
    items[2].remove();

    Assert.throws(() => list.appendChild({}));
    Assert.throws(() => items[0].appendChild(root));
    Assert.throws(() => list.appendChild(list));
    Assert.throws(() => list.insertBefore(items[2], root));
    Assert.strictEqual(root.firstChild, list);
});

Tests.register("StyleNode: selectors", function() {
    const { root, list, items } = tree();

    Assert(items[1].matches("list > item:nth-child(2)[lang|=en]"));
    Assert(items[2].matches("item:not(.on):last-child"));
    Assert(list.matches(":has(> .on)"));
    Assert(!root.matches(":has(> .on)"));
    Assert(root.matches(":root"));

    Assert.strictEqual(root.querySelector(".on"), items[1]);
    Assert.strictEqual(root.querySelector("note"), null);
    Assert.strictEqual(list.querySelector(":scope > item"), items[0]);
    Assert.strictEqual(items[1].closest("list"), list);
    Assert.strictEqual(items[1].closest("note"), null);

    const all = root.querySelectorAll("item, list");

    Assert(Array.isArray(all));
    Assert.equal(all.length, 4);
    Assert.strictEqual(all[0], list);
    Assert.strictEqual(all[3], items[2]);

    Assert.equal(String(StyleNode.specificity("#a .b:hover c")), "1,2,1");
    Assert.equal(String(StyleNode.specificity(":where(#a) c")), "0,0,1");

    for (const text of ["", "a >", "[a", ":not()", "a..b"]) {
        Assert.throws(() => root.matches(text), "\"" + text + "\" isn't a selector");
        Assert.throws(() => root.querySelector(text));
    }
});

Tests.register("StyleNode: a tree lasts as long as one of its nodes", function() {
    /* Only a leaf is kept : what it's in, and its siblings, must still be there after collections */
    let leaf = (function() {
        const { items } = tree();

        items[0].setAttribute("kept", "yes");

        return items[2];
    })();

    /* What makes the engine collect : garbage, many times over */
    for (let round = 0; round < 40; round++) {
        const garbage = [];

        for (let i = 0; i < 20000; i++) {
            garbage.push({ i, text: "garbage " + i });
        }
    }

    const list = leaf.parent;

    Assert(list !== null, "The parent of the leaf is gone");
    Assert.equal(list.id, "main");
    Assert.equal(list.parent.name, "root");
    Assert.equal(list.firstChild.getAttribute("kept"), "yes");
    Assert.equal(list.parent.querySelectorAll("item").length, 3);
    Assert(leaf.matches("root > #main > item:last-child"));
});

Tests.register("StyleRules: the rules a node matches, in the order of the cascade", function() {
    const { root, list, items } = tree();
    const rules = new StyleRules();
    const declared = [];
    const rule = (selector, what, layer) => {
        declared[rules.add(selector, layer)] = what;
    };

    rule("item", "every item");
    rule(".on", "the one that is on");
    rule("*", "anything");
    rule("list > item:last-child, #main", "the last one, and the list");
    rule("item", "every item, again");
    rule("item::before", "what comes before an item");
    rule("item", "the defaults", 0);
    rule(".on", "what must win", 5);

    Assert.equal(rules.length, 8);

    const of = (node, pseudo) => rules.match(node, pseudo).map((n) => declared[n]).join(" < ");

    /* The lightest first, then the one that was added last; a layer over everything under it */
    Assert.equal(of(items[0]), "anything < every item < every item, again < the defaults");
    Assert.equal(of(items[1]),
                 "anything < every item < every item, again < the defaults < the one that is on < what must win");
    Assert.equal(of(items[2]), "anything < every item < every item, again < the defaults < the last one, and the list");
    Assert.equal(of(list), "anything < the last one, and the list");
    Assert.equal(of(root), "anything");
    Assert.equal(of(items[0], "before"), "what comes before an item");
    Assert.equal(of(items[0], "after"), "");

    /* What a node is when it's asked */
    items[0].className = "on";
    Assert.equal(rules.match(items[0]).length, 6);

    Assert.throws(() => rules.add("a >"));
    Assert.throws(() => rules.match({}));
    Assert.equal(rules.length, 8);

    rules.clear();
    Assert.equal(rules.length, 0);
    Assert.equal(rules.match(items[0]).length, 0);
    Assert.equal(rules.add("item"), 0);
});

Tests.register("StyleNode: what the constructor takes, data and namespaces", function() {
    const owner = { what: "anything" };
    const node = new StyleNode("Item", "one", "a b", true, owner);

    Assert.equal(node.name, "Item");
    Assert.equal(node.id, "one");
    Assert.equal(node.className, "a b");
    Assert.equal(node.foldsCase, true);
    Assert.strictEqual(node.data, owner);
    Assert(node.matches("#one.a.b"));

    const plain = new StyleNode("item", null, undefined);

    Assert.equal(plain.id, "");
    Assert.equal(plain.className, "");
    Assert.equal(plain.foldsCase, false);
    Assert.strictEqual(plain.data, undefined);
    plain.data = 12;
    Assert.strictEqual(plain.data, 12);

    /* The same name from another namespace is another type, which a selector matches by its name all the same */
    const { list, items } = tree();

    Assert(!items[1].matches("item:first-of-type"));
    Assert.equal(items[1].namespace, "");
    items[1].namespace = "http://www.w3.org/2000/svg";
    Assert.equal(items[1].namespace, "http://www.w3.org/2000/svg");
    Assert(items[1].matches("item:first-of-type"));
    Assert(items[2].matches("item:nth-of-type(2)"));
    Assert.equal(list.querySelectorAll("item").length, 3);

    /* The values of some attributes whatever their case, for the nodes that fold it */
    const input = new StyleNode("input", "", "", true), other = new StyleNode("input");

    input.setAttribute("type", "CheckBox");
    other.setAttribute("type", "CheckBox");
    Assert(!input.matches("[type=checkbox]"));
    StyleNode.setInsensitiveAttributes(["type"]);
    Assert(input.matches("[type=checkbox]"));
    Assert(!other.matches("[type=checkbox]"));
    Assert(other.matches("[type=checkbox i]"));
    StyleNode.setInsensitiveAttributes([]);
    Assert(!input.matches("[type=checkbox]"));
});

Tests.register("StyleRules: signatures, the nodes that match the same rules", function() {
    const { root, list, items } = tree();
    const rules = new StyleRules();

    rules.add("item");
    rules.add(".on, list > item.on");
    rules.add("#main");

    const first = rules.signature(items[0]);

    Assert(first > 0);
    Assert.equal(rules.signature(items[2]), first);
    Assert.equal(rules.signature(items[0]), first);
    Assert(rules.signature(items[1]) !== first);
    Assert.equal(rules.signature(root), 0);

    /* [rule, selector, ...] : the second selector of the rule 1 is the heaviest that matches */
    Assert.equal(String(rules.matched(first)), "0,0");
    Assert.equal(String(rules.matched(rules.signature(items[1]))), "0,0,1,1");
    Assert.equal(String(rules.matched(rules.signature(list))), "2,0");
    Assert.equal(rules.matched(0).length, 0);
    Assert.equal(rules.matched(12345).length, 0);

    Assert.equal(rules.signature(items[0], "before"), 0);
    Assert.throws(() => rules.signature({}));
});

Tests.register("StyleRules: the states that are asked", function() {
    const { root, list, items } = tree();
    const rules = new StyleRules();
    const asked = [];

    rules.add("item:odd");
    rules.add("item:lang(fr, en)");
    rules.add("item:unknown");
    rules.add("item:hover");

    /* Nobody to ask : a state that isn't set is false */
    Assert.equal(String(rules.match(items[0])), "");

    rules.defineState("odd", (node, argument) => {
        asked.push(node, argument);

        return node === items[0] || node === items[2];
    });
    rules.defineState("lang", (node, argument) => argument.includes("fr") && node === items[1]);

    Assert.equal(String(rules.match(items[0])), "0");
    Assert.strictEqual(asked[0], items[0]);
    Assert.strictEqual(asked[1], undefined);
    Assert.equal(String(rules.match(items[1])), "1");
    Assert.equal(rules.signature(items[0]), rules.signature(items[2]));

    /* What a node says itself isn't asked */
    asked.length = 0;
    items[0].setState("odd", false);
    Assert.equal(String(rules.match(items[0])), "");
    Assert.equal(asked.length, 0);
    items[0].setState("hover", true);
    Assert.equal(String(rules.match(items[0])), "3");

    /* A function that throws : the call does */
    rules.defineState("unknown", () => {
        throw new Error("asked too much");
    });
    Assert.throws(() => rules.match(items[1]));
    Assert.throws(() => rules.signature(items[1]));

    rules.defineState("unknown", null);
    Assert.equal(String(rules.match(items[1])), "1");
    Assert.throws(() => rules.defineState("odd", 12));
});
