/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSWebGPUCanvas.h"

#include <math.h>


#include "Binding/JSGlobal.h"
#include "Binding/JSWebGPUGenerated.h"
#include "Graphics/CanvasHandler.h"
#include "Interface/FrameTrace.h"

using Nidium::Graphics::CanvasHandler;
using Nidium::Graphics::GPUSwapChain;
using namespace Nidium::Binding::WebGPU;

namespace Nidium {
namespace Binding {

JSGPUCanvasContext::JSGPUCanvasContext(CanvasHandler *handler, int width, int height)
    : Graphics::CanvasContext(handler)
{
    m_Mode = CONTEXT_WEBGPU;

    float ratio = this->getPixelRatio();

    m_Width  = nidium_max(static_cast<int>(width * ratio), 1);
    m_Height = nidium_max(static_cast<int>(height * ratio), 1);
    this->countPixels();
}

/* Its textures : the one drawn and the one shown, four bytes a pixel (CanvasContext::setPixelBytes()) */
void JSGPUCanvasContext::countPixels()
{
    this->setPixelBytes(static_cast<size_t>(m_Width)
                        * static_cast<size_t>(m_Height) * 8);
}

JSGPUCanvasContext::~JSGPUCanvasContext()
{
    delete m_SwapChain;
    delete m_Previous;
}

void JSGPUCanvasContext::jsTrace(JSTracer *trc)
{
    this->traceHandler(trc);

    TraceObject(trc, m_Device, "Device of a canvas");
    TraceObject(trc, m_Texture, "Current texture of a canvas");
}

void JSGPUCanvasContext::getSize(int *width, int *height) const
{
    if (width) *width = m_Width;
    if (height) *height = m_Height;
}

void JSGPUCanvasContext::setSize(float width, float height)
{
    float ratio = this->getPixelRatio();
    int w = nidium_max(static_cast<int>(ceilf(width * ratio - 0.001f)), 1);
    int h = nidium_max(static_cast<int>(ceilf(height * ratio - 0.001f)), 1);

    if (w == m_Width && h == m_Height) {
        return;
    }

    m_Width  = w;
    m_Height = h;
    this->countPixels();

    /* "Replace the drawing buffer" : the configuration stays, what was drawn is lost */
    if (m_SwapChain) {
        this->replaceSwapChain();
        Interface::FrameTrace::Count(Interface::FrameTrace::GPUResized);
    }
}

void JSGPUCanvasContext::expireTexture()
{
    /*
        The swap chain destroys the texture. Its JS object stays what it is :
        one of a destroyed texture, for who still has it.
    */
    m_Texture = nullptr;
}

void JSGPUCanvasContext::dropSwapChains()
{
    this->expireTexture();

    delete m_SwapChain;
    delete m_Previous;

    m_SwapChain = nullptr;
    m_Previous  = nullptr;
    m_Generation++;
}

/*
    The canvas of nidium gets its size from the layout, during the frame, after
    the application drew : what it drew is shown, at the size it had, until it
    draws something at the new one. Showing nothing meanwhile would be a
    frame without the canvas each time it's resized.
*/
void JSGPUCanvasContext::replaceSwapChain()
{
    GPUSwapChain::Config config = m_SwapChain->config();

    config.width  = m_Width;
    config.height = m_Height;

    m_SwapChain->present();
    this->expireTexture();

    if (m_SwapChain->version() > 0) {
        delete m_Previous;

        m_Previous           = m_SwapChain;
        m_PreviousGeneration = m_Generation;
    } else {
        /* Nothing was drawn at this size : what was shown before stays */
        delete m_SwapChain;
    }

    m_SwapChain = new GPUSwapChain(config);
    m_Generation++;
}

sk_sp<SkImage> JSGPUCanvasContext::composeImage(Composed *info)
{
    NIDIUM_PROFILE_SCOPE("WebGPU canvas: what it shows (composeImage)");

    sk_sp<SkImage> image;

    if (m_SwapChain) {
        if (m_SwapChain->present()) {
            this->expireTexture();
            Interface::FrameTrace::Count(Interface::FrameTrace::GPUImages);
        }

        if ((image = m_SwapChain->image())) {
            /* Something at the size it has now */
            delete m_Previous;
            m_Previous = nullptr;

            info->content = (m_Generation << 40) + m_SwapChain->version();
            Interface::FrameTrace::Count(Interface::FrameTrace::GPUShown);

            return image;
        }
    }

    if (m_Previous && (image = m_Previous->image())) {
        info->content = (m_PreviousGeneration << 40) + m_Previous->version();
        Interface::FrameTrace::Count(Interface::FrameTrace::GPUShownOld);

        return image;
    }

    Interface::FrameTrace::Count(Interface::FrameTrace::GPUShownNothing);

    /* Not configured, or nothing was drawn yet : nothing is shown */
    info->empty = true;

    return nullptr;
}

// {{{ JS
static const EnumName kAlphaModes[]   = { { "opaque", 0 }, { "premultiplied", 1 } };
static const EnumName kColorSpaces[]  = { { "display-p3", 1 }, { "srgb", 0 } };
static const EnumName kToneMappings[] = { { "extended", 1 }, { "standard", 0 } };

bool JSGPUCanvasContext::JS_configure(v8::Isolate *cx, JSCallArgs &args)
{
    Scratch s(cx, "GPUCanvasContext.configure");
    v8::Local<v8::Object> dict;
    v8::Local<v8::Value> v;
    GPUSwapChain::Config config;
    uint32_t alphaMode = 0, colorSpace = 0, toneMapping = 0;

    if (!ToDictionary(s, args.get(0), &dict, "configuration")) {
        return false;
    }

    if (dict.IsEmpty()) {
        return Required(s, "configuration");
    }

    /* In the order of the dictionary (GPUCanvasConfiguration) */
    if (!GetMember(s, dict, "device", &v)) {
        return false;
    }

    if (v->IsUndefined()) {
        return Required(s, "GPUCanvasConfiguration.device");
    }

    v8::Local<v8::Value> device = v;

    if (!ToHandle<JSGPUDevice>(s, v, &config.device, "GPUCanvasConfiguration.device", false)
        || !GetMember(s, dict, "format", &v)) {
        return false;
    }

    if (v->IsUndefined()) {
        return Required(s, "GPUCanvasConfiguration.format");
    }

    if (!ToEnum(s, v, &config.format, "GPUCanvasConfiguration.format")) {
        return false;
    }

    if (!GPUSwapChain::IsSupportedFormat(config.format)) {
        return Throw(s, "GPUCanvasConfiguration.format: a canvas can't have the '%s' format "
                        "(bgra8unorm, rgba8unorm or rgba16float)", FromEnum(config.format));
    }

    if (!GetMember(s, dict, "usage", &v)) {
        return false;
    }

    if (!v->IsUndefined()) {
        uint32_t usage = 0;

        if (!ToInt(s, v, &usage, "GPUCanvasConfiguration.usage", kEnforceRange)) {
            return false;
        }

        config.usage = usage;
    }

    if (!GetMember(s, dict, "viewFormats", &v)) {
        return false;
    }

    if (!v->IsUndefined()) {
        std::vector<v8::Local<v8::Value>> formats;

        if (!ToSequence(s, v, &formats, "GPUCanvasConfiguration.viewFormats")) {
            return false;
        }

        for (size_t i = 0; i < formats.size(); i++) {
            WGPUTextureFormat format;

            if (!ToEnum(s, formats[i], &format, "GPUCanvasConfiguration.viewFormats")) {
                return false;
            }

            config.viewFormats.push_back(format);
        }
    }

    if (!GetMember(s, dict, "colorSpace", &v)
        || (!v->IsUndefined()
            && !FindEnum(s, v, kColorSpaces, 2, &colorSpace, "GPUCanvasConfiguration.colorSpace",
                         "PredefinedColorSpace"))
        || !GetMember(s, dict, "toneMapping", &v)) {
        return false;
    }

    if (!v->IsNullOrUndefined()) {
        v8::Local<v8::Object> tone;

        if (!ToDictionary(s, v, &tone, "GPUCanvasConfiguration.toneMapping")
            || !GetMember(s, tone, "mode", &v)
            || (!v->IsUndefined()
                && !FindEnum(s, v, kToneMappings, 2, &toneMapping, "GPUCanvasToneMapping.mode",
                             "GPUCanvasToneMappingMode"))) {
            return false;
        }
    }

    if (!GetMember(s, dict, "alphaMode", &v)
        || (!v->IsUndefined()
            && !FindEnum(s, v, kAlphaModes, 2, &alphaMode, "GPUCanvasConfiguration.alphaMode",
                         "GPUCanvasAlphaMode"))) {
        return false;
    }

    config.instance = Events::Instance();
    config.opaque   = alphaMode == 0;
    config.width    = m_Width;
    config.height   = m_Height;

    /* What was configured before, its texture and what it shows are no more */
    this->dropSwapChains();

    m_SwapChain = new GPUSwapChain(config);

    m_Device = device.As<v8::Object>();
    /* Kept to be told : nothing is converted for a color space, nor shown out of the range of the display */
    m_ColorSpace  = colorSpace ? "display-p3" : "srgb";
    m_ToneMapping = toneMapping ? "extended" : "standard";

    return true;
}

bool JSGPUCanvasContext::JS_unconfigure(v8::Isolate *cx, JSCallArgs &args)
{
    this->dropSwapChains();

    m_Device = nullptr;

    return true;
}

bool JSGPUCanvasContext::JS_getConfiguration(v8::Isolate *cx, JSCallArgs &args)
{
    if (!m_SwapChain) {
        args.rval().setNull();
        return true;
    }

    const GPUSwapChain::Config &config = m_SwapChain->config();
    v8::Local<v8::Object> obj = JSUtils::NewObject(cx);
    v8::Local<v8::Object> tone = JSUtils::NewObject(cx);
    std::vector<v8::Local<v8::Value>> formats;
    v8::Local<v8::Value> v;

    if (obj.IsEmpty() || tone.IsEmpty()) {
        return false;
    }

    auto string = [&](v8::Local<v8::Object> target, const char *name, const char *text) {
        v8::Local<v8::String> str = JSUtils::NewString(cx, text);

        if (str.IsEmpty()) {
            return false;
        }

        v = str;

        return JSUtils::DefineProperty(cx, target, name, v, JSPROP_ENUMERATE);
    };

    v = JSUtils::ObjectOrNullValue(cx, m_Device);

    if (!JSUtils::DefineProperty(cx, obj, "device", v, JSPROP_ENUMERATE)
        || !string(obj, "format", FromEnum(config.format))
        || !JSUtils::DefineProperty(cx, obj, "usage", static_cast<uint32_t>(config.usage), JSPROP_ENUMERATE)) {
        return false;
    }

    for (WGPUTextureFormat format : config.viewFormats) {
        v8::Local<v8::String> str = JSUtils::NewString(cx, FromEnum(format));

        if (str.IsEmpty()) {
            return false;
        }

        formats.push_back(str);
    }

    v8::Local<v8::Object> list = JSUtils::NewArray(cx, formats);

    if (list.IsEmpty() || !JSUtils::DefineProperty(cx, obj, "viewFormats", list, JSPROP_ENUMERATE)
        || !string(obj, "colorSpace", m_ColorSpace.c_str())
        || !string(tone, "mode", m_ToneMapping.c_str())
        || !JSUtils::DefineProperty(cx, obj, "toneMapping", tone, JSPROP_ENUMERATE)
        || !string(obj, "alphaMode", config.opaque ? "opaque" : "premultiplied")) {
        return false;
    }

    args.rval().setObject(obj);

    return true;
}

bool JSGPUCanvasContext::JS_getCurrentTexture(v8::Isolate *cx, JSCallArgs &args)
{
    if (!m_SwapChain) {
        JSGlobal::ThrowDOMException(cx, "InvalidStateError",
                                    "GPUCanvasContext.getCurrentTexture: the context isn't configured");
        return false;
    }

    if (!m_Texture) {
        WGPUTexture texture = m_SwapChain->acquire();

        Interface::FrameTrace::Count(Interface::FrameTrace::GPUTextures);

        if (texture) {
            /* One for the JS object */
            wgpuTextureAddRef(texture);
        }

        v8::Local<v8::Object> obj = JSGPUTexture::New(cx, texture);

        if (obj.IsEmpty()) {
            return false;
        }

        m_Texture = obj;
    }

    args.rval().setObjectOrNull(m_Texture);

    return true;
}

bool JSGPUCanvasContext::JSGetter_canvas(v8::Isolate *cx, JSRval vp)
{
    vp.setObjectOrNull(m_Handler ? m_Handler->m_JsObj.get(cx) : v8::Local<v8::Object>());

    return true;
}

JSFunctionSpec *JSGPUCanvasContext::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSGPUCanvasContext, configure, 1),
        CLASSMAPPER_FN(JSGPUCanvasContext, unconfigure, 0),
        CLASSMAPPER_FN(JSGPUCanvasContext, getConfiguration, 0),
        CLASSMAPPER_FN(JSGPUCanvasContext, getCurrentTexture, 0),
        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSGPUCanvasContext::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(JSGPUCanvasContext, canvas),
        JS_PS_END
    };

    return props;
}

void JSGPUCanvasContext::RegisterObject(v8::Isolate *cx)
{
    JSGPUCanvasContext::ExposeClass(cx, "GPUCanvasContext");
}
// }}}

} // namespace Binding
} // namespace Nidium
