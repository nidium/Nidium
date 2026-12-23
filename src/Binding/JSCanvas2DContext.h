/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jscanvas2dcontext_h__
#define binding_jscanvas2dcontext_h__

#include <stdint.h>
#include <memory.h>

#include <memory>


#include "Graphics/CanvasContext.h"
#include "Graphics/Gradient.h"

#include "Binding/JSImage.h"
#include "Binding/ClassMapper.h"

class SkCanvas;

namespace Nidium {
namespace Interface {
class UIInterface;
}
namespace Graphics {
struct Rect;
class SkiaContext;
class CanvasHandler;
class ShaderLayer;
}
namespace Binding {

/*
    Create a new 2D context using SkiaContext.
    A new JSObject is created with Canvas2DContext as private
    The class is auto destroyed if no reference is retained to the JSObject

    i.e.
    foo = new Canvas2Context();
    foo->m_JsObj Must either be JS_AddObjectRoot'ed or given to the userland

    Don't manually delete the instance.
*/
class JSCanvas;
class JSImage;

/*
    The tracer is told to trace what this chain of states holds
*/
// {{{ Canvas2DContextState
struct Canvas2DContextState
{
    /* An empty shader is what undefined was */
    Canvas2DContextState() : m_Next(NULL)
    {
    }

    Canvas2DContextState(Canvas2DContextState *other)
        : m_CurrentShader(other->m_CurrentShader),
          m_CurrentStrokeShader(other->m_CurrentStrokeShader), m_Next(other)
    {
    }

    /* either pattern or gradient (mutual exlusive) */
    JSHeap<v8::Value> m_CurrentShader;
    JSHeap<v8::Value> m_CurrentStrokeShader;

