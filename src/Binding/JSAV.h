/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsav_h__
#define binding_jsav_h__

#include "Core/Messages.h"
#include "Binding/ClassMapper.h"
#include "AV/Audio.h"

#define CUSTOM_SOURCE_SEND 100

using Nidium::Core::SharedMessages;

namespace Nidium {
namespace Binding {

#define JSAV_PASSTHROUGH_G(CLASS, NAME)         \
    NIDIUM_DECL_JSGETTER(NAME)                  \
    {                                           \
        return CLASS::JSGetter__##NAME(cx, vp); \
    };

#define JSAV_PASSTHROUGH_S(CLASS, NAME)         \
    NIDIUM_DECL_JSSETTER(NAME)                  \
    {                                           \
        return CLASS::JSSetter__##NAME(cx, vp); \
    };

#define JSAV_PASSTHROUGH_CALL(CLASS, NAME)  \
    NIDIUM_DECL_JSCALL(NAME)                \
    {                                       \
        return CLASS::JS__##NAME(cx, args); \
    };

#define NJS (NidiumJS::GetObject(m_Cx))

#define GET_AUDIO_CONTEXT(cx)                              \
    JSAudioContext *jaudio = JSAudioContext::GetContext(); \
    if (!jaudio) {                                         \
        JSUtils::ReportError(cx, "No Audio context");            \
        return false;                                      \
    }

/*
    What a function the audio thread calls has first : the isolate of this
    thread, whose context is entered for good, and a scope for the handles of
    the call (nothing above it on the stack has one).
*/
#define JS_AUDIO_THREAD_PROLOGUE()                                       \
    JSAudioContext *audioContext = JSAudioContext::GetContext();         \
    v8::Isolate *cx              = audioContext->m_JsTcx;                \
    v8::HandleScope audioThreadScope(cx);                                \
    v8::Local<v8::Object> global = cx->GetCurrentContext()->Global();    \
    (void)global;


class NidiumJS;

class Canvas2DContext;

// {{{ JSAVSourceEventInterface
class JSAVSourceEventInterface : public Core::Messages
{
public:
    JSAVSourceEventInterface(){};
    virtual ~JSAVSourceEventInterface()
    {
        /* The events that weren't delivered */
        this->cleanupMessages();
    };

    /*
        The events of the source (play, pause, stop, ...) are posted to
        this object, as messages
     */
    void listenSourceEvents(AV::AVSourceEventInterface *eventInterface);

    /*
        Handle common events for sources
     */
    virtual void onMessage(const Core::SharedMessages::Message &msg) override;
    virtual void onMessageLost(const Core::SharedMessages::Message &msg) override;

protected:
    /*
        Virtual function to be implemented by the derived class if
        it needs to do custom processing on the received events.
     */
    virtual void onSourceMessage(const Core::SharedMessages::Message &msg){}
    virtual bool isReleased() = 0;
    virtual v8::Isolate *getJSContext() = 0;
    virtual bool fireJSEvent(const char *name, v8::Local<v8::Value> val) = 0;
};
// }}}

// {{{ JSAVSourceBase
class JSAVSourceBase
{
public:
    /* The memory of the ArrayBuffer that was opened, which the source reads */
    std::shared_ptr<v8::BackingStore> m_ArrayContent;

    virtual ~JSAVSourceBase()
    {
    }

    NIDIUM_DECL_JSCALL(_open);
    NIDIUM_DECL_JSCALL(_play);
    NIDIUM_DECL_JSCALL(_pause);
    NIDIUM_DECL_JSCALL(_stop);
    NIDIUM_DECL_JSCALL(_close);

    NIDIUM_DECL_JSGETTERSETTER(_position);
    NIDIUM_DECL_JSGETTER(_duration);
    NIDIUM_DECL_JSGETTER(_metadata);
    NIDIUM_DECL_JSGETTER(_bitrate);

protected:
    virtual AV::AVSource *getSource() = 0;
};
// }}}

} // namespace Binding
} // namespace Nidium

#endif
