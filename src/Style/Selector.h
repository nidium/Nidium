/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef style_selector_h__
#define style_selector_h__

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Style/Node.h"

/*
    Selectors (https://drafts.csswg.org/selectors-4), parsed once and matched against the nodes
    of Style/Node.h : "a > b.c:not([d]):nth-child(2n+1)". What is about the tree (the
    combinators, ":first-child", ":nth-child()", ":empty", ":root", ":is()", ":not()", ":has()")
    is answered here; any other pseudo-class is a state of the node, by its name (":hover" is
    the state "hover"), asked to Context::state when the node doesn't say.
*/
namespace Nidium {
namespace Style {

enum class Combinator : uint8_t
{
    kNone,
    kDescendant,
    kChild,
    kNext,
    kSubsequent
};

class Selector;

struct Simple
{
    enum Kind : uint8_t
    {
        kType,
        kUniversal,
        kId,
        kClass,
        kAttribute,
        kPseudo
    };

    enum Pseudo : uint8_t
    {
        kState,
        kRoot,
        kEmpty,
        kFirstChild,
        kLastChild,
        kOnlyChild,
        kFirstOfType,
        kLastOfType,
        kOnlyOfType,
        kNthChild,
        kNthLastChild,
        kNthOfType,
        kNthLastOfType,
        kIs,
        kWhere,
        kNot,
        kHas,
        kScope
    };

    Kind kind = kUniversal;
    /* The name of the type, the id, the class, the attribute, the state; and in lowercase */
    Atom name  = 0;
    Atom lower = 0;

    /* An attribute : 0 when it only has to be there, or = ~ | ^ $ *; 'i', 's' or 0 */
    char op   = 0;
    char flag = 0;
    std::string value;

    Pseudo pseudo = kState;
    /* an+b */
    int a = 0;
    int b = 0;
    /* What ":is()", ":not()", ":has()" have, and "of S" of ":nth-child()" */
    std::shared_ptr<const Selector> list;
    /* What a state that is a function has : ":lang(fr)" */
    std::string argument;
};

struct Compound
{
    std::vector<Simple> simples;
    /* What links it to the compound before it */
    Combinator combinator = Combinator::kNone;
};

struct Complex
{
    std::vector<Compound> compounds;
    uint32_t specificity = 0;
    /* "before" of "a::before" : 0 without */
    Atom pseudoElement = 0;
};

/* What a match is told (Selector::Context) */
struct MatchContext
{
    /* What ":scope" is : the root of the tree without */
    const Node *scope = nullptr;
    /* Asked for a state the node doesn't say : |argument| is what a function has */
    std::function<bool(const Node *node, Atom name, const std::string &argument)> state;
};

class Selector
{
public:
    typedef MatchContext Context;

    /*
        A list of selectors ("a, b > c"), or nullptr with why in |error|. |relative| : each can
        start with a combinator, as in ":has()".
    */
    static std::shared_ptr<const Selector> Parse(std::string_view text, std::string *error = nullptr,
                                                 bool relative = false);

    const std::vector<Complex> &list() const
    {
        return m_List;
    }

    /* The first selector of the list that |node| matches, -1 when it matches none */
    int match(const Node *node, const Context &context = Context(), bool pseudoElements = false) const;

    bool matches(const Node *node, const Context &context = Context()) const
    {
        return this->match(node, context) >= 0;
    }

    /* Whether |node| matches the selector |index| of the list, its pseudo-element left aside */
    bool matchesAt(size_t index, const Node *node, const Context &context = Context()) const;

    /* |node| or the closest of its parents that matches */
    const Node *closest(const Node *node, const Context &context = Context()) const;
    /* What |root| has that matches, in the order of the tree : the first one, or all of them */
    const Node *first(const Node *root, const Context &context = Context()) const;
    void all(const Node *root, std::vector<const Node *> &found, const Context &context = Context()) const;

    /* (ids, classes and the like, names) as one number that compares as the three do */
    static uint32_t Specificity(uint32_t a, uint32_t b, uint32_t c);

    /*
        The names of the attributes whose values are compared without case in a node that folds
        case, when the selector doesn't say (HTML has a list of them).
    */
    static void SetInsensitiveAttributes(const std::vector<std::string> &names);

private:
    friend class SelectorParser;

    std::vector<Complex> m_List;
};

} // namespace Style
} // namespace Nidium

#endif
