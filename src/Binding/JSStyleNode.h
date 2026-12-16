/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsstylenode_h__
#define binding_jsstylenode_h__

#include "Binding/ClassMapper.h"
#include "Style/Node.h"
#include "Style/RuleSet.h"
#include "Style/Selector.h"

#include <unordered_map>

namespace Nidium {
namespace Binding {

/*
    StyleNode : a node of the tree selectors are matched against (Style/Node.h), for JS. What
    it stands for is the business of who makes it : the DOM of nidium is one user of it, an
    application without it can be another.

    A node keeps what it's in and what it has alive (each traces the others) : a tree lasts as
    long as one of its nodes is referred to.
*/
class JSStyleNode : public ClassMapper<JSStyleNode>
{
public:
    explicit JSStyleNode(std::string_view name) : m_Node(name)
    {
        m_Node.m_UserData = this;
    }

    static JSStyleNode *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static void RegisterObject(v8::Isolate *cx);
    static JSFunctionSpec *ListMethods();
    static JSFunctionSpec *ListStaticMethods();
    static JSPropertySpec *ListProperties();

    void jsTrace(JSTracer *trc) override;

    /* The JS object of a node, or null */
    static v8::Local<v8::Object> ObjectOf(const Style::Node *node);

    Style::Node m_Node;
    /* What the node stands for, for who made it */
    JSHeap<v8::Value> m_Data;
    /*
        Its JS object, for the nodes of its tree to trace : m_Instance is weak
        and can't be. Traced by the node itself too, a reference nothing
        traces is dropped by the engine.
    */
    JSHeap<v8::Object> m_Self;

protected:
    NIDIUM_DECL_JSCALL(setAttribute);
    NIDIUM_DECL_JSCALL(getAttribute);
    NIDIUM_DECL_JSCALL(removeAttribute);
    NIDIUM_DECL_JSCALL(setState);
    NIDIUM_DECL_JSCALL(getState);
    NIDIUM_DECL_JSCALL(appendChild);
    NIDIUM_DECL_JSCALL(insertBefore);
    NIDIUM_DECL_JSCALL(remove);
    NIDIUM_DECL_JSCALL(matches);
    NIDIUM_DECL_JSCALL(closest);
    NIDIUM_DECL_JSCALL(querySelector);
    NIDIUM_DECL_JSCALL(querySelectorAll);
    NIDIUM_DECL_JSCALL_STATIC(specificity);
    NIDIUM_DECL_JSCALL_STATIC(setInsensitiveAttributes);

    NIDIUM_DECL_JSGETTERSETTER(name);
    NIDIUM_DECL_JSGETTERSETTER(id);
    NIDIUM_DECL_JSGETTERSETTER(className);
    NIDIUM_DECL_JSGETTERSETTER(namespace);
    NIDIUM_DECL_JSGETTERSETTER(data);
    NIDIUM_DECL_JSGETTERSETTER(foldsCase);
    NIDIUM_DECL_JSGETTERSETTER(hasContent);
    NIDIUM_DECL_JSGETTER(parent);
    NIDIUM_DECL_JSGETTER(firstChild);
    NIDIUM_DECL_JSGETTER(lastChild);
    NIDIUM_DECL_JSGETTER(previousSibling);
    NIDIUM_DECL_JSGETTER(nextSibling);

private:
    static void SetNode(JSRval vp, const Style::Node *node);
};

/*
    StyleRules : rules, which are selectors known by the number they were added as, and the ones
    that apply to a StyleNode in the order of the cascade (Style/RuleSet.h). What a rule
    declares is kept by who adds it.
*/
class JSStyleRules : public ClassMapper<JSStyleRules>
{
public:
    static JSStyleRules *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static void RegisterObject(v8::Isolate *cx);
    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    void jsTrace(JSTracer *trc) override;

    Style::RuleSet m_Rules;

protected:
    NIDIUM_DECL_JSCALL(add);
    NIDIUM_DECL_JSCALL(match);
    NIDIUM_DECL_JSCALL(signature);
    NIDIUM_DECL_JSCALL(matched);
    NIDIUM_DECL_JSCALL(defineState);
    NIDIUM_DECL_JSCALL(clear);
    NIDIUM_DECL_JSGETTER(length);

private:
    /* What a selector asks of a node that doesn't say : the functions of defineState(), called by |context| */
    bool prepare(v8::Isolate *cx, JSCallArgs &args, JSStyleNode **node, Style::Atom *pseudo,
                 Style::Selector::Context *context);

    std::unordered_map<Style::Atom, JSHeap<v8::Object>> m_States;
    /* A function of defineState() threw : the call fails with its exception */
    bool m_Failed = false;
};

} // namespace Binding
} // namespace Nidium

#endif
