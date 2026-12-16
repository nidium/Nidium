/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSStyleNode.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>


#include "Binding/JSGlobal.h"
#include "Binding/JSUtils.h"
#include "Style/Selector.h"

using Nidium::Style::Node;
using Nidium::Style::Selector;

namespace Nidium {
namespace Binding {

namespace {

/* A string of JS as UTF-8, or false with an exception */
bool ToText(v8::Isolate *cx, v8::Local<v8::Value> value, std::string *out)
{
    v8::Local<v8::String> string = JSUtils::ToString(cx, value);

    if (string.IsEmpty()) {
        return false;
    }

    JSAutoByteString bytes(cx, string);

    if (!bytes.ptr()) {
        return false;
    }

    out->assign(bytes.ptr(), bytes.length());

    return true;
}

/*
    The selector of a text : parsed once, the applications ask the same ones again and again.
    Null with a SyntaxError when it isn't one.
*/
std::shared_ptr<const Selector> SelectorOf(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    static std::unordered_map<std::string, std::shared_ptr<const Selector>> *cache
        = new std::unordered_map<std::string, std::shared_ptr<const Selector>>();
    std::string text, error;

    if (!ToText(cx, value, &text)) {
        return nullptr;
    }

    auto found = cache->find(text);

    if (found != cache->end()) {
        return found->second;
    }

    std::shared_ptr<const Selector> selector = Selector::Parse(text, &error);

    if (!selector) {
        std::string message = "\"" + text + "\" is not a selector: " + error;

        JSGlobal::ThrowDOMException(cx, "SyntaxError", message.c_str());
        return nullptr;
    }

    /* Not for ever : selectors that are made up as it goes would stay */
    if (cache->size() >= 2048) {
        cache->clear();
    }

    cache->emplace(std::move(text), selector);

    return selector;
}

} // namespace

v8::Local<v8::Object> JSStyleNode::ObjectOf(const Node *node)
{
    JSStyleNode *native = node ? static_cast<JSStyleNode *>(node->m_UserData) : nullptr;

    return native ? native->getJSObject() : v8::Local<v8::Object>();
}

void JSStyleNode::SetNode(JSRval vp, const Node *node)
{
    vp.setObjectOrNull(ObjectOf(node));
}

void JSStyleNode::jsTrace(JSTracer *trc)
{
    auto trace = [trc](Node *node) {
        JSStyleNode *native = node ? static_cast<JSStyleNode *>(node->m_UserData) : nullptr;

        if (native) {
            native->m_Self.trace(trc);
        }
    };

    m_Data.trace(trc);
    m_Self.trace(trc);

    /* What it's in, and what it has : the tree is one thing for the GC */
    trace(m_Node.parent());

    for (Node *child = m_Node.first(); child; child = child->next()) {
        trace(child);
    }
}

JSStyleNode *JSStyleNode::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    /* (name, id, className, foldsCase, data) : what most nodes are given, at once */
    std::string name, id, classes;

    if (!args.get(0)->IsUndefined() && !ToText(cx, args[0], &name)) {
        return nullptr;
    }

    if (!args.get(1)->IsNullOrUndefined() && !ToText(cx, args[1], &id)) {
        return nullptr;
    }

    if (!args.get(2)->IsNullOrUndefined() && !ToText(cx, args[2], &classes)) {
        return nullptr;
    }

    JSStyleNode *node = new JSStyleNode(name);

    if (!id.empty()) {
        node->m_Node.setId(id);
    }

    if (!classes.empty()) {
        node->m_Node.setClasses(classes);
    }

    if (JSUtils::ToBoolean(cx, args.get(3))) {
        node->m_Node.setFoldsCase(true);
    }

    node->m_Data.set(cx, args.get(4));
    node->m_Self.set(cx, obj);

