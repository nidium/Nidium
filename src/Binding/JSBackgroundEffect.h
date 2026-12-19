/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsbackgroundeffect_h__
#define binding_jsbackgroundeffect_h__

#include <memory>

#include "Binding/ClassMapper.h"
#include "Graphics/BackgroundEffect.h"

namespace Nidium {
namespace Binding {

/*
    new BackgroundEffect({ blur, filter, radius, spread, shader, uniforms }) : what is drawn behind a canvas, for
    canvas.backgroundEffect and for the "effect" of a BoxStyle.

        new BackgroundEffect({ blur: 20, radius: 12 })
        new BackgroundEffect({ filter: "blur(20px) saturate(140%)" })
        new BackgroundEffect({
            shader: `uniform float time;
                     half4 main(float2 at) { return half4(at.x / resolution.x, 0, abs(sin(time)), 1); }`,
            uniforms: { time: 0 }
        })

    setUniform(name, value) changes the shader of each canvas that has it, the rest can't be changed.
*/
class JSBackgroundEffect : public ClassMapper<JSBackgroundEffect>
{
public:
    static JSBackgroundEffect *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static void RegisterObject(v8::Isolate *cx);
    static JSFunctionSpec *ListMethods();

    const std::shared_ptr<Graphics::BackgroundEffect> &effect() const
    {
        return m_Effect;
    }

protected:
    NIDIUM_DECL_JSCALL(setUniform);

private:
    static bool SetUniform(v8::Isolate *cx, Graphics::BackgroundEffect *effect, const char *name, v8::Local<v8::Value> value);

    std::shared_ptr<Graphics::BackgroundEffect> m_Effect;
};

} // namespace Binding
} // namespace Nidium

#endif
