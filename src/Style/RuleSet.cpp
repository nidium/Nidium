/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Style/RuleSet.h"

#include <algorithm>

namespace Nidium {
namespace Style {

uint32_t RuleSet::add(std::shared_ptr<const Selector> selector, uint32_t layer)
{
    uint32_t rule = static_cast<uint32_t>(m_Rules.size());

    if (selector) {
        const std::vector<Complex> &list = selector->list();

        for (uint32_t index = 0; index < list.size(); index++) {
            if (list[index].compounds.empty()) {
                continue;
            }

            /* What the node itself has to be : an id first, a class otherwise, then a name */
            const Compound &last = list[index].compounds.back();
            const Simple *id = nullptr, *cls = nullptr, *type = nullptr;

            for (const Simple &simple : last.simples) {
                if (simple.kind == Simple::kId && !id) {
                    id = &simple;
                } else if (simple.kind == Simple::kClass && !cls) {
                    cls = &simple;
                } else if (simple.kind == Simple::kType && !type) {
                    type = &simple;
                }
            }

            Entry entry{ rule, index };

            if (id) {
                m_ById[id->name].push_back(entry);
            } else if (cls) {
                m_ByClass[cls->name].push_back(entry);
            } else if (type) {
                /* As it's written, and in lowercase for the nodes that fold case */
                m_ByName[type->name].push_back(entry);

                if (type->lower != type->name) {
                    m_ByName[type->lower].push_back(entry);
                }
            } else {
                m_Others.push_back(entry);
            }
        }
    }

    m_Rules.push_back(Rule{ std::move(selector), layer });

    return rule;
}

void RuleSet::clear()
{
    m_Rules.clear();
    m_ById.clear();
    m_ByClass.clear();
    m_ByName.clear();
    m_Others.clear();
    m_Signatures.clear();
    m_SignatureOf.clear();
}

uint32_t RuleSet::signature(const Node *node, const Selector::Context &context, Atom pseudoElement)
{
    m_Scratch.clear();
    this->match(node, m_Scratch, context, pseudoElement);

    if (m_Scratch.empty()) {
        return 0;
    }

    m_ScratchKey.clear();

    for (const Match &match : m_Scratch) {
        uint32_t pair[2] = { match.rule, match.selector };

        m_ScratchKey.append(reinterpret_cast<const char *>(pair), sizeof(pair));
    }

    auto known = m_SignatureOf.find(m_ScratchKey);

    if (known != m_SignatureOf.end()) {
        return known->second;
    }

    m_Signatures.push_back(m_Scratch);

    uint32_t signature = static_cast<uint32_t>(m_Signatures.size());

    m_SignatureOf.emplace(m_ScratchKey, signature);

    return signature;
}

const std::vector<RuleSet::Match> &RuleSet::matched(uint32_t signature) const
{
    static const std::vector<Match> nothing;

    return signature == 0 || signature > m_Signatures.size() ? nothing : m_Signatures[signature - 1];
}

void RuleSet::tryAll(const std::vector<Entry> &entries, const Node *node, const Selector::Context &context,
                     Atom pseudoElement, std::vector<Match> &found, size_t start) const
{
    for (const Entry &entry : entries) {
        const Rule &rule       = m_Rules[entry.rule];
        const Complex &complex = rule.selector->list()[entry.index];

        if (complex.pseudoElement != pseudoElement || !rule.selector->matchesAt(entry.index, node, context)) {
            continue;
        }

        /* A rule counts once, for the heaviest of its selectors that match */
        bool known = false;

        for (size_t i = start; i < found.size(); i++) {
            Match &match = found[i];

            if (match.rule == entry.rule) {
                if (complex.specificity > match.specificity
                    || (complex.specificity == match.specificity && entry.index < match.selector)) {
                    match.specificity = complex.specificity;
                    match.selector    = entry.index;
                }

                known = true;
                break;
            }
        }

        if (!known) {
            found.push_back(Match{ entry.rule, entry.index, rule.layer, complex.specificity });
        }
    }
}

void RuleSet::match(const Node *node, std::vector<Match> &found, const Selector::Context &context,
                    Atom pseudoElement) const
{
    if (!node) {
        return;
    }

    size_t start = found.size();

    if (node->id()) {
        auto entries = m_ById.find(node->id());

        if (entries != m_ById.end()) {
            this->tryAll(entries->second, node, context, pseudoElement, found, start);
        }
    }

    for (Atom name : node->classes()) {
        auto entries = m_ByClass.find(name);

        if (entries != m_ByClass.end()) {
            this->tryAll(entries->second, node, context, pseudoElement, found, start);
        }
    }

    if (node->name()) {
        auto entries = m_ByName.find(node->name());

        if (entries != m_ByName.end()) {
            this->tryAll(entries->second, node, context, pseudoElement, found, start);
        }
    }

    this->tryAll(m_Others, node, context, pseudoElement, found, start);

    std::sort(found.begin() + start, found.end(), [](const Match &a, const Match &b) {
        if (a.layer != b.layer) {
            return a.layer < b.layer;
        }

        if (a.specificity != b.specificity) {
            return a.specificity < b.specificity;
        }

        return a.rule < b.rule;
    });
}

} // namespace Style
} // namespace Nidium