    return node;
}

// {{{ What it is
bool JSStyleNode::JSGetter_name(v8::Isolate *cx, JSRval vp)
{
    const std::string &text = Style::Text(m_Node.name());

    vp.setString(JSUtils::NewString(cx, text.c_str(), text.length()));

    return true;
}

bool JSStyleNode::JSSetter_name(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    std::string text;

    if (!ToText(cx, vp, &text)) {
        return false;
    }

    m_Node.setName(text);

    return true;
}

bool JSStyleNode::JSGetter_id(v8::Isolate *cx, JSRval vp)
{
    const std::string &text = Style::Text(m_Node.id());

    vp.setString(JSUtils::NewString(cx, text.c_str(), text.length()));

    return true;
}

bool JSStyleNode::JSSetter_id(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    std::string text;

    if (!ToText(cx, vp, &text)) {
        return false;
    }

    m_Node.setId(text);

    return true;
}

bool JSStyleNode::JSGetter_className(v8::Isolate *cx, JSRval vp)
{
    std::string text;

    for (Style::Atom atom : m_Node.classes()) {
        if (!text.empty()) {
            text.push_back(' ');
        }

        text += Style::Text(atom);
    }

    vp.setString(JSUtils::NewString(cx, text.c_str(), text.length()));

    return true;
}

bool JSStyleNode::JSSetter_className(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    std::string text;

    if (!ToText(cx, vp, &text)) {
        return false;
    }

    m_Node.setClasses(text);

    return true;
}

bool JSStyleNode::JSGetter_namespace(v8::Isolate *cx, JSRval vp)
{
    const std::string &text = Style::Text(m_Node.nameSpace());

    vp.setString(JSUtils::NewString(cx, text.c_str(), text.length()));

    return true;
}

bool JSStyleNode::JSSetter_namespace(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    std::string text;

    if (!vp->IsNullOrUndefined() && !ToText(cx, vp, &text)) {
        return false;
    }

    m_Node.setNamespace(text);

    return true;
}

bool JSStyleNode::JSGetter_data(v8::Isolate *cx, JSRval vp)
{
    vp.set(m_Data.get(cx));

    return true;
}

bool JSStyleNode::JSSetter_data(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Data.set(cx, vp);

    return true;
}

bool JSStyleNode::JSGetter_foldsCase(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Node.foldsCase());

    return true;
}

bool JSStyleNode::JSSetter_foldsCase(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Node.setFoldsCase(JSUtils::ToBoolean(cx, vp));

    return true;
}

bool JSStyleNode::JSGetter_hasContent(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(m_Node.hasContent());

    return true;
}

bool JSStyleNode::JSSetter_hasContent(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Node.setHasContent(JSUtils::ToBoolean(cx, vp));

    return true;
}

bool JSStyleNode::JS_setAttribute(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name, value;

    if (!ToText(cx, args[0], &name) || !ToText(cx, args[1], &value)) {
        return false;
    }

    m_Node.setAttribute(name, value);

    return true;
}

bool JSStyleNode::JS_getAttribute(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    const std::string *value = m_Node.attribute(Style::Intern(name));

    if (value) {
        args.rval().setString(JSUtils::NewString(cx, value->c_str(), value->length()));
    } else {
        args.rval().setNull();
    }

    return true;
}

bool JSStyleNode::JS_removeAttribute(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    m_Node.removeAttribute(name);

    return true;
}

/* setState("hover", true or false), or null : not known anymore */
bool JSStyleNode::JS_setState(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    if (args.get(1)->IsNullOrUndefined()) {
        m_Node.clearState(name);
    } else {
        m_Node.setState(name, JSUtils::ToBoolean(cx, args[1]));
    }

    return true;
}

bool JSStyleNode::JS_getState(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    int state = m_Node.state(Style::Intern(name));

    if (state < 0) {
        args.rval().setNull();
    } else {
        args.rval().setBoolean(state == 1);
    }

    return true;
}
// }}}

// {{{ Where it is
bool JSStyleNode::JSGetter_parent(v8::Isolate *cx, JSRval vp)
{
    SetNode(vp, m_Node.parent());

    return true;
}

bool JSStyleNode::JSGetter_firstChild(v8::Isolate *cx, JSRval vp)
{
    SetNode(vp, m_Node.first());

    return true;
}

bool JSStyleNode::JSGetter_lastChild(v8::Isolate *cx, JSRval vp)
{
    SetNode(vp, m_Node.last());

    return true;
}

bool JSStyleNode::JSGetter_previousSibling(v8::Isolate *cx, JSRval vp)
{
    SetNode(vp, m_Node.previous());

    return true;
}

bool JSStyleNode::JSGetter_nextSibling(v8::Isolate *cx, JSRval vp)
{
    SetNode(vp, m_Node.next());

    return true;
}

/* insertBefore(child, before) : at the end when |before| is null. Returns the child */
bool JSStyleNode::JS_insertBefore(v8::Isolate *cx, JSCallArgs &args)
{
    JSStyleNode *child  = args.get(0)->IsObject() ? JSStyleNode::GetInstance(args[0].As<v8::Object>()) : nullptr;
    JSStyleNode *before = args.get(1)->IsObject() ? JSStyleNode::GetInstance(args[1].As<v8::Object>()) : nullptr;

    if (!child) {
        JSUtils::ReportError(cx, "StyleNode: a StyleNode is expected");
        return false;
    }

    if (args.get(1)->IsObject() && (!before || before->m_Node.parent() != &m_Node)) {
        JSUtils::ReportError(cx, "StyleNode.insertBefore: the second node isn't a child of this one");
        return false;
    }

    for (Node *up = &m_Node; up; up = up->parent()) {
        if (up == &child->m_Node) {
            JSUtils::ReportError(cx, "StyleNode: a node can't be put in itself");
            return false;
        }
    }

    m_Node.insertBefore(&child->m_Node, before ? &before->m_Node : nullptr);
    args.rval().set(args[0]);

    return true;
}

