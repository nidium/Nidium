/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsaudiocontext_h__
#define binding_jsaudiocontext_h__

#include "Frontend/Context.h"
#include "AV/Audio.h"
#include "Binding/ClassMapper.h"
#include "Binding/JSAV.h"

namespace Nidium {
namespace Binding {

class JSAudioNode;
class JSAudioNodeTarget;

class JSAudioNodeLink : public ClassMapper<JSAudioNodeLink>
{
public:
    static void RegisterObject(v8::Isolate *cx)
    {
        JSAudioNodeLink::ExposeClass<0>(cx, "AudioNodeLink");
    }

    JSAudioNodeLink(AV::NodeLink *link) : m_Link(link){};
    virtual ~JSAudioNodeLink(){};

    AV::NodeLink *get()
    {
        return m_Link;
    }

private:
    AV::NodeLink *m_Link;
};

class JSAudioContext : public ClassMapper<JSAudioContext>
{
public:
    static JSAudioContext *GetContext();
    static JSAudioContext *GetContext(v8::Isolate *cx,
                                      unsigned int bufferSize,
                                      unsigned int channels,
                                      unsigned int sampleRate);

    struct NodeListItem
    {
        JSAudioNode *curr  = nullptr;
        NodeListItem *prev = nullptr;
        NodeListItem *next = nullptr;

        NodeListItem(JSAudioNode *curr, NodeListItem *prev, NodeListItem *next)
            : curr(curr), prev(prev), next(next){}
        NodeListItem(){}
    };

    AV::Audio *m_Audio;
    pthread_t m_ThreadIO;

    NIDIUM_PTHREAD_VAR_DECL(m_ShutdownWait)

    /*
        The isolate of the audio thread, which is the only one that uses it :
        its context is entered there for good, and its global object is the
        one of that context.
    */
    v8::Isolate *m_JsTcx = nullptr;

    bool createContext();

    bool run(JSTransferableFunction *fun);
    void addNode(JSAudioNode *node);
    void removeNode(JSAudioNode *node);
    static void RunCallback(void *custom);
    static void CtxCallback(void *custom);
    static void ShutdownCallback(void *custom);

    static void RegisterObject(v8::Isolate *cx);
    static JSPropertySpec *ListProperties();
    static JSFunctionSpec *ListMethods();

    ~JSAudioContext();

protected:
    NIDIUM_DECL_JSCALL(run);
    NIDIUM_DECL_JSCALL(load);
    NIDIUM_DECL_JSCALL(createNode);
    NIDIUM_DECL_JSCALL(connect);
    NIDIUM_DECL_JSCALL(disconnect);
    NIDIUM_DECL_JSCALL(pFFT);
    NIDIUM_DECL_JSCALL(setSinkId);

    NIDIUM_DECL_JSGETTERSETTER(volume);
    NIDIUM_DECL_JSGETTER(bufferSize);
    NIDIUM_DECL_JSGETTER(channels);
    NIDIUM_DECL_JSGETTER(sampleRate);
    NIDIUM_DECL_JSGETTER(latency);
    NIDIUM_DECL_JSGETTER(underruns);
    NIDIUM_DECL_JSGETTER(backend);
    NIDIUM_DECL_JSGETTER(sinkId);

private:
    static JSAudioContext *m_Ctx;
    /* The output that was chosen : the next context has it too */
    static std::string m_SinkId;

    JSAudioNodeTarget *m_Target = nullptr;
    NodeListItem *m_Nodes       = nullptr;

    JSAudioContext(v8::Isolate *cx, AV::Audio *audio);
};


} // namespace Binding
} // namespace Nidium

#endif
