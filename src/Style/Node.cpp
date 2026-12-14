/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Style/Node.h"

#include <deque>
#include <mutex>
#include <unordered_map>

namespace Nidium {
namespace Style {

// {{{ Atoms
namespace {

struct Atoms
{
    std::mutex lock;
    /* The strings never move : the map refers to them */
    std::deque<std::string> texts;
    std::unordered_map<std::string_view, Atom> ids;

    Atoms()
    {
        texts.emplace_back();
    }
};

Atoms &GetAtoms()
{
    /* Never destroyed : nodes can outlive what would */
    static Atoms *atoms = new Atoms();

    return *atoms;
}

} // namespace

Atom Intern(std::string_view text)
{
    if (text.empty()) {
        return 0;
    }

    Atoms &atoms = GetAtoms();
    std::lock_guard<std::mutex> guard(atoms.lock);
    auto found = atoms.ids.find(text);

    if (found != atoms.ids.end()) {
        return found->second;
    }

    atoms.texts.emplace_back(text);

    Atom atom = static_cast<Atom>(atoms.texts.size() - 1);

    atoms.ids.emplace(std::string_view(atoms.texts.back()), atom);

    return atom;
}

const std::string &Text(Atom atom)
{
    Atoms &atoms = GetAtoms();
    std::lock_guard<std::mutex> guard(atoms.lock);

    return atoms.texts[atom < atoms.texts.size() ? atom : 0];
}

Atom InternLower(std::string_view text)
{
    std::string lower(text);

    for (char &c : lower) {
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
    }

    return Intern(lower);
}
// }}}

Node::Node(std::string_view name) : m_Name(Intern(name))
{
}

Node::~Node()
{
    this->remove();

    while (m_First) {
        m_First->remove();
    }
}

void Node::setName(std::string_view name)
{
    m_Name = Intern(name);
}

void Node::setId(std::string_view id)
{
    m_Id = Intern(id);
}

void Node::setClasses(std::string_view classes)
{
    m_Classes.clear();

    size_t at = 0;

    while (at < classes.size()) {
        while (at < classes.size() && (classes[at] == ' ' || classes[at] == '\t' || classes[at] == '\n'
                                       || classes[at] == '\r' || classes[at] == '\f')) {
            at++;
        }

        size_t start = at;

        while (at < classes.size() && !(classes[at] == ' ' || classes[at] == '\t' || classes[at] == '\n'
                                        || classes[at] == '\r' || classes[at] == '\f')) {
            at++;
        }

        if (at > start) {
            m_Classes.push_back(Intern(classes.substr(start, at - start)));
        }
    }
}

bool Node::hasClass(Atom name) const
{
    for (Atom atom : m_Classes) {
        if (atom == name) {
            return true;
        }
    }

    return false;
}

void Node::setAttribute(std::string_view name, std::string_view value)
{
    Atom atom = Intern(name);

    for (auto &attribute : m_Attributes) {
        if (attribute.first == atom) {
            attribute.second.assign(value);
            return;
        }
    }

    m_Attributes.emplace_back(atom, std::string(value));
}

void Node::removeAttribute(std::string_view name)
{
    Atom atom = Intern(name);

    for (size_t i = 0; i < m_Attributes.size(); i++) {
        if (m_Attributes[i].first == atom) {
            m_Attributes.erase(m_Attributes.begin() + i);
            return;
        }
    }
}

const std::string *Node::attribute(Atom name) const
{
    for (const auto &attribute : m_Attributes) {
        if (attribute.first == name) {
            return &attribute.second;
        }
    }

    return nullptr;
}

void Node::setState(std::string_view name, bool on)
{
    Atom atom = Intern(name);

    for (auto &state : m_States) {
        if (state.first == atom) {
            state.second = on;
            return;
        }
    }

    m_States.emplace_back(atom, on);
}

void Node::clearState(std::string_view name)
{
    Atom atom = Intern(name);

    for (size_t i = 0; i < m_States.size(); i++) {
        if (m_States[i].first == atom) {
            m_States.erase(m_States.begin() + i);
            return;
        }
    }
}

int Node::state(Atom name) const
{
    for (const auto &state : m_States) {
        if (state.first == name) {
            return state.second ? 1 : 0;
        }
    }

    return -1;
}

void Node::insertBefore(Node *child, Node *before)
{
    if (!child || child == this || child == before) {
        return;
    }

    /* Not in itself */
    for (Node *up = this; up; up = up->m_Parent) {
        if (up == child) {
            return;
        }
    }

    if (before && before->m_Parent != this) {
        before = nullptr;
    }

    child->remove();
    child->m_Parent = this;
    child->m_Next   = before;

    if (before) {
        child->m_Previous = before->m_Previous;
        before->m_Previous = child;
    } else {
        child->m_Previous = m_Last;
        m_Last            = child;
    }

    if (child->m_Previous) {
        child->m_Previous->m_Next = child;
    } else {
        m_First = child;
    }
}

void Node::remove()
{
    if (!m_Parent) {
        return;
    }

    if (m_Previous) {
        m_Previous->m_Next = m_Next;
    } else {
        m_Parent->m_First = m_Next;
    }

    if (m_Next) {
        m_Next->m_Previous = m_Previous;
    } else {
        m_Parent->m_Last = m_Previous;
    }

    m_Parent   = nullptr;
    m_Previous = nullptr;
    m_Next     = nullptr;
}

const Node *Node::following(const Node *root) const
{
    if (m_First) {
        return m_First;
    }

    return this->followingSkip(root);
}

const Node *Node::followingSkip(const Node *root) const
{
    for (const Node *at = this; at && at != root; at = at->m_Parent) {
        if (at->m_Next) {
            return at->m_Next;
        }
    }

    return nullptr;
}

} // namespace Style
} // namespace Nidium