bool JSStyleNode::JS_appendChild(v8::Isolate *cx, JSCallArgs &args)
{
    JSStyleNode *child = args.get(0)->IsObject() ? JSStyleNode::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!child) {
        JSUtils::ReportError(cx, "StyleNode: a StyleNode is expected");
        return false;
    }

    for (Node *up = &m_Node; up; up = up->parent()) {
        if (up == &child->m_Node) {
            JSUtils::ReportError(cx, "StyleNode: a node can't be put in itself");
            return false;
        }
    }

    m_Node.insertBefore(&child->m_Node, nullptr);
    args.rval().set(args[0]);

    return true;
}

bool JSStyleNode::JS_remove(v8::Isolate *cx, JSCallArgs &args)
{
    m_Node.remove();

    return true;
}
// }}}

// {{{ Selectors
bool JSStyleNode::JS_matches(v8::Isolate *cx, JSCallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);

    if (!selector) {
        return false;
    }

    args.rval().setBoolean(selector->matches(&m_Node));

    return true;
}

bool JSStyleNode::JS_closest(v8::Isolate *cx, JSCallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);

    if (!selector) {
        return false;
    }

    SetNode(args.rval(), selector->closest(&m_Node));

    return true;
}

bool JSStyleNode::JS_querySelector(v8::Isolate *cx, JSCallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);

    if (!selector) {
        return false;
    }

    Selector::Context context;

    context.scope = &m_Node;
    SetNode(args.rval(), selector->first(&m_Node, context));

    return true;
}

bool JSStyleNode::JS_querySelectorAll(v8::Isolate *cx, JSCallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);

    if (!selector) {
        return false;
    }

    Selector::Context context;
    std::vector<const Node *> found;

    context.scope = &m_Node;
    selector->all(&m_Node, found, context);

    v8::Local<v8::Object> list = JSUtils::NewArray(cx, found.size());

    if (list.IsEmpty()) {
        return false;
    }

    for (size_t i = 0; i < found.size(); i++) {
        v8::Local<v8::Value> value;

        value = JSUtils::ObjectOrNullValue(cx, ObjectOf(found[i]));

        if (!JSUtils::SetElement(cx, list, static_cast<uint32_t>(i), value)) {
            return false;
        }
    }

    args.rval().setObject(list);

    return true;
}

/* StyleNode.specificity("a.b") : [ids, classes and the like, names] of the first selector of the list */
bool JSStyleNode::JSStatic_specificity(v8::Isolate *cx, JSCallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);

    if (!selector) {
        return false;
    }

    uint32_t packed = selector->list().empty() ? 0 : selector->list()[0].specificity;
    v8::Local<v8::Object> list = JSUtils::NewArray(cx, 3);

    if (list.IsEmpty()) {
        return false;
    }

    for (uint32_t i = 0; i < 3; i++) {
        v8::Local<v8::Value> value = v8::Integer::New(cx, (packed >> (20 - 10 * i)) & 1023);

        if (!JSUtils::SetElement(cx, list, i, value)) {
            return false;
        }
    }

    args.rval().setObject(list);

    return true;
}
// }}}

/*
    StyleNode.setInsensitiveAttributes(["type", "checked"...]) : the attributes whose values are
    compared whatever their case, for the nodes that fold case (what HTML says of some of its own).
    For the whole process.
*/
bool JSStyleNode::JSStatic_setInsensitiveAttributes(v8::Isolate *cx, JSCallArgs &args)
{
    std::vector<std::string> names;

    if (!JSUtils::Iterate(cx, args[0], [&](v8::Local<v8::Value> value) {
            std::string name;

            if (!ToText(cx, value, &name)) {
                return false;
            }

            names.push_back(std::move(name));

            return true;
        })) {
        return false;
    }

    Selector::SetInsensitiveAttributes(names);

    return true;
}