    Canvas2DContextState *m_Next;
};
// }}}

// {{{ JSCanvasGLProgram
class AutoGLProgram
{
public:
    AutoGLProgram(int32_t program);
    ~AutoGLProgram();

private:
    int32_t m_Program;
    int32_t m_PreviousProgram;
};

class JSCanvasGLProgram : public ClassMapper<JSCanvasGLProgram>
{
public:
    JSCanvasGLProgram(v8::Isolate *cx, int32_t program);
    static JSFunctionSpec *ListMethods();

#ifdef NIDIUM_METAL
    /* What the program belongs to : it can outlive the context of its canvas */
    std::shared_ptr<Graphics::ShaderLayer> m_Layer;
#endif

protected:
    NIDIUM_DECL_JSCALL(getUniformLocation);
    NIDIUM_DECL_JSCALL(getActiveUniforms);
    NIDIUM_DECL_JSCALL(uniform1i);
    NIDIUM_DECL_JSCALL(uniform1f);
    NIDIUM_DECL_JSCALL(uniform1iv);
    NIDIUM_DECL_JSCALL(uniform2iv);
    NIDIUM_DECL_JSCALL(uniform3iv);
    NIDIUM_DECL_JSCALL(uniform4iv);
    NIDIUM_DECL_JSCALL(uniform1fv);
    NIDIUM_DECL_JSCALL(uniform2fv);
    NIDIUM_DECL_JSCALL(uniform3fv);
    NIDIUM_DECL_JSCALL(uniform4fv);
private:
    bool uniformXiv(v8::Isolate *cx, JSCallArgs &args, int nb);
    bool uniformXfv(v8::Isolate *cx, JSCallArgs &args, int nb);
    size_t m_Program;
};
// }}}

// {{{ Canvas2DContext
class Canvas2DContext : public ClassMapper<Canvas2DContext>,
                        public Graphics::CanvasContext
{
public:
    friend class JSCanvas;
    friend class Graphics::SkiaContext;

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    NIDIUM_DECL_JSTRACER();

    bool m_SetterDisabled;

    void markFrame(uint64_t frame) override;
    void clear(uint32_t color = 0x00000000) override;

    uint32_t getTextureID() const override;
    void flush() override;
    virtual void setSize(float width, float height, bool redraw = true) override;
    /* Tells V8 what its surface takes (CanvasContext::setPixelBytes()) */
    void countPixels();

    void translate(double x, double y) override;

    void getSize(int *width, int *height) const override;

    uint32_t attachShader(const char *string);
    /* Whether the canvas is drawn on the window by a program rather than as it is */
    bool hasProgram() const
    {
#ifdef NIDIUM_METAL
        return m_ShaderLayer != nullptr;
#else
        return this->hasOwnGLState();
#endif
    }
    void detachShader();

    void setVertexDeformation(uint32_t vertex, float x, float y);

    Graphics::SkiaContext *getSkiaContext() const
    {
        return m_Skia;
    }

    void setScale(double x, double y, double px = 1, double py = 1) override;

    uint32_t createProgram(const char *data);

    void drawTexture(uint32_t textureID, bool border);
    sk_sp<SkImage> composeImage(Composed *info) override;
    sk_sp<SkPicture> composePicture(double opacity, bool *flat) override;


    Canvas2DContextState *getCurrentState() const
    {
        return m_CurrentState;
    }
    void pushNewState()
    {
        Canvas2DContextState *state
            = m_CurrentState ? new Canvas2DContextState(m_CurrentState)
                             : new Canvas2DContextState();

        m_CurrentState = state;
    }

    void popState()
    {
        /*
            Can't be stateless
        */
        if (!m_CurrentState->m_Next) {
            return;
        }

        Canvas2DContextState *tmp = m_CurrentState->m_Next;

        delete m_CurrentState;

        m_CurrentState = tmp;
    }

    v8::Local<v8::Object> getJSInstance() override {
        return this->getJSObject();
    }

    static void RegisterObject(v8::Isolate *cx);

    Canvas2DContext(Graphics::CanvasHandler *handler,
                    int width,
                    int height,
                    Interface::UIInterface *ui,
                    bool isGL = true);

    /* Without surface of its own, the context records what is drawn */
    Canvas2DContext(Graphics::CanvasHandler *handler,
                    v8::Isolate *cx,
                    int width,
                    int height,
                    Interface::UIInterface *ui,
                    bool ownSurface = true);

    virtual ~Canvas2DContext();
protected:
    NIDIUM_DECL_JSCALL(breakText);
    void JS_shadow();
    void JS_onerror();
    void JS_fillRect(double x, double y, double width, double height, std::optional<double> rx, std::optional<double> ry);
    NIDIUM_DECL_JSCALL(fillText);
    void JS_drawParagraph(class JSParagraph &paragraph, double x, double y);
    NIDIUM_DECL_JSCALL(strokeText);
    void JS_strokeRect(double x, double y, double width, double height, std::optional<double> rx, std::optional<double> ry);
    void JS_clearRect(double x, double y, double width, double height);
    void JS_beginPath();
    void JS_moveTo(double x, double y);
    void JS_lineTo(double x, double y);
    void JS_fill();
    void JS_stroke();
    void JS_closePath();
    void JS_clip();
    void JS_arc(double x, double y, double radius, double startAngle, double endAngle, std::optional<bool> CCW);
    NIDIUM_DECL_JSCALL(setLineDash);
    v8::Local<v8::Object> JS_getLineDash(v8::Isolate *cx);
    void JS_arcTo(double x1, double y1, double x2, double y2, double radius);
    void JS_rect(double x, double y, double width, double height);
    void JS_roundRect(double x, double y, double width, double height, std::optional<double> radius);
    void JS_boxShadow(v8::Isolate *cx, double x, double y, double width, double height, double radius,
                      double offsetX, double offsetY, double blur, double spread, v8::Local<v8::String> color,
                      std::optional<bool> inset);
    void JS_boxBorders(v8::Isolate *cx, double x, double y, double width, double height, double radius,
                       v8::Local<v8::Object> widths, v8::Local<v8::Object> colors);
    void JS_quadraticCurveTo(double cpx, double cpy, double x, double y);
    void JS_bezierCurveTo(double cpx, double cpy, double cpx2, double cpy2, double x, double y);
    void JS_rotate(double angle);
    void JS_scale(double x, double y);
    void JS_save();
    void JS_restore();
    void JS_translate(double x, double y);
    void JS_transform(double scalex, double skewx, double skewy, double scaley, double translatex, double translatey, std::optional<double> rotate);
    void JS_iTransform(double scalex, double skewx, double skewy, double scaley, double translatex, double translatey);
    void JS_setTransform(double scalex, double skewx, double skewy, double scaley, double translatex, double translatey);
    NIDIUM_DECL_JSCALL(createLinearGradient);
    NIDIUM_DECL_JSCALL(createRadialGradient);
    NIDIUM_DECL_JSCALL(createImageData);
    NIDIUM_DECL_JSCALL(createPattern);
    NIDIUM_DECL_JSCALL(putImageData);
    NIDIUM_DECL_JSCALL(getImageData);
    NIDIUM_DECL_JSCALL(drawImage);
    NIDIUM_DECL_JSCALL(measureText);
    bool JS_isPointInPath(double x, double y);
    NIDIUM_DECL_JSCALL(getPathBounds);
    NIDIUM_DECL_JSCALL(attachFragmentShader);
    void JS_detachFragmentShader();
    void JS_setVertexOffset(uint32_t vertex, double x, double y);

    NIDIUM_DECL_JSGETTERSETTER(fillStyle);
    NIDIUM_DECL_JSGETTERSETTER(strokeStyle);
    NIDIUM_DECL_JSGETTERSETTER(lineWidth);
    NIDIUM_DECL_JSGETTERSETTER(miterLimit);
    NIDIUM_DECL_JSGETTERSETTER(lineDashOffset);
    NIDIUM_DECL_JSGETTERSETTER(fontText);
    NIDIUM_DECL_JSGETTERSETTER(globalAlpha);
    NIDIUM_DECL_JSGETTERSETTER(globalCompositeOperation);
    NIDIUM_DECL_JSGETTERSETTER(fontSize);
    NIDIUM_DECL_JSGETTERSETTER(textAlign);
    NIDIUM_DECL_JSGETTERSETTER(textBaseline);
    NIDIUM_DECL_JSGETTERSETTER(fontFamily);
    NIDIUM_DECL_JSGETTERSETTER(fontStyle);
    NIDIUM_DECL_JSGETTERSETTER(fontSkew);
    NIDIUM_DECL_JSGETTERSETTER(fontFile);
    NIDIUM_DECL_JSGETTERSETTER(lineCap);
    NIDIUM_DECL_JSGETTERSETTER(lineJoin);
    NIDIUM_DECL_JSGETTERSETTER(shadowOffsetX);
    NIDIUM_DECL_JSGETTERSETTER(shadowOffsetY);
    NIDIUM_DECL_JSGETTERSETTER(shadowBlur);
    NIDIUM_DECL_JSGETTERSETTER(shadowColor);
    NIDIUM_DECL_JSGETTERSETTER(imageSmoothingEnabled);
    NIDIUM_DECL_JSGETTER(width);
    NIDIUM_DECL_JSGETTER(height);

private:
    Graphics::SkiaContext *m_Skia;
#ifdef NIDIUM_METAL
    /* The shader or the deformed vertices of the canvas, if any */
    std::shared_ptr<Graphics::ShaderLayer> m_ShaderLayer;
    bool useShaderLayer();
#endif
    Canvas2DContextState *m_CurrentState = nullptr;
    bool m_CanBeRecycled = true;

    void contextIsGone();
    void initCopyTex();
    uint32_t compileCoopFragmentShader(const char *glslversion);
};
// }}}

// {{{ JSGradient
class JSGradient : public ClassMapper<JSGradient>
{
public:
    JSGradient(Graphics::Gradient *gradient) :
        m_Gradient(gradient){}

    virtual ~JSGradient() {
        delete m_Gradient;
    }

    static JSFunctionSpec *ListMethods() {
        static JSFunctionSpec funcs[] = {
            CLASSMAPPER_FN(JSGradient, addColorStop, 2),
            JS_FS_END
        };

        return funcs;
    }

    inline Graphics::Gradient *getGradient() const {
        return m_Gradient;
    }
protected:
    NIDIUM_DECL_JSCALL(addColorStop);
private:
    Graphics::Gradient *m_Gradient;
};
// }}}

// {{{ CanvasPattern
class JSCanvasPattern : public ClassMapper<JSCanvasPattern>
{
public:
    JSImage *m_JsImg;

    enum PATTERN_MODE
    {
        PATTERN_REPEAT,
        PATTERN_NOREPEAT,
        PATTERN_REPEAT_X,
        PATTERN_REPEAT_Y,
        PATTERN_REPEAT_MIRROR
    } m_Mode;

    JSCanvasPattern(JSImage *img, PATTERN_MODE repeat)
        : m_JsImg(img), m_Mode(repeat){};

    virtual ~JSCanvasPattern(){};

};
// }}}

} // namespace Binding
} // namespace Nidium

#endif
