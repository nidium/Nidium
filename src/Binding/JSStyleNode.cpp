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

#include <js/ForOfIterator.h>

#include "Binding/JSGlobal.h"
#include "Binding/JSUtils.h"
#include "Style/Selector.h"

using Nidium::Style::Node;
using Nidium::Style::Selector;

namespace Nidium {
namespace Binding {

namespace {

/* A string of JS as UTF-8, or false with an exception */
bool ToText(JSContext *cx, JS::HandleValue value, std::string *out)
{
    JS::RootedString string(cx, JS::ToString(cx, value));

    if (!string) {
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
std::shared_ptr<const Selector> SelectorOf(JSContext *cx, JS::HandleValue value)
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

JSObject *JSStyleNode::ObjectOf(const Node *node)
{
    JSStyleNode *native = node ? static_cast<JSStyleNode *>(node->m_UserData) : nullptr;

    return native ? native->getJSObject() : nullptr;
}

void JSStyleNode::SetNode(JS::MutableHandleValue vp, const Node *node)
{
    vp.setObjectOrNull(ObjectOf(node));
}

void JSStyleNode::jsTrace(class JSTracer *trc)
{
    auto trace = [trc](Node *node) {
        JSStyleNode *native = node ? static_cast<JSStyleNode *>(node->m_UserData) : nullptr;

        if (native && native->m_Instance) {
            JS::TraceEdge(trc, &native->m_Instance.heap(), "StyleNode");
        }
    };

    JS::TraceEdge(trc, &m_Data, "StyleNode data");

    /* What it's in, and what it has : the tree is one thing for the GC */
    trace(m_Node.parent());

    for (Node *child = m_Node.first(); child; child = child->next()) {
        trace(child);
    }
}

JSStyleNode *JSStyleNode::Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
{
    /* (name, id, className, foldsCase, data) : what most nodes are given, at once */
    std::string name, id, classes;

    if (!args.get(0).isUndefined() && !ToText(cx, args[0], &name)) {
        return nullptr;
    }

    if (!args.get(1).isNullOrUndefined() && !ToText(cx, args[1], &id)) {
        return nullptr;
    }

    if (!args.get(2).isNullOrUndefined() && !ToText(cx, args[2], &classes)) {
        return nullptr;
    }

    JSStyleNode *node = new JSStyleNode(name);

    if (!id.empty()) {
        node->m_Node.setId(id);
    }

    if (!classes.empty()) {
        node->m_Node.setClasses(classes);
    }

    if (JS::ToBoolean(args.get(3))) {
        node->m_Node.setFoldsCase(true);
    }

    node->m_Data = args.get(4);

    return node;
}

// {{{ What it is
bool JSStyleNode::JSGetter_name(JSContext *cx, JS::MutableHandleValue vp)
{
    const std::string &text = Style::Text(m_Node.name());

    vp.setString(JSUtils::NewString(cx, text.c_str(), text.length()));

    return true;
}

bool JSStyleNode::JSSetter_name(JSContext *cx, JS::MutableHandleValue vp)
{
    std::string text;

    if (!ToText(cx, vp, &text)) {
        return false;
    }

    m_Node.setName(text);

    return true;
}

bool JSStyleNode::JSGetter_id(JSContext *cx, JS::MutableHandleValue vp)
{
    const std::string &text = Style::Text(m_Node.id());

    vp.setString(JSUtils::NewString(cx, text.c_str(), text.length()));

    return true;
}

bool JSStyleNode::JSSetter_id(JSContext *cx, JS::MutableHandleValue vp)
{
    std::string text;

    if (!ToText(cx, vp, &text)) {
        return false;
    }

    m_Node.setId(text);

    return true;
}

bool JSStyleNode::JSGetter_className(JSContext *cx, JS::MutableHandleValue vp)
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

bool JSStyleNode::JSSetter_className(JSContext *cx, JS::MutableHandleValue vp)
{
    std::string text;

    if (!ToText(cx, vp, &text)) {
        return false;
    }

    m_Node.setClasses(text);

    return true;
}

bool JSStyleNode::JSGetter_namespace(JSContext *cx, JS::MutableHandleValue vp)
{
    const std::string &text = Style::Text(m_Node.nameSpace());

    vp.setString(JSUtils::NewString(cx, text.c_str(), text.length()));

    return true;
}

bool JSStyleNode::JSSetter_namespace(JSContext *cx, JS::MutableHandleValue vp)
{
    std::string text;

    if (!vp.isNullOrUndefined() && !ToText(cx, vp, &text)) {
        return false;
    }

    m_Node.setNamespace(text);

    return true;
}

bool JSStyleNode::JSGetter_data(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.set(m_Data);

    return true;
}

bool JSStyleNode::JSSetter_data(JSContext *cx, JS::MutableHandleValue vp)
{
    m_Data = vp;

    return true;
}

bool JSStyleNode::JSGetter_foldsCase(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_Node.foldsCase());

    return true;
}

bool JSStyleNode::JSSetter_foldsCase(JSContext *cx, JS::MutableHandleValue vp)
{
    m_Node.setFoldsCase(JS::ToBoolean(vp));

    return true;
}

bool JSStyleNode::JSGetter_hasContent(JSContext *cx, JS::MutableHandleValue vp)
{
    vp.setBoolean(m_Node.hasContent());

    return true;
}

bool JSStyleNode::JSSetter_hasContent(JSContext *cx, JS::MutableHandleValue vp)
{
    m_Node.setHasContent(JS::ToBoolean(vp));

    return true;
}

bool JSStyleNode::JS_setAttribute(JSContext *cx, JS::CallArgs &args)
{
    std::string name, value;

    if (!ToText(cx, args[0], &name) || !ToText(cx, args[1], &value)) {
        return false;
    }

    m_Node.setAttribute(name, value);

    return true;
}

bool JSStyleNode::JS_getAttribute(JSContext *cx, JS::CallArgs &args)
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

bool JSStyleNode::JS_removeAttribute(JSContext *cx, JS::CallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    m_Node.removeAttribute(name);

    return true;
}

/* setState("hover", true or false), or null : not known anymore */
bool JSStyleNode::JS_setState(JSContext *cx, JS::CallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    if (args.get(1).isNullOrUndefined()) {
        m_Node.clearState(name);
    } else {
        m_Node.setState(name, JS::ToBoolean(args[1]));
    }

    return true;
}

bool JSStyleNode::JS_getState(JSContext *cx, JS::CallArgs &args)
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
bool JSStyleNode::JSGetter_parent(JSContext *cx, JS::MutableHandleValue vp)
{
    SetNode(vp, m_Node.parent());

    return true;
}

bool JSStyleNode::JSGetter_firstChild(JSContext *cx, JS::MutableHandleValue vp)
{
    SetNode(vp, m_Node.first());

    return true;
}

bool JSStyleNode::JSGetter_lastChild(JSContext *cx, JS::MutableHandleValue vp)
{
    SetNode(vp, m_Node.last());

    return true;
}

bool JSStyleNode::JSGetter_previousSibling(JSContext *cx, JS::MutableHandleValue vp)
{
    SetNode(vp, m_Node.previous());

    return true;
}

bool JSStyleNode::JSGetter_nextSibling(JSContext *cx, JS::MutableHandleValue vp)
{
    SetNode(vp, m_Node.next());

    return true;
}

/* insertBefore(child, before) : at the end when |before| is null. Returns the child */
bool JSStyleNode::JS_insertBefore(JSContext *cx, JS::CallArgs &args)
{
    JSStyleNode *child  = args.get(0).isObject() ? JSStyleNode::GetInstance(&args[0].toObject()) : nullptr;
    JSStyleNode *before = args.get(1).isObject() ? JSStyleNode::GetInstance(&args[1].toObject()) : nullptr;

    if (!child) {
        JS_ReportErrorUTF8(cx, "StyleNode: a StyleNode is expected");
        return false;
    }

    if (args.get(1).isObject() && (!before || before->m_Node.parent() != &m_Node)) {
        JS_ReportErrorUTF8(cx, "StyleNode.insertBefore: the second node isn't a child of this one");
        return false;
    }

    for (Node *up = &m_Node; up; up = up->parent()) {
        if (up == &child->m_Node) {
            JS_ReportErrorUTF8(cx, "StyleNode: a node can't be put in itself");
            return false;
        }
    }

    m_Node.insertBefore(&child->m_Node, before ? &before->m_Node : nullptr);
    args.rval().set(args[0]);

    return true;
}

bool JSStyleNode::JS_appendChild(JSContext *cx, JS::CallArgs &args)
{
    JSStyleNode *child = args.get(0).isObject() ? JSStyleNode::GetInstance(&args[0].toObject()) : nullptr;

    if (!child) {
        JS_ReportErrorUTF8(cx, "StyleNode: a StyleNode is expected");
        return false;
    }

    for (Node *up = &m_Node; up; up = up->parent()) {
        if (up == &child->m_Node) {
            JS_ReportErrorUTF8(cx, "StyleNode: a node can't be put in itself");
            return false;
        }
    }

    m_Node.insertBefore(&child->m_Node, nullptr);
    args.rval().set(args[0]);

    return true;
}

bool JSStyleNode::JS_remove(JSContext *cx, JS::CallArgs &args)
{
    m_Node.remove();

    return true;
}
// }}}

// {{{ Selectors
bool JSStyleNode::JS_matches(JSContext *cx, JS::CallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);

    if (!selector) {
        return false;
    }

    args.rval().setBoolean(selector->matches(&m_Node));

    return true;
}

bool JSStyleNode::JS_closest(JSContext *cx, JS::CallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);

