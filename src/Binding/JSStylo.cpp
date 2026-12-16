/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSStylo.h"

#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "Binding/JSUtils.h"
#include "Binding/StyloLibrary.h"

#ifdef NIDIUM_STYLO
/* The host is a part of the executable */
extern "C" {
#define NIDIUM_STYLO_DECLARE(member, symbol, result, parameters) result symbol parameters;
NIDIUM_STYLO_FUNCTIONS(NIDIUM_STYLO_DECLARE)
#undef NIDIUM_STYLO_DECLARE
}
#endif

namespace Nidium {
namespace Binding {

/* Made once : the host this was built with (NIDIUM_STYLO), or the library NIDIUM_STYLO_LIB names instead */
const StyloLibrary *LoadStyloLibrary()
{
    static StyloLibrary library;
    static bool tried = false, loaded = false;

    if (tried) {
        return loaded ? &library : nullptr;
    }

    tried = true;

    const char *path = getenv("NIDIUM_STYLO_LIB");

    if (!path) {
#ifdef NIDIUM_STYLO
        /* The host this was built with */
#define NIDIUM_STYLO_LINKED(member, symbol, result, parameters) library.member = symbol;
        NIDIUM_STYLO_FUNCTIONS(NIDIUM_STYLO_LINKED)
#undef NIDIUM_STYLO_LINKED
        loaded = true;

        return &library;
#else
        return nullptr;
#endif
    }

    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);

    if (!handle) {
        return nullptr;
    }

    struct
    {
        const char *name;
        void *where;
    } symbols[] = {
#define NIDIUM_STYLO_SYMBOL(member, symbol, result, parameters) { #symbol, &library.member },
        NIDIUM_STYLO_FUNCTIONS(NIDIUM_STYLO_SYMBOL)
#undef NIDIUM_STYLO_SYMBOL
    };

    for (const auto &symbol : symbols) {
        void *found = dlsym(handle, symbol.name);

        if (!found) {
            return nullptr;
        }

        *static_cast<void **>(symbol.where) = found;
    }

    loaded = true;

    return &library;
}

namespace {

const uint32_t kNone = UINT32_MAX;

bool ToText(v8::Isolate *cx, v8::Local<v8::Value> value, std::string *out)
{
    if (value->IsNullOrUndefined()) {
        out->clear();
        return true;
    }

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

} // namespace

struct StyloDocument
{
    const StyloLibrary *library;
    void *document;

    ~StyloDocument()
    {
        library->free(document);
    }
};

// {{{ Stylo
JSStylo *JSStylo::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    const StyloLibrary *library = LoadStyloLibrary();
    double width = 800, height = 600, ratio = 1;

    if (!library) {
        JSUtils::ReportError(cx, "Stylo: nidium was built without it, or the library of NIDIUM_STYLO_LIB can't be loaded");
        return nullptr;
    }

    if ((args.length() > 0 && !JSUtils::ToNumber(cx, args[0], &width)) || (args.length() > 1 && !JSUtils::ToNumber(cx, args[1], &height))
        || (args.length() > 2 && !JSUtils::ToNumber(cx, args[2], &ratio))) {
        return nullptr;
    }

    JSStylo *stylo = new JSStylo();

    stylo->m_Document = std::make_shared<StyloDocument>();
    stylo->m_Document->library  = library;
    stylo->m_Document->document = library->create(static_cast<float>(width), static_cast<float>(height),
                                                  static_cast<float>(ratio));

    return stylo;
}

/* addSheet(text, ofTheUserAgent) */
bool JSStylo::JS_addSheet(v8::Isolate *cx, JSCallArgs &args)
{
    std::string text;

    if (!ToText(cx, args[0], &text)) {
        return false;
    }

    m_Document->library->addSheet(m_Document->document, text.data(), text.length(), JSUtils::ToBoolean(cx, args.get(1)));

    return true;
}

/* createNode(name, id, className, data) */
bool JSStylo::JS_createNode(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name, id, classes;

    if (!ToText(cx, args.get(0), &name) || !ToText(cx, args.get(1), &id) || !ToText(cx, args.get(2), &classes)) {
        return false;
    }

    uint32_t index = m_Document->library->createNode(m_Document->document, name.data(), name.length(), id.data(),
                                                     id.length(), classes.data(), classes.length());
    JSStyloNode *node = new JSStyloNode(m_Document, index);
    v8::Local<v8::Object> object = JSStyloNode::CreateObject(cx, node);

    if (object.IsEmpty()) {
        return false;
    }

    /* Once the node has its object : what it refers to isn't traced before, and making the object can move it */
    node->m_Data = args.get(3);

    args.rval().setObject(object);

    return true;
}

/* The element of the document : the tree that is styled */
bool JSStylo::JS_setRoot(v8::Isolate *cx, JSCallArgs &args)
{
    JSStyloNode *node = args.get(0)->IsObject() ? JSStyloNode::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!node) {
        JSUtils::ReportError(cx, "Stylo: a node is expected");
        return false;
    }

