/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <memory>
#include <string>
#include <vector>

#include "unittest.h"

#include <Style/Node.h>
#include <Style/Selector.h>

using namespace Nidium::Style;

namespace {

/*
    <root>
      <list id="main" class="menu wide" data-kind="Top">
        <item class="first">
        <item class="second on" lang="en-US">
          <label>
        <item>
        <note>
      <side>
*/
struct Tree
{
    Node root{ "root" }, list{ "list" }, a{ "item" }, b{ "item" }, c{ "item" }, note{ "note" }, label{ "label" },
        side{ "side" };

    Tree()
    {
        root.insertBefore(&list);
        root.insertBefore(&side);
        list.insertBefore(&a);
        list.insertBefore(&b);
        list.insertBefore(&c);
        list.insertBefore(&note);
        b.insertBefore(&label);
        list.setId("main");
        list.setClasses("menu  wide");
        list.setAttribute("data-kind", "Top");
        a.setClasses("first");
        b.setClasses("second on");
        b.setAttribute("lang", "en-US");
    }
};

bool Matches(const Node &node, const char *text, const Selector::Context &context = Selector::Context())
{
    std::string error;
    auto selector = Selector::Parse(text, &error);

    EXPECT_TRUE(selector != nullptr) << text << " : " << error;

    return selector && selector->matches(&node, context);
}

bool Parses(const char *text)
{
    return Selector::Parse(text) != nullptr;
}

uint32_t SpecificityOf(const char *text)
{
    auto selector = Selector::Parse(text);

    return selector ? selector->list()[0].specificity : 0xFFFFFFFF;
}

} // namespace

TEST(Style, NodeTree)
{
    Tree t;

    EXPECT_EQ(t.list.first(), &t.a);
    EXPECT_EQ(t.list.last(), &t.note);
    EXPECT_EQ(t.b.previous(), &t.a);
    EXPECT_EQ(t.b.next(), &t.c);
    EXPECT_EQ(t.label.parent(), &t.b);

    /* Moved : it leaves where it was */
    t.list.insertBefore(&t.c, &t.a);
    EXPECT_EQ(t.list.first(), &t.c);
    EXPECT_EQ(t.c.next(), &t.a);
    EXPECT_EQ(t.b.next(), &t.note);

    t.c.remove();
    EXPECT_EQ(t.c.parent(), nullptr);
    EXPECT_EQ(t.list.first(), &t.a);

    /* Not in itself, nor in what it has */
    t.label.insertBefore(&t.list);
    EXPECT_EQ(t.list.parent(), &t.root);

    /* The order of the tree */
    EXPECT_EQ(t.root.following(&t.root), &t.list);
    EXPECT_EQ(t.label.following(&t.root), &t.note);
    EXPECT_EQ(t.note.following(&t.root), &t.side);
    EXPECT_EQ(t.side.following(&t.root), nullptr);
    EXPECT_EQ(t.note.following(&t.list), nullptr);

    {
        Node gone("gone");

        t.side.insertBefore(&gone);
        EXPECT_EQ(t.side.first(), &gone);
    }

    /* A node that is destroyed leaves the tree */
    EXPECT_EQ(t.side.first(), nullptr);
}

TEST(Style, Atoms)
{
    EXPECT_EQ(Intern(""), 0u);
    EXPECT_EQ(Intern("item"), Intern(std::string("it") + "em"));
    EXPECT_NE(Intern("item"), Intern("Item"));
    EXPECT_EQ(InternLower("ITEM"), Intern("item"));
    EXPECT_EQ(Text(Intern("menu")), "menu");
}

