/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef style_ruleset_h__
#define style_ruleset_h__

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "Style/Node.h"
#include "Style/Selector.h"

/*
    Rules : selectors, each with the number it was added as, and the ones that apply to a node
    in the order of the cascade. What a rule declares isn't here : who adds the rules knows what
    each number stands for.

    A rule is found from what the last compound of its selectors asks (an id, a class, a name) :
    a node is only tried against the rules that could be for it.
*/
namespace Nidium {
namespace Style {

class RuleSet
{
public:
    struct Match
    {
        /* The number add() gave */
        uint32_t rule;
        /* Which selector of its list matched : the heaviest, the first of them */
        uint32_t selector;
        uint32_t layer;
        uint32_t specificity;
    };

    /*
        Adds a rule and returns its number : 0, then 1... The rules of a higher |layer| win over
        the others whatever they weigh (what CSS has of origins, layers and importance is for
        the caller to make a number of); in a layer the heaviest selector wins, then the rule
        that was added last.
    */
    uint32_t add(std::shared_ptr<const Selector> selector, uint32_t layer = 0);

    void clear();

    size_t size() const
    {
        return m_Rules.size();
    }

    /*
        The rules |node| matches, the one that wins last : each one once, with the specificity
        of the heaviest of its selectors that matched. With |pseudoElement| ("before"), the
        ones that are for this pseudo-element of the node, and only them.
    */
    void match(const Node *node, std::vector<Match> &found, const Selector::Context &context = Selector::Context(),
               Atom pseudoElement = 0) const;

    /*
        A number for what |node| matches : two nodes that match the same rules, by the same
        selectors, get the same one, and 0 is for nothing. What is worked out of the rules of
        a node (its style) can then be kept by this number, and made once for all the nodes
        that have it. matched() gives the rules of a number, as match() does.

        The numbers last until clear().
    */
    uint32_t signature(const Node *node, const Selector::Context &context = Selector::Context(),
                       Atom pseudoElement = 0);
    const std::vector<Match> &matched(uint32_t signature) const;

private:
    struct Rule
    {
        std::shared_ptr<const Selector> selector;
        uint32_t layer;
    };

    /* One selector of the list of a rule */
    struct Entry
    {
        uint32_t rule;
        uint32_t index;
    };

    /* |start| : where what this node matched starts in |found| */
    void tryAll(const std::vector<Entry> &entries, const Node *node, const Selector::Context &context,
                Atom pseudoElement, std::vector<Match> &found, size_t start) const;

    std::vector<Rule> m_Rules;
    std::unordered_map<Atom, std::vector<Entry>> m_ById;
    std::unordered_map<Atom, std::vector<Entry>> m_ByClass;
    std::unordered_map<Atom, std::vector<Entry>> m_ByName;
    /* The ones that say nothing of what they are for : tried for every node */
    std::vector<Entry> m_Others;

    /* What a signature stands for, and the signature of a list of (rule, selector) */
    std::vector<std::vector<Match>> m_Signatures;
    std::unordered_map<std::string, uint32_t> m_SignatureOf;
    std::vector<Match> m_Scratch;
    std::string m_ScratchKey;
};

} // namespace Style
} // namespace Nidium

#endif