    m_Document->library->insert(m_Document->document, 0, node->m_Index, kNone);

    return true;
}

/* Styles what has to be : how many elements were */
bool JSStylo::JS_flush(v8::Isolate *cx, JSCallArgs &args)
{
    args.rval().setNumber(m_Document->library->flush(m_Document->document));

    return true;
}

JSFunctionSpec *JSStylo::ListMethods()
{
    static JSFunctionSpec funcs[] = { CLASSMAPPER_FN(JSStylo, addSheet, 1), CLASSMAPPER_FN(JSStylo, createNode, 1),
                                      CLASSMAPPER_FN(JSStylo, setRoot, 1), CLASSMAPPER_FN(JSStylo, flush, 0),
                                      JS_FS_END };

    return funcs;
}

void JSStylo::RegisterObject(v8::Isolate *cx)
{
    /*
        These two classes are the experiment (NIDIUM_STYLE_MATCH=stylo) : they only exist for who asks for
        it, or names a library to load. What displays a document with Stylo (DisplayTree) doesn't use them.
    */
    const char *match = getenv("NIDIUM_STYLE_MATCH");

    if (!getenv("NIDIUM_STYLO_LIB") && !(match && strcmp(match, "stylo") == 0)) {
        return;
    }

    JSStylo::ExposeClass(cx, "Stylo");
    JSStyloNode::ExposeClass(cx, "StyloNode");
}
// }}}

// {{{ StyloNode
JSStyloNode *JSStyloNode::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    JSUtils::ReportError(cx, "StyloNode: made by Stylo.createNode()");

    return nullptr;
}

JSStyloNode::~JSStyloNode()
{
    m_Document->library->release(m_Document->document, m_Index);
}

void JSStyloNode::jsTrace(JSTracer *trc)
{
    m_Data.trace(trc);
}

bool JSStyloNode::JS_insertBefore(v8::Isolate *cx, JSCallArgs &args)
{
    JSStyloNode *child  = args.get(0)->IsObject() ? JSStyloNode::GetInstance(args[0].As<v8::Object>()) : nullptr;
    JSStyloNode *before = args.get(1)->IsObject() ? JSStyloNode::GetInstance(args[1].As<v8::Object>()) : nullptr;

    if (!child) {
        JSUtils::ReportError(cx, "StyloNode: a node is expected");
        return false;
    }

    m_Document->library->insert(m_Document->document, m_Index, child->m_Index, before ? before->m_Index : kNone);
    args.rval().set(args[0]);

    return true;
}

bool JSStyloNode::JS_appendChild(v8::Isolate *cx, JSCallArgs &args)
{
    JSStyloNode *child = args.get(0)->IsObject() ? JSStyloNode::GetInstance(args[0].As<v8::Object>()) : nullptr;

    if (!child) {
        JSUtils::ReportError(cx, "StyloNode: a node is expected");
        return false;
    }

    m_Document->library->insert(m_Document->document, m_Index, child->m_Index, kNone);
    args.rval().set(args[0]);

    return true;
}

bool JSStyloNode::JS_remove(v8::Isolate *cx, JSCallArgs &args)
{
    m_Document->library->remove(m_Document->document, m_Index);

    return true;
}

bool JSStyloNode::JS_isChildOf(v8::Isolate *cx, JSCallArgs &args)
{
    JSStyloNode *parent = args.get(0)->IsObject() ? JSStyloNode::GetInstance(args[0].As<v8::Object>()) : nullptr;

    args.rval().setBoolean(parent && m_Document->library->parent(m_Document->document, m_Index) == parent->m_Index);

    return true;
}