TEST(Style, SimpleSelectors)
{
    Tree t;

    EXPECT_TRUE(Matches(t.list, "list"));
    EXPECT_TRUE(Matches(t.list, "*"));
    EXPECT_FALSE(Matches(t.list, "item"));
    EXPECT_FALSE(Matches(t.list, "LIST"));
    EXPECT_TRUE(Matches(t.list, "#main"));
    EXPECT_FALSE(Matches(t.list, "#Main"));
    EXPECT_TRUE(Matches(t.list, ".menu"));
    EXPECT_TRUE(Matches(t.list, ".menu.wide"));
    EXPECT_FALSE(Matches(t.list, ".menu.narrow"));
    EXPECT_TRUE(Matches(t.list, "list#main.wide"));
    EXPECT_TRUE(Matches(t.a, "side, item"));
    EXPECT_FALSE(Matches(t.a, "side, note"));

    /* Names without case, for the nodes that say so */
    t.list.setFoldsCase(true);
    EXPECT_TRUE(Matches(t.list, "LIST"));
    EXPECT_TRUE(Matches(t.list, "[DATA-KIND]"));
    EXPECT_FALSE(Matches(t.list, ".MENU"));
}

TEST(Style, Attributes)
{
    Tree t;

    EXPECT_TRUE(Matches(t.list, "[data-kind]"));
    EXPECT_FALSE(Matches(t.list, "[data-other]"));
    EXPECT_TRUE(Matches(t.list, "[data-kind=Top]"));
    EXPECT_TRUE(Matches(t.list, "[data-kind=\"Top\"]"));
    EXPECT_TRUE(Matches(t.list, "[ data-kind = 'Top' ]"));
    EXPECT_FALSE(Matches(t.list, "[data-kind=top]"));
    EXPECT_TRUE(Matches(t.list, "[data-kind=top i]"));
    EXPECT_TRUE(Matches(t.list, "[data-kind^=T]"));
    EXPECT_TRUE(Matches(t.list, "[data-kind$=op]"));
    EXPECT_TRUE(Matches(t.list, "[data-kind*=o]"));
    EXPECT_FALSE(Matches(t.list, "[data-kind*=\"\"]"));
    EXPECT_TRUE(Matches(t.b, "[lang|=en]"));
    EXPECT_FALSE(Matches(t.b, "[lang|=e]"));

    t.b.setAttribute("rel", "one  two\tthree");
    EXPECT_TRUE(Matches(t.b, "[rel~=two]"));
    EXPECT_TRUE(Matches(t.b, "[rel~=three]"));
    EXPECT_FALSE(Matches(t.b, "[rel~=tw]"));
    t.b.removeAttribute("rel");
    EXPECT_FALSE(Matches(t.b, "[rel]"));

    /* The values that have no case, for who folds case */
    Selector::SetInsensitiveAttributes({ "type" });
    t.a.setAttribute("type", "Text");
    EXPECT_FALSE(Matches(t.a, "[type=text]"));
    t.a.setFoldsCase(true);
    EXPECT_TRUE(Matches(t.a, "[type=text]"));
    EXPECT_FALSE(Matches(t.a, "[type=text s]"));
    Selector::SetInsensitiveAttributes({});
}

TEST(Style, Combinators)
{
    Tree t;

    EXPECT_TRUE(Matches(t.label, "root label"));
    EXPECT_TRUE(Matches(t.label, "list item label"));
    EXPECT_TRUE(Matches(t.label, "item > label"));
    EXPECT_FALSE(Matches(t.label, "list > label"));
    EXPECT_TRUE(Matches(t.label, "root > list > item > label"));
    EXPECT_TRUE(Matches(t.b, ".first + item"));
    EXPECT_FALSE(Matches(t.c, ".first + item"));
    EXPECT_TRUE(Matches(t.c, ".first ~ item"));
    EXPECT_TRUE(Matches(t.note, "item ~ note"));
    EXPECT_FALSE(Matches(t.a, "item ~ item"));
    /* What has to be tried again further up */
    EXPECT_TRUE(Matches(t.label, "root list > item label"));
    EXPECT_TRUE(Matches(t.label, ".first ~ .on > label"));
    EXPECT_TRUE(Matches(t.label, "list>item>label"));
}