JSFunctionSpec *JSStyleNode::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSStyleNode, setAttribute, 2),
        CLASSMAPPER_FN(JSStyleNode, getAttribute, 1),
        CLASSMAPPER_FN(JSStyleNode, removeAttribute, 1),
        CLASSMAPPER_FN(JSStyleNode, setState, 1),
        CLASSMAPPER_FN(JSStyleNode, getState, 1),
        CLASSMAPPER_FN(JSStyleNode, appendChild, 1),
        CLASSMAPPER_FN(JSStyleNode, insertBefore, 1),
        CLASSMAPPER_FN(JSStyleNode, remove, 0),
        CLASSMAPPER_FN(JSStyleNode, matches, 1),
        CLASSMAPPER_FN(JSStyleNode, closest, 1),
        CLASSMAPPER_FN(JSStyleNode, querySelector, 1),
        CLASSMAPPER_FN(JSStyleNode, querySelectorAll, 1),
        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSStyleNode::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(JSStyleNode, name),
        CLASSMAPPER_PROP_GS(JSStyleNode, id),
        CLASSMAPPER_PROP_GS(JSStyleNode, className),
        CLASSMAPPER_PROP_GS(JSStyleNode, namespace),
        CLASSMAPPER_PROP_GS(JSStyleNode, data),
        CLASSMAPPER_PROP_GS(JSStyleNode, foldsCase),
        CLASSMAPPER_PROP_GS(JSStyleNode, hasContent),
        CLASSMAPPER_PROP_G(JSStyleNode, parent),
        CLASSMAPPER_PROP_G(JSStyleNode, firstChild),
        CLASSMAPPER_PROP_G(JSStyleNode, lastChild),
        CLASSMAPPER_PROP_G(JSStyleNode, previousSibling),
        CLASSMAPPER_PROP_G(JSStyleNode, nextSibling),
        JS_PS_END
    };

    return props;
}

JSFunctionSpec *JSStyleNode::ListStaticMethods()
{
    static JSFunctionSpec funcs[] = { CLASSMAPPER_FN_STATIC(JSStyleNode, specificity, 1),
                                      CLASSMAPPER_FN_STATIC(JSStyleNode, setInsensitiveAttributes, 1), JS_FS_END };

    return funcs;
}

void JSStyleNode::RegisterObject(v8::Isolate *cx)
{
    JSStyleNode::ExposeClass(cx, "StyleNode");
    JSStyleRules::RegisterObject(cx);
}

// {{{ StyleRules
JSStyleRules *JSStyleRules::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    return new JSStyleRules();
}

/* add(selector, layer = 0) : the number of the rule, from 0 */
bool JSStyleRules::JS_add(v8::Isolate *cx, JSCallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);
    uint32_t layer = 0;

    if (!selector) {
        return false;
    }

    if (!args.get(1)->IsUndefined() && !JSUtils::ToUint32(cx, args[1], &layer)) {
        return false;
    }

    args.rval().setNumber(m_Rules.add(std::move(selector), layer));

    return true;
}

/*
    match(node, pseudoElement) : the numbers of the rules the node matches, the one that wins
    last. With a pseudo-element ("before"), the rules that are for it.
*/
bool JSStyleRules::prepare(v8::Isolate *cx, JSCallArgs &args, JSStyleNode **node, Style::Atom *pseudo,
                           Selector::Context *context)
{
    std::string name;

    *node = args.get(0)->IsObject() ? JSStyleNode::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!*node) {
        JSUtils::ReportError(cx, "StyleRules: a StyleNode is expected");
        return false;
    }

    if (!args.get(1)->IsNullOrUndefined() && !ToText(cx, args[1], &name)) {
        return false;
    }

    *pseudo  = name.empty() ? 0 : Style::Intern(name);
    m_Failed = false;

    if (!m_States.empty()) {
        context->state = [this, cx](const Node *asked, Style::Atom state, const std::string &argument) {
            auto found = m_States.find(state);

            if (m_Failed || found == m_States.end()) {
                return false;
            }

            v8::Local<v8::Value> function = found->second.get();
            v8::Local<v8::Value> params[2];
            v8::Local<v8::Value> result;

            params[0] = JSUtils::ObjectOrNullValue(cx, JSStyleNode::ObjectOf(asked));

            if (argument.empty()) {
                params[1] = v8::Undefined(cx);
            } else {
                v8::Local<v8::String> text = JSUtils::NewString(cx, argument.c_str(), argument.length());

                if (text.IsEmpty()) {
                    m_Failed = true;
                    return false;
                }

                params[1] = text;
            }

            /* What it throws is the error of the call that matches */
            if (!function->IsFunction()
                || !function.As<v8::Function>()
                        ->Call(cx->GetCurrentContext(), v8::Undefined(cx), 2, params)
                        .ToLocal(&result)) {
                m_Failed = true;
                return false;
            }

            return JSUtils::ToBoolean(cx, result);
        };
    }

    return true;
}