    if (!selector) {
        return false;
    }

    SetNode(args.rval(), selector->closest(&m_Node));

    return true;
}

bool JSStyleNode::JS_querySelector(JSContext *cx, JS::CallArgs &args)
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

bool JSStyleNode::JS_querySelectorAll(JSContext *cx, JS::CallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);

    if (!selector) {
        return false;
    }

    Selector::Context context;
    std::vector<const Node *> found;

    context.scope = &m_Node;
    selector->all(&m_Node, found, context);

    JS::RootedObject list(cx, JS::NewArrayObject(cx, found.size()));

    if (!list) {
        return false;
    }

    for (size_t i = 0; i < found.size(); i++) {
        JS::RootedValue value(cx);

        SetNode(&value, found[i]);

        if (!JS_SetElement(cx, list, static_cast<uint32_t>(i), value)) {
            return false;
        }
    }

    args.rval().setObject(*list);

    return true;
}

/* StyleNode.specificity("a.b") : [ids, classes and the like, names] of the first selector of the list */
bool JSStyleNode::JSStatic_specificity(JSContext *cx, JS::CallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);

    if (!selector) {
        return false;
    }

    uint32_t packed = selector->list().empty() ? 0 : selector->list()[0].specificity;
    JS::RootedObject list(cx, JS::NewArrayObject(cx, 3));