TEST(Style, TreePseudoClasses)
{
    Tree t;

    EXPECT_TRUE(Matches(t.root, ":root"));
    EXPECT_FALSE(Matches(t.list, ":root"));
    EXPECT_TRUE(Matches(t.a, ":first-child"));
    EXPECT_FALSE(Matches(t.b, ":first-child"));
    EXPECT_TRUE(Matches(t.note, ":last-child"));
    EXPECT_TRUE(Matches(t.label, ":only-child"));
    EXPECT_FALSE(Matches(t.root, ":first-child"));
    EXPECT_TRUE(Matches(t.c, ":last-of-type"));
    EXPECT_TRUE(Matches(t.note, ":only-of-type"));
    EXPECT_TRUE(Matches(t.a, ":first-of-type"));

    EXPECT_TRUE(Matches(t.a, ":empty"));
    EXPECT_FALSE(Matches(t.b, ":empty"));
    t.a.setHasContent(true);
    EXPECT_FALSE(Matches(t.a, ":empty"));

    EXPECT_TRUE(Matches(t.a, ":nth-child(1)"));
    EXPECT_TRUE(Matches(t.b, ":nth-child(2)"));
    EXPECT_TRUE(Matches(t.b, ":nth-child(even)"));
    EXPECT_TRUE(Matches(t.c, ":nth-child(odd)"));
    EXPECT_TRUE(Matches(t.c, ":nth-child(2n+1)"));
    EXPECT_TRUE(Matches(t.c, ":nth-child( 2n + 1 )"));
    EXPECT_TRUE(Matches(t.b, ":nth-child(-n+2)"));
    EXPECT_FALSE(Matches(t.c, ":nth-child(-n+2)"));
    EXPECT_TRUE(Matches(t.note, ":nth-last-child(1)"));
    EXPECT_TRUE(Matches(t.c, ":nth-last-child(2)"));
    EXPECT_TRUE(Matches(t.c, ":nth-of-type(3)"));
    EXPECT_TRUE(Matches(t.note, ":nth-of-type(1)"));
    EXPECT_TRUE(Matches(t.a, ":nth-last-of-type(3)"));
    EXPECT_TRUE(Matches(t.c, ":nth-child(n)"));
    /* Among the ones that match */
    EXPECT_TRUE(Matches(t.c, ":nth-child(2 of :not(.first))"));
    EXPECT_FALSE(Matches(t.a, ":nth-child(1 of :not(.first))"));
}

TEST(Style, LogicalPseudoClasses)
{
    Tree t;

    EXPECT_TRUE(Matches(t.b, ":is(.first, .second)"));
    EXPECT_FALSE(Matches(t.c, ":is(.first, .second)"));
    EXPECT_TRUE(Matches(t.b, ":where(item).on"));
    EXPECT_TRUE(Matches(t.c, "item:not(.first, .second)"));
    EXPECT_FALSE(Matches(t.a, "item:not(.first)"));
    EXPECT_TRUE(Matches(t.label, ":is(list, side) label"));
    /* What isn't a selector is left out of :is(), not of :not() */
    EXPECT_TRUE(Matches(t.b, ":is(.second, [)"));
    EXPECT_FALSE(Parses(":not(.second, [)"));

    EXPECT_TRUE(Matches(t.list, ":has(label)"));
    EXPECT_TRUE(Matches(t.b, ":has(> label)"));
    EXPECT_FALSE(Matches(t.list, ":has(> label)"));
    EXPECT_TRUE(Matches(t.a, ":has(+ .on)"));
    EXPECT_TRUE(Matches(t.a, ":has(~ note)"));
    EXPECT_FALSE(Matches(t.c, ":has(~ item)"));
    EXPECT_TRUE(Matches(t.a, ":has(+ item > label)"));
    EXPECT_FALSE(Matches(t.side, ":has(*)"));

    Selector::Context context;

    context.scope = &t.list;
    EXPECT_TRUE(Matches(t.b, ":scope > item", context));
    EXPECT_FALSE(Matches(t.label, ":scope > label", context));
    EXPECT_TRUE(Matches(t.root, ":scope"));
}

