/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsvideo_h__
#define binding_jsvideo_h__

#include "AV/Video.h"
#include "Binding/ClassMapperWithEvents.h"
#include "Binding/JSAudioNode.h"

#include "include/core/SkImageInfo.h"

namespace Nidium {
namespace Binding {

class JSAudioNodeSourceVideo;

// {{{ JSVideo
class JSVideo : public JSAVSourceBase,
                public JSAVSourceEventInterface,
                public ClassMapperWithEvents<JSVideo>
{
public:
    JSVideo(Binding::Canvas2DContext *canvasCtx, v8::Isolate *cx);

    AV::Video *m_Video                  = nullptr;
    JSAudioNodeSourceVideo *m_AudioNode = nullptr;

    int m_Width  = -1;
    int m_Height = -1;
    int m_Left   = 0;
    int m_Top    = 0;

    void releaseAudioNode();
    void setSize(int width, int height);
    void getCanvasSize(float *width, float *height);
    void updateRoot();

    static void RegisterObject(v8::Isolate *cx);
    static void RegisterAllObjects(v8::Isolate *cx);
    static void FrameCallback(AVFrame *frame, void *custom);
    void frameCallback(AVFrame *frame);
    void onSourceMessage(const Core::SharedMessages::Message &msg) override;
    static JSVideo *
    Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static JSPropertySpec *ListProperties();
    static JSFunctionSpec *ListMethods();
    virtual ~JSVideo();

protected:
    NIDIUM_DECL_JSCALL(getAudioNode);
    void JS_nextFrame();
    void JS_prevFrame();
    NIDIUM_DECL_JSCALL(frameAt);
    NIDIUM_DECL_JSCALL(setSize);

    NIDIUM_DECL_JSCALL(open);
    NIDIUM_DECL_JSCALL(play);
    JSAV_PASSTHROUGH_CALL(JSAVSourceBase, pause)
    JSAV_PASSTHROUGH_CALL(JSAVSourceBase, stop)
    NIDIUM_DECL_JSCALL(close);

    JSAV_PASSTHROUGH_G(JSAVSourceBase, position)
    NIDIUM_DECL_JSSETTER(position);
    JSAV_PASSTHROUGH_G(JSAVSourceBase, duration)
    JSAV_PASSTHROUGH_G(JSAVSourceBase, metadata)
    JSAV_PASSTHROUGH_G(JSAVSourceBase, bitrate)
    NIDIUM_DECL_JSGETTER(canvas);
    NIDIUM_DECL_JSGETTER(width);
    NIDIUM_DECL_JSGETTER(height);
    NIDIUM_DECL_JSGETTER(shownFrames);
    NIDIUM_DECL_JSGETTER(droppedFrames);

    AV::AVSource *getSource() override
    {
        return m_Video;
    }

    bool isReleased() override
    {
        return m_IsReleased;
    }

    v8::Isolate *getJSContext() override
    {
        return ClassMapperWithEvents<JSVideo>::getJSContext();
    }

    bool fireJSEvent(const char *name, v8::Local<v8::Value> val) override
    {
        return ClassMapperWithEvents<JSVideo>::fireJSEvent(name, val);
    }

    /*
        The video draws on its canvas for as long as it lives : it keeps
        the canvas (which keeps its context, m_CanvasCtx) alive.
    */
    NIDIUM_DECL_JSTRACER()
    {
        m_CanvasObj.trace(trc);
    }

private:
    Canvas2DContext *m_CanvasCtx;
    JSHeap<v8::Object> m_CanvasObj;
    bool m_IsReleased = false;
    /* open() was called, neither "ready" nor "error" came yet */
    bool m_Opening = false;
    /* A seek was asked : its event is waited for (updateRoot()) */
    bool m_Seeking = false;
};
// }}}

// {{{ JSAudioNodeSourceVideo
class JSAudioNodeSourceVideo
    : public ClassMapperWithEvents<JSAudioNodeSourceVideo>,
      public JSAudioNode
{
public:
    static void RegisterObject(v8::Isolate *cx)
    {
        JSAudioNodeSourceVideo::ExposeClass<0>(cx, "AudioNodeSourceVideo");
    }

    static JSPropertySpec *ListProperties()
    {
        return nullptr;
    };
    static JSFunctionSpec *ListMethods()
    {
        return nullptr;
    };

    JSAudioNodeSourceVideo(v8::Isolate *cx,
                           JSVideo *video,
                           AV::VideoAudioSource *source)
        : m_Video(video)
    {
        m_Node = static_cast<AudioNode *>(source);
        this->createObject<JSAudioNodeSourceVideo>(cx);
    }

    virtual ~JSAudioNodeSourceVideo()
    {
        // First the video needs to release the audio node
        // (as we can't delete it while it's used by the video)
        m_Video->m_Video->releaseAudioNode(false /* do not delete the node */);

        // Then call releaseNode() which will take care of
        // deleting the node and other stuff
        this->releaseNode();

        m_Video->m_AudioNode = nullptr;
    }

private:
    JSVideo *m_Video;
};
// }}}

} // namespace Binding
} // namespace Nidium

#endif