    if (!list) {
        return false;
    }

    for (uint32_t i = 0; i < 3; i++) {
        JS::RootedValue value(cx, JS::Int32Value((packed >> (20 - 10 * i)) & 1023));

        if (!JS_SetElement(cx, list, i, value)) {
            return false;
        }
    }

    args.rval().setObject(*list);

    return true;
}
// }}}

/*
    StyleNode.setInsensitiveAttributes(["type", "checked"...]) : the attributes whose values are
    compared whatever their case, for the nodes that fold case (what HTML says of some of its own).
    For the whole process.
*/
bool JSStyleNode::JSStatic_setInsensitiveAttributes(JSContext *cx, JS::CallArgs &args)
{
    std::vector<std::string> names;
    JS::ForOfIterator iterator(cx);

    if (!iterator.init(args[0])) {
        return false;
    }

    for (;;) {
        JS::RootedValue value(cx);
        std::string name;
        bool done;

        if (!iterator.next(&value, &done)) {
            return false;
        }

        if (done) {
            break;
        }

        if (!ToText(cx, value, &name)) {
            return false;
        }

        names.push_back(std::move(name));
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

void JSStyleNode::RegisterObject(JSContext *cx)
{
    JSStyleNode::ExposeClass(cx, "StyleNode");
    JSStyleRules::RegisterObject(cx);
}

// {{{ StyleRules
JSStyleRules *JSStyleRules::Constructor(JSContext *cx, JS::CallArgs &args, JS::HandleObject obj)
{
    return new JSStyleRules();
}

/* add(selector, layer = 0) : the number of the rule, from 0 */
bool JSStyleRules::JS_add(JSContext *cx, JS::CallArgs &args)
{
    std::shared_ptr<const Selector> selector = SelectorOf(cx, args[0]);
    uint32_t layer = 0;

    if (!selector) {
        return false;
    }

    if (!args.get(1).isUndefined() && !JS::ToUint32(cx, args[1], &layer)) {
        return false;
    }

    args.rval().setNumber(m_Rules.add(std::move(selector), layer));

    return true;
}

/*
    match(node, pseudoElement) : the numbers of the rules the node matches, the one that wins
    last. With a pseudo-element ("before"), the rules that are for it.
*/
bool JSStyleRules::prepare(JSContext *cx, JS::CallArgs &args, JSStyleNode **node, Style::Atom *pseudo,
                           Selector::Context *context)
{
    std::string name;

    *node = args.get(0).isObject() ? JSStyleNode::GetInstance(&args[0].toObject()) : nullptr;

    if (!*node) {
        JS_ReportErrorUTF8(cx, "StyleRules: a StyleNode is expected");
        return false;
    }

    if (!args.get(1).isNullOrUndefined() && !ToText(cx, args[1], &name)) {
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

            JS::RootedValue function(cx, JS::ObjectValue(*found->second.get()));
            JS::RootedValueArray<2> params(cx);
            JS::RootedValue result(cx);

            params[0].setObjectOrNull(JSStyleNode::ObjectOf(asked));

            if (argument.empty()) {
                params[1].setUndefined();
            } else {
                JSString *text = JSUtils::NewString(cx, argument.c_str(), argument.length());

                if (!text) {
                    m_Failed = true;
                    return false;
                }

                params[1].setString(text);
            }

            if (!JS_CallFunctionValue(cx, nullptr, function, params, &result)) {
                m_Failed = true;
                return false;
            }

            return JS::ToBoolean(result);
        };
    }

    return true;
}

bool JSStyleRules::JS_match(JSContext *cx, JS::CallArgs &args)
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

    JS::RootedObject list(cx, JS::NewArrayObject(cx, found.size()));

    if (!list) {
        return false;
    }

    for (size_t i = 0; i < found.size(); i++) {
        JS::RootedValue value(cx, JS::NumberValue(found[i].rule));

        if (!JS_SetElement(cx, list, static_cast<uint32_t>(i), value)) {
            return false;
        }
    }

    args.rval().setObject(*list);

    return true;
}

