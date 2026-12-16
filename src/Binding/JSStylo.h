/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsstylo_h__
#define binding_jsstylo_h__

#include <memory>

#include "Binding/ClassMapper.h"

namespace Nidium {
namespace Binding {

/*
    To measure and compare : Stylo, the style engine of Servo and Firefox, behind
    the same kind of tree as StyleNode. What displays a document with it is DisplayTree. The library is
    the host of tools/stylo-host (Binding/StyloLibrary.h), and the Stylo class only exists when it's
    asked for (NIDIUM_STYLE_MATCH=stylo, or a library named by NIDIUM_STYLO_LIB).
*/
struct StyloDocument;

class JSStylo : public ClassMapper<JSStylo>
{
public:
    static JSStylo *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static void RegisterObject(v8::Isolate *cx);
    static JSFunctionSpec *ListMethods();

    std::shared_ptr<StyloDocument> m_Document;

protected:
    NIDIUM_DECL_JSCALL(addSheet);
    NIDIUM_DECL_JSCALL(createNode);
    NIDIUM_DECL_JSCALL(setRoot);
    NIDIUM_DECL_JSCALL(flush);
};

class JSStyloNode : public ClassMapper<JSStyloNode>
{
public:
    JSStyloNode(std::shared_ptr<StyloDocument> document, uint32_t index)
        : m_Document(std::move(document)), m_Index(index)
    {
    }
    ~JSStyloNode() override;

    static JSStyloNode *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    void jsTrace(JSTracer *trc) override;

    std::shared_ptr<StyloDocument> m_Document;
    uint32_t m_Index;
    uint64_t m_State = 0;
    JSHeap<v8::Value> m_Data;

protected:
    NIDIUM_DECL_JSCALL(appendChild);
    NIDIUM_DECL_JSCALL(insertBefore);
    NIDIUM_DECL_JSCALL(remove);
    NIDIUM_DECL_JSCALL(isChildOf);
    NIDIUM_DECL_JSCALL(setAttribute);
    NIDIUM_DECL_JSCALL(removeAttribute);
    NIDIUM_DECL_JSCALL(setState);
    NIDIUM_DECL_JSCALL(computed);

    NIDIUM_DECL_JSGETTERSETTER(className);
    NIDIUM_DECL_JSGETTERSETTER(id);
    NIDIUM_DECL_JSGETTERSETTER(namespace);
    NIDIUM_DECL_JSGETTERSETTER(hasContent);
    NIDIUM_DECL_JSGETTERSETTER(data);
};

} // namespace Binding
} // namespace Nidium

#endif