bool JSStyloNode::JS_setAttribute(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name, value;

    if (!ToText(cx, args[0], &name) || !ToText(cx, args[1], &value)) {
        return false;
    }

    m_Document->library->setAttribute(m_Document->document, m_Index, name.data(), name.length(), value.data(),
                                      value.length(), 1);

    return true;
}

bool JSStyloNode::JS_removeAttribute(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    m_Document->library->setAttribute(m_Document->document, m_Index, name.data(), name.length(), nullptr, 0, 0);

    return true;
}

/* setState("hover", true) : the states Stylo has a bit for, the others are ignored */
bool JSStyloNode::JS_setState(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name;

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    uint64_t bit   = m_Document->library->stateBit(name.data(), name.length());
    uint64_t state = JSUtils::ToBoolean(cx, args.get(1)) ? (m_State | bit) : (m_State & ~bit);

    if (state != m_State) {
        m_State = state;
        m_Document->library->setState(m_Document->document, m_Index, state);
    }

    return true;
}

/* computed("display") : the computed value of a property, as text; "" before the node is styled */
bool JSStyloNode::JS_computed(v8::Isolate *cx, JSCallArgs &args)
{
    std::string name;
    char value[512];

    if (!ToText(cx, args[0], &name)) {
        return false;
    }

    size_t length = m_Document->library->computed(m_Document->document, m_Index, name.data(), name.length(), value,
                                                  sizeof(value));

    args.rval().setString(JSUtils::NewString(cx, value, length));

    return true;
}

#define STYLO_TEXT_SETTER(property, function)                                                     \
    bool JSStyloNode::JSGetter_##property(v8::Isolate *cx, JSRval vp)                \
    {                                                                                              \
        vp.setUndefined();                                                                         \
        return true;                                                                               \
    }                                                                                              \
    bool JSStyloNode::JSSetter_##property(v8::Isolate *cx, v8::Local<v8::Value> vp)                \
    {                                                                                              \
        std::string text;                                                                          \
                                                                                                   \
        if (!ToText(cx, vp, &text)) {                                                              \
            return false;                                                                          \
        }                                                                                          \
                                                                                                   \
        m_Document->library->function(m_Document->document, m_Index, text.data(), text.length()); \
                                                                                                   \
        return true;                                                                               \
    }

STYLO_TEXT_SETTER(className, setClasses)
STYLO_TEXT_SETTER(id, setId)
STYLO_TEXT_SETTER(namespace, setNamespace)

bool JSStyloNode::JSGetter_hasContent(v8::Isolate *cx, JSRval vp)
{
    vp.setUndefined();

    return true;
}

bool JSStyloNode::JSSetter_hasContent(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Document->library->setHasText(m_Document->document, m_Index, JSUtils::ToBoolean(cx, vp));

    return true;
}

bool JSStyloNode::JSGetter_data(v8::Isolate *cx, JSRval vp)
{
    vp.set(m_Data);

    return true;
}

bool JSStyloNode::JSSetter_data(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    m_Data = vp;

    return true;
}

JSFunctionSpec *JSStyloNode::ListMethods()
{
    static JSFunctionSpec funcs[] = { CLASSMAPPER_FN(JSStyloNode, appendChild, 1),
                                      CLASSMAPPER_FN(JSStyloNode, insertBefore, 1),
                                      CLASSMAPPER_FN(JSStyloNode, remove, 0),
                                      CLASSMAPPER_FN(JSStyloNode, isChildOf, 1),
                                      CLASSMAPPER_FN(JSStyloNode, setAttribute, 2),
                                      CLASSMAPPER_FN(JSStyloNode, removeAttribute, 1),
                                      CLASSMAPPER_FN(JSStyloNode, setState, 1),
                                      CLASSMAPPER_FN(JSStyloNode, computed, 1),
                                      JS_FS_END };

    return funcs;
}

JSPropertySpec *JSStyloNode::ListProperties()
{
    static JSPropertySpec props[] = { CLASSMAPPER_PROP_GS(JSStyloNode, className),
                                      CLASSMAPPER_PROP_GS(JSStyloNode, id),
                                      CLASSMAPPER_PROP_GS(JSStyloNode, namespace),
                                      CLASSMAPPER_PROP_GS(JSStyloNode, hasContent),
                                      CLASSMAPPER_PROP_GS(JSStyloNode, data),
                                      JS_PS_END };

    return props;
}
// }}}

} // namespace Binding
} // namespace Nidium
