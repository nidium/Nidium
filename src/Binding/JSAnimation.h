/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsanimation_h__
#define binding_jsanimation_h__

#include "Binding/ClassMapper.h"
#include "Graphics/Animation.h"

namespace Nidium {
namespace Binding {

/*
    What Animate() is made of (src/Embed/additions/animate.js, the only one that has this class) :

        new __Animation(easing, frame, over)

    |easing| : a Float64Array, [kind, mode, a, b, c, d] of Graphics::Easing, or a Float32Array, its values.
    |frame()| : called at each frame, for what isn't a property of a canvas, or null. |over(finished)| : called once.
*/
class JSAnimation : public ClassMapper<JSAnimation>, public Graphics::Animation
{
public:
    static JSAnimation *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static void RegisterObject(v8::Isolate *cx);
    static JSFunctionSpec *ListMethods();
    static JSFunctionSpec *ListStaticMethods();
    static JSPropertySpec *ListProperties();

    void jsTrace(JSTracer *trc) override;

protected:
    NIDIUM_DECL_JSCALL(beginBlock);
    NIDIUM_DECL_JSCALL(endBlock);
    /* start(duration, delay, loops, reverse, speed, more) */
    NIDIUM_DECL_JSCALL(start);
    NIDIUM_DECL_JSCALL(pause);
    NIDIUM_DECL_JSCALL(resume);
    NIDIUM_DECL_JSCALL(stop);
    NIDIUM_DECL_JSCALL(finish);
    NIDIUM_DECL_JSCALL(progress);
    /* An easing, for a time from 0 to 1 ; the duration of a spring */
    NIDIUM_DECL_JSCALL_STATIC(ease);
    NIDIUM_DECL_JSCALL_STATIC(springDuration);
    NIDIUM_DECL_JSCALL_STATIC(spring);
    NIDIUM_DECL_JSGETTER(playing);
    NIDIUM_DECL_JSGETTER(elapsed);
    NIDIUM_DECL_JSGETTER(duration);

    bool hasMore() const override
    {
        return m_More;
    }

    void onFrame() override;
    void onOver(bool finished) override;

private:
    void call(JSHeap<v8::Value> &callback, JSCallValues args);

    JSHeap<v8::Value> m_FrameCallback;
    JSHeap<v8::Value> m_OverCallback;
    bool m_More = false;
};

} // namespace Binding
} // namespace Nidium

#endif