/*
    signature(node, pseudoElement) : a number for what the node matches. The nodes that match the
    same rules by the same selectors have the same one; 0 is for no rule.
*/
bool JSStyleRules::JS_signature(JSContext *cx, JS::CallArgs &args)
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
bool JSStyleRules::JS_matched(JSContext *cx, JS::CallArgs &args)
{
    uint32_t signature = 0;

    if (!JS::ToUint32(cx, args[0], &signature)) {
        return false;
    }

    const std::vector<Style::RuleSet::Match> &found = m_Rules.matched(signature);
    JS::RootedObject list(cx, JS::NewArrayObject(cx, found.size() * 2));

    if (!list) {
        return false;
    }

    for (size_t i = 0; i < found.size(); i++) {
        JS::RootedValue rule(cx, JS::NumberValue(found[i].rule));
        JS::RootedValue selector(cx, JS::NumberValue(found[i].selector));

        if (!JS_SetElement(cx, list, static_cast<uint32_t>(i * 2), rule)
            || !JS_SetElement(cx, list, static_cast<uint32_t>(i * 2 + 1), selector)) {
            return false;
        }
    }

    args.rval().setObject(*list);

    return true;
}

/*
    defineState(name, function) : what tells the state |name| of a node that doesn't say,
    function(node, argument); null for nobody. A state without a function isn't asked : it's false.
*/
bool JSStyleRules::JS_defineState(JSContext *cx, JS::CallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    Style::Atom state = Style::Intern(name);

    if (args.get(1).isNullOrUndefined()) {
        m_States.erase(state);
        return true;
    }

    if (!args[1].isObject() || !JS::IsCallable(&args[1].toObject())) {
        JS_ReportErrorUTF8(cx, "StyleRules.defineState: a function is expected");
        return false;
    }

    m_States[state] = &args[1].toObject();

    return true;
}

void JSStyleRules::jsTrace(class JSTracer *trc)
{
    for (auto &state : m_States) {
        JS::TraceEdge(trc, &state.second, "StyleRules state");
    }
}

bool JSStyleRules::JS_clear(JSContext *cx, JS::CallArgs &args)
{
    m_Rules.clear();

    return true;
}

bool JSStyleRules::JSGetter_length(JSContext *cx, JS::MutableHandleValue vp)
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

void JSStyleRules::RegisterObject(JSContext *cx)
{
    JSStyleRules::ExposeClass(cx, "StyleRules");
}
// }}}

} // namespace Binding
} // namespace Nidium