TEST(Style, States)
{
    Tree t;
    int asked = 0;
    Selector::Context context;

    context.state = [&](const Node *node, Atom name, const std::string &argument) {
        asked++;

        return Text(name) == "lang" && argument == "en" && node->attribute(Intern("lang")) != nullptr;
    };

    /* Not known : it isn't */
    EXPECT_FALSE(Matches(t.a, ":hover"));
    t.a.setState("hover", true);
    EXPECT_TRUE(Matches(t.a, ":hover"));
    EXPECT_TRUE(Matches(t.a, "item:HOVER"));
    EXPECT_TRUE(Matches(t.b, ":hover + item"));
    t.a.setState("hover", false);
    EXPECT_FALSE(Matches(t.a, ":hover", context));
    /* What the node says isn't asked */
    EXPECT_EQ(asked, 0);
    t.a.clearState("hover");

    EXPECT_TRUE(Matches(t.b, ":lang(en)", context));
    EXPECT_FALSE(Matches(t.a, ":lang( en )", context));
    EXPECT_EQ(asked, 2);
}

TEST(Style, Specificity)
{
    EXPECT_EQ(SpecificityOf("*"), Selector::Specificity(0, 0, 0));
    EXPECT_EQ(SpecificityOf("item"), Selector::Specificity(0, 0, 1));
    EXPECT_EQ(SpecificityOf("list item.on"), Selector::Specificity(0, 1, 2));
    EXPECT_EQ(SpecificityOf("#main .menu [a] :hover item"), Selector::Specificity(1, 3, 1));
    EXPECT_EQ(SpecificityOf(":is(#main, item) .on"), Selector::Specificity(1, 1, 0));
    EXPECT_EQ(SpecificityOf(":where(#main, item) .on"), Selector::Specificity(0, 1, 0));
    EXPECT_EQ(SpecificityOf(":not(.a, .b.c)"), Selector::Specificity(0, 2, 0));
    EXPECT_EQ(SpecificityOf("item::before"), Selector::Specificity(0, 0, 2));
    EXPECT_EQ(SpecificityOf(":nth-child(2 of .a)"), Selector::Specificity(0, 2, 0));
    EXPECT_LT(Selector::Specificity(0, 9, 9), Selector::Specificity(1, 0, 0));

    /* The one of the selector that matches */
    Tree t;
    auto selector = Selector::Parse("#other, item.second, item");

    EXPECT_EQ(selector->match(&t.b), 1);
    EXPECT_EQ(selector->match(&t.a), 2);
    EXPECT_EQ(selector->match(&t.note), -1);
}

TEST(Style, Syntax)
{
    Tree t;

    for (const char *text : { "", " ", ",", "a,", ",a", "a >", "> a", "a + + b", "#", ".", "[", "[a", "[a=]",
                              "[a=b", "[a b]", ":", "::", "a::before b", "a:not()", ":nth-child()", ":nth-child(n n)",
                              ":nth-of-type(2 of a)", "a b)", "ns|a", "1a", "a..b", ":has()",
                              /* A comment separates nothing : two names in a row */
                              "a/**/b" }) {
        EXPECT_FALSE(Parses(text)) << "\"" << text << "\" isn't a selector";
    }

    for (const char *text : { "a", " a , b ", "a>b", "a /* c */ b", "a/**/.b", "*|a", "|a", "[*|a]", "a:is()", "::before",
                              "a::after", "a:before", ":nth-child(+3)", ":nth-child(-2n - 1)", "-a", "--a", "_a",
                              "\\31 a", "a\\.b" }) {
        EXPECT_TRUE(Parses(text)) << "\"" << text << "\" is a selector";
    }

    /* Escapes : a class that starts with a digit, a dot in a name */
    t.a.setClasses("1st a.b");
    EXPECT_TRUE(Matches(t.a, ".\\31 st"));
    EXPECT_TRUE(Matches(t.a, ".a\\.b"));
    EXPECT_FALSE(Matches(t.a, ".a.b"));

    /* A pseudo-element isn't a node : only when it's asked */
    auto before = Selector::Parse("item::before");

    EXPECT_EQ(before->match(&t.a), -1);
    EXPECT_EQ(before->match(&t.a, Selector::Context(), true), 0);
    EXPECT_EQ(Text(before->list()[0].pseudoElement), "before");

    std::string error;

    EXPECT_EQ(Selector::Parse("a >", &error), nullptr);
    EXPECT_FALSE(error.empty());
}

