/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSDocument.h"

#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>

#include "include/core/SkData.h"
#include "include/core/SkTypeface.h"

#include "Binding/JSUtils.h"

#include "Frontend/NML.h"
#include "Graphics/CanvasHandler.h"
#include "Graphics/FontFaces.h"
#include "Graphics/Image.h"
#include "Graphics/SkiaContext.h"
#include "Graphics/SkiaGPU.h"
#include "Binding/JSCanvas.h"
#include "Binding/JSCanvas2DContext.h"
#include "Binding/JSImageData.h"

using Nidium::Core::Path;
using Nidium::Core::Hash;
using Nidium::Core::PtrAutoDelete;
using Nidium::IO::Stream;
using Nidium::Graphics::Image;
using Nidium::Graphics::CanvasHandler;
using Nidium::Graphics::SkiaContext;
using Nidium::Frontend::Context;
using Nidium::Frontend::NML;
using Nidium::Interface::UIInterface;


namespace Nidium {
namespace Binding {


bool JSDocument::m_ShowFPS = false;


struct _nidium_document_restart_async
{
    UIInterface *ui;
    char *location;
};


static int nidium_document_restart(void *param)
{
    struct _nidium_document_restart_async *ndra
        = (struct _nidium_document_restart_async *)param;

    ndra->ui->restartApplication(ndra->location);

    free(ndra->location);
    free(ndra);

    return 0;
}


bool JSDocument::JS_run(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> location;
    if (!ConvertArgs(cx, args, 1, &location)) {
        return false;
    }

    UIInterface *NUI = Context::GetObject<Frontend::Context>(cx)->getUI();
    JSAutoByteString locationstr(cx, location);

    struct _nidium_document_restart_async *ndra
        = (struct _nidium_document_restart_async *)malloc(sizeof(*ndra));

    ndra->location = strdup(locationstr.ptr());
    ndra->ui       = NUI;

    ape_global *ape = NidiumJS::GetObject(cx)->m_Net;
    timer_dispatch_async(nidium_document_restart, ndra);

    return true;
}

/* The application is loaded again, by the next turn of the loop */
bool JSDocument::JS_reload(v8::Isolate *cx, JSCallArgs &args)
{
    Context::GetObject<Frontend::Context>(cx)->getUI()->askRefresh();

    return true;
}

bool JSDocument::JS_parseNML(v8::Isolate *cx, JSCallArgs &args)
{

    v8::Local<v8::String> str;
    if (!ConvertArgs(cx, args, 1, &str)) {
        return false;
    }

    JSAutoByteString cstr;
    cstr.encodeUtf8(cx, str);

    v8::Local<v8::Object> retObj = NML::BuildLST(cx, cstr.ptr());

    args.rval().setObjectOrNull(retObj);

    return true;
}

bool JSDocument::JS_addToRootCanvas(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Object> jsCanvas;

    CanvasHandler *handler = nullptr;
    JSCanvas *canvas       = nullptr;
    CanvasHandler *rootHandler
        = Context::GetObject<Frontend::Context>(cx)->getRootHandler();

    if (!ConvertArgs(cx, args, 1, &jsCanvas)) {
        return false;
    }

    if ((canvas = JSCanvas::GetInstance(jsCanvas)) == NULL) {
        JSUtils::ReportError(cx, "addToRootCanvas() First parameter is not a Canvas Object");
        return false;
    }

    if ((handler = canvas->getHandler()) == nullptr) {
        JSUtils::ReportError(cx, "Invalid operation");
        return false;
    }

    rootHandler->addChild(handler);
    rootHandler->computeLayoutPositions();

    return true;
}

bool JSDocument::JS_getCanvasById(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> str;
    if (!ConvertArgs(cx, args, 1, &str)) {
        return false;
    }

    JSAutoByteString cid(cx, str);
    CanvasHandler *elem
        = Context::GetObject<Frontend::Context>(cx)->getCanvasById(cid.ptr());
    /* Null too for a canvas the collector found dead and didn't delete yet */
    args.rval().setObjectOrNull(JSCanvas::LiveObject(elem));

    return true;
}

bool JSDocument::JS_getCanvasByIdx(v8::Isolate *cx, JSCallArgs &args)
{
    uint64_t idx;
    double asked;
    if (!NIDIUM_JS_QUIET(cx, JSUtils::ToNumber(cx, args.get(0), &asked))
        || !(asked >= 0 && asked < 9007199254740992.)
        || (idx = static_cast<uint64_t>(asked), false)) {
        args.rval().setNull();

        return true;
    }

    CanvasHandler *elem =
        Context::GetObject<Frontend::Context>(cx)->getCanvasByIdx(idx);

    /* Null too for a canvas the collector found dead and didn't delete yet */
    args.rval().setObjectOrNull(JSCanvas::LiveObject(elem));


    return true;
}

bool JSDocument::JS_getScreenData(v8::Isolate *cx, JSCallArgs &args)
{
    Context *nctx = Context::GetObject<Frontend::Context>(cx);
    /* What was read : the surface of the root canvas can have another size (the keyboard of a phone is open) */
    int width = 0, height = 0;
    uint8_t *fb = nctx->getUI()->readScreenPixel(&width, &height);

    if (fb == nullptr) {
        args.rval().setNull();
        return true;
    }

    v8::Local<v8::ArrayBuffer> buffer = JSUtils::NewArrayBuffer(cx, static_cast<size_t>(width) * height * 4);

    if (buffer.IsEmpty()) {
        return false;
    }

    v8::Local<v8::Object> arrBuffer = v8::Uint8ClampedArray::New(buffer, 0, buffer->ByteLength());

    v8::Local<v8::Value> widthVal = v8::Integer::New(cx, width);
    v8::Local<v8::Value> heightVal = v8::Integer::New(cx, height);

    {
        uint8_t * pixels = static_cast<uint8_t *>(JSUtils::ViewData(arrBuffer));
        memcpy(pixels, fb, buffer->ByteLength());
    }

    v8::Local<v8::Value> arVal = JSUtils::ObjectOrNullValue(cx, arrBuffer);

    v8::Local<v8::Object> dataObject = JSImageData::CreateObject(cx, new JSImageData());

    JSUtils::DefineProperty(cx, dataObject, "width", widthVal,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
    JSUtils::DefineProperty(cx, dataObject, "height", heightVal,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
    JSUtils::DefineProperty(cx, dataObject, "data", arVal,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    args.rval().setObjectOrNull(dataObject);

    return true;
}

bool JSDocument::JS_toDataArray(v8::Isolate *cx, JSCallArgs &args)
{
    int width, height;

    CanvasHandler *rootHandler = Context::GetObject<Frontend::Context>(cx)->getRootHandler();
    Canvas2DContext *context = static_cast<Canvas2DContext *>(rootHandler->getContext());

    Image *simg = Image::CreateFromSkImage(Graphics::ImageOfSurface(context->getSkiaContext()->getSurface().get()));
    if (!simg) {
        JSUtils::ReportWarning(cx, "Couldnt readback snapshot surface");
        args.rval().setNull();
        return true;            
    }

    sk_sp<SkData> data = simg->getPNG();
    delete simg;

    if (!data) {
        JSUtils::ReportWarning(cx, "Couldnt read PNG data from surface");
        args.rval().setNull();
        return true;
    }

    context->getSize(&width, &height);

    v8::Local<v8::Object> arrBuffer = v8::Uint8ClampedArray::New(v8::ArrayBuffer::New(cx, (data->size()) * 1), 0, data->size());
    v8::Local<v8::Value> widthVal = v8::Integer::New(cx, width);
    v8::Local<v8::Value> heightVal = v8::Integer::New(cx, height);

    {

        uint8_t * pixels = static_cast<uint8_t *>(JSUtils::ViewData(arrBuffer));
        memcpy(pixels, data->data(), data->size());
    }

    v8::Local<v8::Value> arVal = JSUtils::ObjectOrNullValue(cx, arrBuffer);

    v8::Local<v8::Object> dataObject = JSImageData::CreateObject(cx, new JSImageData());

    JSUtils::DefineProperty(cx, dataObject, "width", widthVal,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
    JSUtils::DefineProperty(cx, dataObject, "height", heightVal,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
    JSUtils::DefineProperty(cx, dataObject, "data", arVal,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    args.rval().setObjectOrNull(dataObject);

    return true;
}

bool JSDocument::JS_setPasteBuffer(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> str;
    if (!ConvertArgs(cx, args, 1, &str)) {
        return false;
    }

    JSAutoByteString text(cx, str);
    if (!text) {
        return false;
    }

    Context::GetObject<Frontend::Context>(cx)->getUI()->setClipboardText(
        text.ptr());

    return true;
}

bool JSDocument::JS_getPasteBuffer(v8::Isolate *cx, JSCallArgs &args)
{
    char *text = Context::GetObject<Frontend::Context>(cx)
                     ->getUI()
                     ->getClipboardText();

    if (text == NULL) {
        args.rval().setNull();
        return true;
    }

    v8::Local<v8::String> jret = JSUtils::NewStringWithEncoding(cx, text, strlen(text), "utf8");

    free(text);

    if (jret.IsEmpty()) {
        return false;
    }

    args.rval().setString(jret);

    return true;
}

v8::Local<v8::Object> JSDocument::JS_getFrameStats(v8::Isolate *cx)
{
    Context *nctx = Context::GetObject<Frontend::Context>(cx);
    v8::Local<v8::Object> stats = JSUtils::NewObject(cx);

    if (stats.IsEmpty()) {
        return {};
    }

    v8::Local<v8::Value> frames = v8::Number::New(cx, static_cast<double>(nctx->getFrameCount()));
    v8::Local<v8::Value> walked
        = v8::Number::New(cx, static_cast<double>(nctx->getWalkedFrameCount()));
    v8::Local<v8::Value> drawn = v8::Number::New(cx, static_cast<double>(nctx->getDrawnFrameCount()));
    v8::Local<v8::Value> partial = v8::Number::New(cx, static_cast<double>(nctx->getPartialFrameCount()));
    v8::Local<v8::Value> pixels = v8::Number::New(cx, static_cast<double>(nctx->getPixelsDrawn()));
    v8::Local<v8::Value> backdrops = v8::Number::New(cx, static_cast<double>(nctx->getBackdropCount()));
    v8::Local<v8::Value> moving = v8::Number::New(cx, static_cast<double>(nctx->getMovingCount()));
    v8::Local<v8::Value> kept
        = v8::Number::New(cx, static_cast<double>(nctx->getKeptCount()));
    v8::Local<v8::Value> mismatches = v8::Number::New(cx, static_cast<double>(nctx->getRedrawMismatches()));

    if (!JSUtils::SetProperty(cx, stats, "frames", frames)
        || !JSUtils::SetProperty(cx, stats, "walked", walked)
        || !JSUtils::SetProperty(cx, stats, "drawn", drawn)
        || !JSUtils::SetProperty(cx, stats, "partial", partial)
        || !JSUtils::SetProperty(cx, stats, "pixels", pixels)
        || !JSUtils::SetProperty(cx, stats, "backdrops", backdrops)
        || !JSUtils::SetProperty(cx, stats, "moving", moving)
        || !JSUtils::SetProperty(cx, stats, "kept", kept)
        || !JSUtils::SetProperty(cx, stats, "mismatches", mismatches)) {
        return {};
    }

    return stats;
}

bool JSDocument::JS_showFPS(v8::Isolate *cx, JSCallArgs &args)
{
    bool show         = false;

    if (!ConvertArgs(cx, args, 1, &show)) {
        return false;
    }

    JSDocument::m_ShowFPS = show;

    if (show) {
        Context::GetObject<Frontend::Context>(cx)->createDebugCanvas();
    }

    return true;
}


// todo destroy with Hash cleaner
bool JSDocument::loadFont(const char *path,
                          const char *name,
                          int weight,
                          NidiumFont::Style style)
{
    Stream *stream = Stream::Create(path);
    if (!stream) {
        return false;
    }

    PtrAutoDelete<Stream *> npad(stream);

    char *data;
    size_t len;

    if (!stream->getContentSync(&data, &len)) {
        return false;
    }

    sk_sp<SkTypeface> tf = SkiaContext::CreateTypeface(data, len);
    free(data);

    if (!tf) {
        return false;
    }

    NidiumFont *oldfont = m_Fonts.get(name);

    NidiumFont *newfont = new NidiumFont();
    newfont->m_Weight   = weight;
    newfont->m_Style    = style;
    newfont->m_Typeface = tf;

    newfont->m_Next = oldfont;

    m_Fonts.set(name, newfont);
    /* Also one of the fonts of the paragraphs */
    Graphics::FontFaces::Get()->add(tf, name);
    Context::GetObject<Frontend::Context>()->fontsChanged(name);

    return true;
}

bool JSDocument::JS_loadFont(v8::Isolate *cx, JSCallArgs &args)
{
    NIDIUM_JS_INIT_OPT();


    v8::Local<v8::Object> fontdef;
    if (!ConvertArgs(cx, args, 1, &fontdef)) {
        return false;
    }

    JSAutoByteString cfile, cname;

    NIDIUM_JS_GET_OPT_TYPE(fontdef, "file", String)
    {
        v8::Local<v8::String> file = __curopt.As<v8::String>();
        cfile.encodeUtf8(cx, file);
    }
    else
    {
        JSUtils::ReportError(cx, "Missing 'file' (string) value");
        return false;
    }

    NIDIUM_JS_GET_OPT_TYPE(fontdef, "name", String)
    {
        v8::Local<v8::String> name = __curopt.As<v8::String>();
        cname.encodeLatin1(cx, name);
    }
    else
    {
        JSUtils::ReportError(cx, "Missing 'name' (string) value");
        return false;
    }

    char *pTmp = cname.ptr();

    while (*pTmp != '\0') {
        *pTmp = tolower(*pTmp);
        pTmp++;
    }

    Path fpath(cfile.ptr());

    args.rval().setBoolean(this->loadFont(fpath.path(), cname.ptr()));

    return true;
}

sk_sp<SkTypeface> JSDocument::getFont(const char *name)
{
    char *pTmp = strdup(name);

    for (int i = 0; name[i] != '\0'; i++) {
        pTmp[i] = tolower(name[i]);
    }

    NidiumFont *font = m_Fonts.get(pTmp);

    free(pTmp);

    if (font) {
        return font->m_Typeface;
    }

    /* One a stylesheet declares : asked for, and null until it's there */
    return Graphics::FontFaces::Get()->find(name);
}
// }}}

JSFunctionSpec *JSDocument::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSDocument, run, 1),
        CLASSMAPPER_FN(JSDocument, reload, 0),
        CLASSMAPPER_FN(JSDocument, showFPS, 1),
        CLASSMAPPER_FN(JSDocument, setPasteBuffer, 1),
        CLASSMAPPER_FN(JSDocument, getPasteBuffer, 0),
        CLASSMAPPER_FN(JSDocument, loadFont, 1),
        CLASSMAPPER_FN(JSDocument, getCanvasById, 1),
        CLASSMAPPER_FN(JSDocument, getCanvasByIdx, 1),
        CLASSMAPPER_FN(JSDocument, getScreenData, 0),
        CLASSMAPPER_FN_TYPED(JSDocument, getFrameStats),
        CLASSMAPPER_FN(JSDocument, toDataArray, 0),
        CLASSMAPPER_FN(JSDocument, parseNML, 1),
        CLASSMAPPER_FN(JSDocument, addToRootCanvas, 1),
        JS_FS_END
    };

    return funcs;
}


// {{{ Registration
v8::Local<v8::Object> JSDocument::RegisterObject(v8::Isolate *cx)
{
    JSDocument::ExposeClass(cx, "NidiumDocument");

    JSDocument *jdoc = new JSDocument();
    v8::Local<v8::Object> documentObj = JSDocument::CreateUniqueInstance(cx, jdoc, "document");

    return documentObj;
}
// }}}

} // namespace Binding
} // namespace Nidium
