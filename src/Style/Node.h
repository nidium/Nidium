/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef style_node_h__
#define style_node_h__

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/*
    What selectors are matched against : a tree of nodes that have a name, an id, classes,
    attributes and states. Nothing here knows what a node stands for (an element of a document,
    a canvas, a row of a list) : who makes the tree says what each node is and keeps it up to
    date. Nothing of nidium is needed either, nor JS : it's C++ and the standard library.

    Names are atoms (a number for each string that was seen) : comparing two is comparing two
    numbers.
*/
namespace Nidium {
namespace Style {

typedef uint32_t Atom;

/* The atom of a string (0 for the empty one), and the string of an atom */
Atom Intern(std::string_view text);
const std::string &Text(Atom atom);
/* The atom of a string in ASCII lowercase */
Atom InternLower(std::string_view text);

class Node
{
public:
    explicit Node(std::string_view name = "");
    /* Out of the tree first; its children are let go, not deleted (they aren't owned) */
    ~Node();

    Node(const Node &) = delete;
    Node &operator=(const Node &) = delete;

    // {{{ What it is
    void setName(std::string_view name);
    Atom name() const { return m_Name; }

    void setId(std::string_view id);
    Atom id() const { return m_Id; }

    /* Separated by spaces, as the class attribute of HTML */
    void setClasses(std::string_view classes);
    const std::vector<Atom> &classes() const { return m_Classes; }
    bool hasClass(Atom name) const;

    void setAttribute(std::string_view name, std::string_view value);
    void removeAttribute(std::string_view name);
    /* Its value, or nullptr when it doesn't have it */
    const std::string *attribute(Atom name) const;

    /*
        A state is what a pseudo-class that isn't about the tree asks (":hover", ":checked",
        ":disabled"...) : true or false once it was set, not known otherwise (clearState()),
        and then asked to who matches (Selector::Context::state).
    */
    void setState(std::string_view name, bool on);
    void clearState(std::string_view name);
    /* 1, 0, or -1 when it wasn't set */
    int state(Atom name) const;

    /*
        Names without case : the selectors compare their names in lowercase with the ones of
        this node (what an element of HTML is, whose names are in lowercase).
    */
    void setFoldsCase(bool folds) { m_FoldsCase = folds; }
    bool foldsCase() const { return m_FoldsCase; }

    /*
        Where its name is from : two nodes with the same name in different namespaces aren't of
        the same type (":first-of-type"). A selector matches a name whatever its namespace.
    */
    void setNamespace(std::string_view name) { m_Namespace = Intern(name); }
    Atom nameSpace() const { return m_Namespace; }
    bool sameType(const Node *other) const { return m_Name == other->m_Name && m_Namespace == other->m_Namespace; }

    /* Something that isn't a node is in it (text) : it isn't ":empty" */
    void setHasContent(bool has) { m_HasContent = has; }
    bool hasContent() const { return m_HasContent; }
    // }}}

    // {{{ Where it is
    Node *parent() const { return m_Parent; }
    Node *first() const { return m_First; }
    Node *last() const { return m_Last; }
    Node *previous() const { return m_Previous; }
    Node *next() const { return m_Next; }

    /* |child| leaves where it was, and comes before |before| (at the end without) */
    void insertBefore(Node *child, Node *before = nullptr);
    void remove();

    /* The node after this one in the order of the tree, without leaving |root| : nullptr at the end */
    const Node *following(const Node *root) const;
    /* The same without what this node has */
    const Node *followingSkip(const Node *root) const;
    // }}}

    /* For who made it */
    void *m_UserData = nullptr;

private:
    Atom m_Name      = 0;
    Atom m_Namespace = 0;
    Atom m_Id   = 0;
    std::vector<Atom> m_Classes;
    std::vector<std::pair<Atom, std::string>> m_Attributes;
    std::vector<std::pair<Atom, bool>> m_States;
    bool m_FoldsCase  = false;
    bool m_HasContent = false;

    Node *m_Parent   = nullptr;
    Node *m_First    = nullptr;
    Node *m_Last     = nullptr;
    Node *m_Previous = nullptr;
    Node *m_Next     = nullptr;
};

} // namespace Style
} // namespace Nidium

#endif