TEST(Style, Queries)
{
    Tree t;
    std::vector<const Node *> found;

    EXPECT_EQ(Selector::Parse("item")->first(&t.root), &t.a);
    EXPECT_EQ(Selector::Parse("label, note")->first(&t.root), &t.label);
    EXPECT_EQ(Selector::Parse("root")->first(&t.root), nullptr);
    EXPECT_EQ(Selector::Parse("list")->closest(&t.label), &t.list);
    EXPECT_EQ(Selector::Parse("label")->closest(&t.label), &t.label);
    EXPECT_EQ(Selector::Parse("side")->closest(&t.label), nullptr);

    Selector::Parse("item, side")->all(&t.root, found);
    ASSERT_EQ(found.size(), 4u);
    EXPECT_EQ(found[0], &t.a);
    EXPECT_EQ(found[3], &t.side);
}

#include <Style/RuleSet.h>

namespace {

/* The numbers of the rules a node matches, in the order of the cascade */
std::string Rules(const RuleSet &rules, const Node &node, const char *pseudo = "")
{
    std::vector<RuleSet::Match> found;
    std::string text;

    rules.match(&node, found, Selector::Context(), Intern(pseudo));

    for (const RuleSet::Match &match : found) {
        text += (text.empty() ? "" : " ") + std::to_string(match.rule);
    }

    return text;
}

} // namespace

TEST(Style, Rules)
{
    Tree t;
    RuleSet rules;

    EXPECT_EQ(rules.add(Selector::Parse("item")), 0u);
    EXPECT_EQ(rules.add(Selector::Parse(".on")), 1u);
    EXPECT_EQ(rules.add(Selector::Parse("#main")), 2u);
    EXPECT_EQ(rules.add(Selector::Parse("*")), 3u);
    EXPECT_EQ(rules.add(Selector::Parse("list > item.second, note")), 4u);
    EXPECT_EQ(rules.add(Selector::Parse("item")), 5u);
    EXPECT_EQ(rules.add(Selector::Parse("item:first-child")), 6u);
    EXPECT_EQ(rules.add(Selector::Parse("ITEM")), 7u);
    EXPECT_EQ(rules.size(), 8u);

    /* The lightest first; the one that came last among the ones that weigh the same */
    EXPECT_EQ(Rules(rules, t.c), "3 0 5");
    EXPECT_EQ(Rules(rules, t.a), "3 0 5 6");
    EXPECT_EQ(Rules(rules, t.b), "3 0 5 1 4");
    EXPECT_EQ(Rules(rules, t.list), "3 2");
    EXPECT_EQ(Rules(rules, t.note), "3 4");
    EXPECT_EQ(Rules(rules, t.side), "3");

    /* A name in another case is for the nodes that fold it */
    t.c.setFoldsCase(true);
    EXPECT_EQ(Rules(rules, t.c), "3 0 5 7");
}