bool JSStyleRules::JS_match(v8::Isolate *cx, JSCallArgs &args)
{
    JSStyleNode *node;
    Style::Atom pseudo;
    Selector::Context context;
    std::vector<Style::RuleSet::Match> found;

    if (!this->prepare(cx, args, &node, &pseudo, &context)) {
        return false;
    }

    m_Rules.match(&node->m_Node, found, context, pseudo);

    if (m_Failed) {
        return false;
    }

    v8::Local<v8::Object> list = JSUtils::NewArray(cx, found.size());

    if (list.IsEmpty()) {
        return false;
    }

    for (size_t i = 0; i < found.size(); i++) {
        v8::Local<v8::Value> value = v8::Number::New(cx, found[i].rule);

        if (!JSUtils::SetElement(cx, list, static_cast<uint32_t>(i), value)) {
            return false;
        }
    }

    args.rval().setObject(list);

    return true;
}

/*
    signature(node, pseudoElement) : a number for what the node matches. The nodes that match the
    same rules by the same selectors have the same one; 0 is for no rule.
*/
bool JSStyleRules::JS_signature(v8::Isolate *cx, JSCallArgs &args)
{
    JSStyleNode *node;
    Style::Atom pseudo;
    Selector::Context context;

    if (!this->prepare(cx, args, &node, &pseudo, &context)) {
        return false;
    }

    uint32_t signature = m_Rules.signature(&node->m_Node, context, pseudo);

    if (m_Failed) {
        return false;
    }

    args.rval().setNumber(signature);

    return true;
}

/*
    matched(signature) : what a signature stands for, [rule, selector, rule, selector...] in the
    order of the cascade : each rule with which selector of its list matched.
*/
bool JSStyleRules::JS_matched(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t signature = 0;

    if (!JSUtils::ToUint32(cx, args[0], &signature)) {
        return false;
    }

    const std::vector<Style::RuleSet::Match> &found = m_Rules.matched(signature);
    v8::Local<v8::Object> list = JSUtils::NewArray(cx, found.size() * 2);

    if (list.IsEmpty()) {
        return false;
    }

    for (size_t i = 0; i < found.size(); i++) {
        v8::Local<v8::Value> rule = v8::Number::New(cx, found[i].rule);
        v8::Local<v8::Value> selector = v8::Number::New(cx, found[i].selector);

        if (!JSUtils::SetElement(cx, list, static_cast<uint32_t>(i * 2), rule)
            || !JSUtils::SetElement(cx, list, static_cast<uint32_t>(i * 2 + 1), selector)) {
            return false;
        }
    }

    args.rval().setObject(list);

    return true;
}

/*
    defineState(name, function) : what tells the state |name| of a node that doesn't say,
    function(node, argument); null for nobody. A state without a function isn't asked : it's false.
*/
bool JSStyleRules::JS_defineState(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    Style::Atom state = Style::Intern(name);

    if (args.get(1)->IsNullOrUndefined()) {
        m_States.erase(state);
        return true;
    }

    if (!args[1]->IsObject() || !JSUtils::IsCallable(args[1].As<v8::Object>())) {
        JSUtils::ReportError(cx, "StyleRules.defineState: a function is expected");
        return false;
    }

    m_States[state] = args[1].As<v8::Object>();

    return true;
}

void JSStyleRules::jsTrace(JSTracer *trc)
{
    for (auto &state : m_States) {
        state.second.trace(trc);
    }
}

bool JSStyleRules::JS_clear(v8::Isolate *cx, JSCallArgs &args)
{
    m_Rules.clear();

    return true;
}

bool JSStyleRules::JSGetter_length(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(static_cast<double>(m_Rules.size()));

    return true;
}

JSFunctionSpec *JSStyleRules::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSStyleRules, add, 1),
        CLASSMAPPER_FN(JSStyleRules, match, 1),
        CLASSMAPPER_FN(JSStyleRules, signature, 1),
        CLASSMAPPER_FN(JSStyleRules, matched, 1),
        CLASSMAPPER_FN(JSStyleRules, defineState, 2),
        CLASSMAPPER_FN(JSStyleRules, clear, 0),
        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSStyleRules::ListProperties()
{
    static JSPropertySpec props[] = { CLASSMAPPER_PROP_G(JSStyleRules, length), JS_PS_END };

    return props;
}

void JSStyleRules::RegisterObject(v8::Isolate *cx)
{
    JSStyleRules::ExposeClass(cx, "StyleRules");
}
// }}}

} // namespace Binding
} // namespace Nidium
