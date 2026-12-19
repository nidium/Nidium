/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jswebgpucanvas_h__
#define binding_jswebgpucanvas_h__

#include <string>

#include "Binding/ClassMapper.h"
#include "Graphics/CanvasContext.h"
#include "Graphics/GPUSwapChain.h"

namespace Nidium {
namespace Binding {

/*
    The "webgpu" context of a canvas : GPUCanvasContext. It doesn't draw :
    configure() ties the canvas to a device, getCurrentTexture() gives the
    texture of this device the next image of the canvas is drawn in, and what
    it has when the frame is composed is what the canvas shows
    (Graphics::GPUSwapChain). The texture is destroyed then, as the
    specification says : an application asks for the current one each time
    it draws.
*/
class JSGPUCanvasContext : public ClassMapper<JSGPUCanvasContext>, public Graphics::CanvasContext
{
public:
    /* |width|, |height| : logical pixels */
    JSGPUCanvasContext(Graphics::CanvasHandler *handler, int width, int height);
    virtual ~JSGPUCanvasContext();

    static void RegisterObject(v8::Isolate *cx);
    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    /* The context keeps its canvas alive, and the device it's configured with */
    void jsTrace(JSTracer *trc) override;

    v8::Local<v8::Object> getJSInstance() override
    {
        return this->getJSObject();
    }

    // {{{ CanvasContext
    void translate(double x, double y) override {}
    void setSize(float width, float height, bool redraw = true) override;
    /* Tells V8 what its textures take (CanvasContext::setPixelBytes()) */
    void countPixels();
    void setScale(double x, double y, double px = 1, double py = 1) override {}
    void clear(uint32_t color = 0x00000000) override {}
    void flush() override {}
    uint32_t getTextureID() const override
    {
        return 0;
    }
    void getSize(int *width, int *height) const override;
    sk_sp<SkImage> composeImage(Composed *info) override;
    // }}}

protected:
    NIDIUM_DECL_JSCALL(configure);
    NIDIUM_DECL_JSCALL(unconfigure);
    NIDIUM_DECL_JSCALL(getConfiguration);
    NIDIUM_DECL_JSCALL(getCurrentTexture);
    NIDIUM_DECL_JSGETTER(canvas);

private:
    /* The current texture can't be used anymore */
    void expireTexture();
    /* Other images, of the size the canvas has now */
    void replaceSwapChain();
    /* Nothing to draw in, nothing to show */
    void dropSwapChains();

    /* In pixels */
    int m_Width, m_Height;

    Graphics::GPUSwapChain *m_SwapChain = nullptr;
    /* The one of the size the canvas had, while it's what is shown (see replaceSwapChain()) */
    Graphics::GPUSwapChain *m_Previous = nullptr;
    uint64_t m_PreviousGeneration      = 0;
    /* What configure() was given, null when it isn't configured */
    JSHeap<v8::Object> m_Device;
    std::string m_ColorSpace, m_ToneMapping;
    /* The GPUTexture of the current texture of the swap chain */
    JSHeap<v8::Object> m_Texture;
    /* Counts the swap chains : with the one of the images, what identifies the pixels */
    uint64_t m_Generation = 1;
};

} // namespace Binding
} // namespace Nidium

#endif