TEST(Style, RulesLayersAndPseudoElements)
{
    Tree t;
    RuleSet rules;

    rules.add(Selector::Parse("#main"), 0);
    rules.add(Selector::Parse("list"), 2);
    rules.add(Selector::Parse(".menu"), 1);
    rules.add(Selector::Parse("list::before"), 0);
    /* The same rule by two of its selectors : once, as heavy as the heaviest */
    rules.add(Selector::Parse("list, .wide, #main"), 1);

    /* A layer over another whatever the rules weigh */
    EXPECT_EQ(Rules(rules, t.list), "0 2 4 1");
    EXPECT_EQ(Rules(rules, t.list, "before"), "3");
    EXPECT_EQ(Rules(rules, t.list, "after"), "");

    std::vector<RuleSet::Match> found;

    rules.match(&t.list, found);
    EXPECT_EQ(found[2].rule, 4u);
    EXPECT_EQ(found[2].specificity, Selector::Specificity(1, 0, 0));

    rules.clear();
    EXPECT_EQ(Rules(rules, t.list), "");
    EXPECT_EQ(rules.add(Selector::Parse("list")), 0u);
}

TEST(Style, RulesSignatures)
{
    Tree t;
    RuleSet rules;

    rules.add(Selector::Parse("item"));
    rules.add(Selector::Parse(".on, item.second"));
    rules.add(Selector::Parse("#main, list"));

    /* The same rules by the same selectors : the same number */
    uint32_t a = rules.signature(&t.a), c = rules.signature(&t.c), b = rules.signature(&t.b);

    EXPECT_NE(a, 0u);
    EXPECT_EQ(a, c);
    EXPECT_NE(a, b);
    EXPECT_EQ(rules.signature(&t.side), 0u);
    EXPECT_EQ(rules.signature(&t.a), a);

    const std::vector<RuleSet::Match> &found = rules.matched(b);

    ASSERT_EQ(found.size(), 2u);
    EXPECT_EQ(found[0].rule, 0u);
    EXPECT_EQ(found[1].rule, 1u);
    /* "item.second" is the heaviest of the two that match */
    EXPECT_EQ(found[1].selector, 1u);

    /* A rule by an id and a name at once : once, by the id */
    const std::vector<RuleSet::Match> &list = rules.matched(rules.signature(&t.list));

    ASSERT_EQ(list.size(), 1u);
    EXPECT_EQ(list[0].selector, 0u);

    EXPECT_TRUE(rules.matched(0).empty());
    EXPECT_TRUE(rules.matched(999).empty());

    /* What a node is when it's asked */
    t.c.setClasses("on");
    EXPECT_NE(rules.signature(&t.c), a);

    rules.clear();
    EXPECT_EQ(rules.signature(&t.a), 0u);
}

TEST(Style, TypesAndNamespaces)
{
    Node parent("list"), a("item"), b("item"), c("item");

    parent.insertBefore(&a, nullptr);
    parent.insertBefore(&b, nullptr);
    parent.insertBefore(&c, nullptr);

    EXPECT_FALSE(Matches(b, "item:first-of-type"));
    EXPECT_TRUE(Matches(b, "item:nth-of-type(2)"));

    /* The same name from somewhere else is another type, which a selector still matches by its name */
    b.setNamespace("http://www.w3.org/2000/svg");
    EXPECT_TRUE(Matches(b, "item"));
    EXPECT_TRUE(Matches(b, "item:first-of-type"));
    EXPECT_TRUE(Matches(b, "item:only-of-type"));
    EXPECT_TRUE(Matches(c, "item:nth-of-type(2)"));
    EXPECT_TRUE(Matches(c, "item:nth-last-of-type(1)"));
    EXPECT_TRUE(Matches(c, "item:nth-child(3)"));
}

TEST(Style, NthWithNumbersTooBig)
{
    Tree t;

    EXPECT_FALSE(Matches(t.a, ":nth-child(2n+99999999999999999999)"));
    EXPECT_FALSE(Matches(t.a, ":nth-child(99999999999999999999)"));
    EXPECT_TRUE(Matches(t.a, ":nth-child(-99999999999999999999n+1)"));
    EXPECT_TRUE(Matches(t.a, ":nth-child(99999999999999999999n+1)"));
    EXPECT_FALSE(Matches(t.b, ":nth-child(99999999999999999999n+1)"));
    EXPECT_TRUE(Matches(t.b, ":nth-child(n-99999999999999999999)"));
}
