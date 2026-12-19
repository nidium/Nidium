/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsboxstyle_h__
#define binding_jsboxstyle_h__

#include <memory>

#include "Binding/ClassMapper.h"
#include "Graphics/BoxContext.h"

namespace Nidium {
namespace Binding {

/*
    new BoxStyle({ background, radius, borderWidth, borderColor, shadows, outline, effect }) :
    what a box of CSS paints of itself, for canvas.setBox().

        new BoxStyle({
            background: "#fff", radius: 8,          // or "50%"
            borderWidth: 1, borderColor: "#ccc",    // or [top, right, bottom, left]
            shadows: [{ x: 0, y: 2, blur: 8, spread: 0, color: "rgba(0, 0, 0, .2)", inset: false }],
            outline: { width: 2, offset: 1, color: "blue" },
            effect: new BackgroundEffect({ blur: 20 })      // behind it, with its corners
        })

    It can't be changed : the same object is given to every canvas that looks
    like this.
*/
class JSBoxStyle : public ClassMapper<JSBoxStyle>
{
public:
    static JSBoxStyle *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static void RegisterObject(v8::Isolate *cx);

    const std::shared_ptr<const Graphics::BoxStyle> &style() const
    {
        return m_Style;
    }

private:
    std::shared_ptr<const Graphics::BoxStyle> m_Style;
};

} // namespace Binding
} // namespace Nidium

#endif
