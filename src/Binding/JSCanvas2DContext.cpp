/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>

#include "include/core/SkCanvas.h"
#include <memory>

#include "Binding/JSCanvas2DContext.h"
#include "Binding/JSImageData.h"

#include "Interface/SystemInterface.h"

#include "Graphics/Image.h"
#include "Graphics/Gradient.h"
#include "Graphics/GLHeader.h"
#include "Graphics/SkiaContext.h"
#include "Graphics/GLHeader.h"
#include "Binding/JSCanvas.h"
#include "Binding/JSDocument.h"
#include "Binding/JSImage.h"
#include "Binding/JSParagraph.h"

#ifdef NIDIUM_METAL
#include "Graphics/ShaderLayer.h"

#include <angle_entry_points.h>

/*
    The program of a canvas is the one of the context of its ShaderLayer,
    always in use there, with the names of the shader
*/
#define PROGRAM_GL(X)                             \
    do {                                          \
        if (m_Layer && m_Layer->makeCurrent()) {  \
            GL_##X;                               \
        }                                         \
    } while (false)
#define PROGRAM_GL_RET(X, RET)                    \
    do {                                          \
        if (m_Layer && m_Layer->makeCurrent()) {  \
            (RET) = GL_##X;                       \
        }                                         \
    } while (false)
#define PROGRAM_MAPPED_NAME(NAME) std::string(NAME)
#define PROGRAM_ORIGINAL_NAME(NAME) std::string(NAME)
#else
/* A program of the main OpenGL context, with the names the translator gave */
#define PROGRAM_GL(X)                           \
    do {                                        \
        AutoGLProgram autoProg(m_Program);      \
        NIDIUM_GL_CALL_MAIN(X);                 \
    } while (false)
#define PROGRAM_GL_RET(X, RET)                  \
    do {                                        \
        AutoGLProgram autoProg(m_Program);      \
        NIDIUM_GL_CALL_RET_MAIN(X, RET);        \
    } while (false)
#define PROGRAM_MAPPED_NAME(NAME) Graphics::ShaderMappedName(NAME)
#define PROGRAM_ORIGINAL_NAME(NAME) Graphics::ShaderOriginalName(NAME)
#endif

using namespace Nidium::Graphics;
using Nidium::Interface::UIInterface;

namespace Nidium {
namespace Binding {

static const char *getCoopFragmentShader();

#define NIDIUM_LOG_2D_CALL()
// {{{ AutoGLProgram
AutoGLProgram::AutoGLProgram(int32_t program)
    : m_Program(program)
{
    NIDIUM_GL_CALL_MAIN(GetIntegerv(GL_CURRENT_PROGRAM, &m_PreviousProgram));
    NIDIUM_GL_CALL_MAIN(UseProgram(m_Program));
}

AutoGLProgram::~AutoGLProgram()
{
    NIDIUM_GL_CALL_MAIN(UseProgram(m_PreviousProgram));
}
// }}}

// {{{ JSCanvasGLProgram
JSFunctionSpec *JSCanvasGLProgram::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSCanvasGLProgram, getUniformLocation, 1),
        CLASSMAPPER_FN(JSCanvasGLProgram, getActiveUniforms, 0),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform1i, 2),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform1f, 2),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform1iv, 2),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform2iv, 2),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform3iv, 2),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform4iv, 2),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform1fv, 2),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform2fv, 2),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform3fv, 2),
        CLASSMAPPER_FN(JSCanvasGLProgram, uniform4fv, 2),
        JS_FS_END
    };

    return funcs;
}

JSCanvasGLProgram::JSCanvasGLProgram(v8::Isolate *cx, int32_t program) :
    m_Program(program)
{
    JSCanvasGLProgram::CreateObject(cx, this);
}

bool JSCanvasGLProgram::JS_getUniformLocation(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> location;
    int ret;

    NIDIUM_LOG_2D_CALL();
    if (!ConvertArgs(cx, args, 1, &location)) {
        return false;
    }

    JSAutoByteString clocation(cx, location);
    ret = -1;
    PROGRAM_GL_RET(
        GetUniformLocation(m_Program, PROGRAM_MAPPED_NAME(clocation.ptr()).c_str()), ret);

    args.rval().setInt32(ret);

    return true;
}

bool JSCanvasGLProgram::JS_getActiveUniforms(v8::Isolate *cx, JSCallArgs &args)
{
    NIDIUM_LOG_2D_CALL();
    int nactives = 0;

    PROGRAM_GL(GetProgramiv(m_Program, GL_ACTIVE_UNIFORMS, &nactives));

    v8::Local<v8::Object> arr = JSUtils::NewArray(cx, nactives);
    args.rval().setObjectOrNull(arr);

    char name[512];
    for (int i = 0; i < nactives; i++) {
        int length = 0, size = 0;
        GLenum type = GL_ZERO;
        v8::Local<v8::Object> in = JSUtils::NewObject(cx);

        int location = -1;

        PROGRAM_GL(GetActiveUniform(m_Program, i, sizeof(name) - 1, &length, &size, &type,
                                    name));
        name[length] = '\0';
        PROGRAM_GL_RET(GetUniformLocation(m_Program, name), location);

        // |name| is the one of the translated shader
        std::string original = PROGRAM_ORIGINAL_NAME(name);
        v8::Local<v8::String> nameStr = JSUtils::NewStringLatin1(cx, original.c_str(), original.length());
        v8::Local<v8::Value> locationVal = v8::Integer::New(cx, location);
        v8::Local<v8::Value> inval = in;
        NIDIUM_JSOBJ_SET_PROP(in, "name", nameStr);
        NIDIUM_JSOBJ_SET_PROP(in, "location", locationVal);
        NIDIUM_JSOBJ_SET_PROP_INT(in, "type", type);

        JSUtils::SetElement(cx, arr, i, inval);
    }

    return true;
}

bool JSCanvasGLProgram::JS_uniform1i(v8::Isolate *cx, JSCallArgs &args)
{
    int location, val;

    NIDIUM_LOG_2D_CALL();
    if (!ConvertArgs(cx, args, 2, &location, &val)) {
        return false;
    }

    if (location == -1) {
        return true;
    }

    PROGRAM_GL(Uniform1i(location, val));

    return true;
}

bool JSCanvasGLProgram::JS_uniform1f(v8::Isolate *cx, JSCallArgs &args)
{
    int location;
    double val;

    NIDIUM_LOG_2D_CALL();
    if (!ConvertArgs(cx, args, 2, &location, &val)) {
        return false;
    }

    if (location == -1) {
        return true;
    }

    PROGRAM_GL(Uniform1f(location, (float)val));

    return true;
}

bool JSCanvasGLProgram::uniformXiv(v8::Isolate *cx, JSCallArgs &args, int nb)
{
    GLsizei length;
    GLint *carray;
    int location;
    bool isarray;

    NIDIUM_LOG_2D_CALL();
    v8::Local<v8::Object> array;
    if (!ConvertArgs(cx, args, 2, &location, &array)) {
        return false;
    }

    if (location == -1) {
        return true;
    }
    if (array->IsInt32Array()) {

        carray = (GLint *)static_cast<int32_t *>(JSUtils::ViewData(array));
        length = (GLsizei)array.As<v8::TypedArray>()->Length();
    } else if (JSUtils::IsArrayObject(cx, array, &isarray) && isarray) {

        v8::Local<v8::Object> tmp = JSUtils::NewTypedArrayFrom<v8::Int32Array>(cx, array);
        carray = (GLint *)static_cast<int32_t *>(JSUtils::ViewData(tmp));
        length = (GLsizei)tmp.As<v8::TypedArray>()->Length();
    } else {
        JSUtils::ReportError(cx, "Array is not a Int32 array");
        return false;
    }

    switch (nb) {
        case 1:
            PROGRAM_GL(Uniform1iv(location, length, carray));
            break;
        case 2:
            PROGRAM_GL(Uniform2iv(location, length / 2, carray));
            break;
        case 3:
            PROGRAM_GL(Uniform3iv(location, length / 3, carray));
            break;
        case 4:
            PROGRAM_GL(Uniform4iv(location, length / 4, carray));
            break;
        default:
            break;
    }

    return true;
}

bool JSCanvasGLProgram::uniformXfv(v8::Isolate *cx, JSCallArgs &args, int nb)
{
    GLsizei length;
    GLfloat *carray;
    int location;
    bool isarray;

    NIDIUM_LOG_2D_CALL();
    v8::Local<v8::Object> array;
    if (!ConvertArgs(cx, args, 2, &location, &array)) {
        return false;
    }

    if (location == -1) {
        return true;
    }

    if (array->IsFloat32Array()) {

        carray = (GLfloat *)static_cast<float *>(JSUtils::ViewData(array));
        length = (GLsizei)array.As<v8::TypedArray>()->Length();
    } else if (JSUtils::IsArrayObject(cx, array, &isarray) && isarray) {
        v8::Local<v8::Object> tmp = JSUtils::NewTypedArrayFrom<v8::Float32Array>(cx, array);


        carray = (GLfloat *)static_cast<float *>(JSUtils::ViewData(tmp));
        length = (GLsizei)tmp.As<v8::TypedArray>()->Length();
    } else {
        JSUtils::ReportError(cx, "Array is not a Float32 array");
        return false;
    }

    switch (nb) {
        case 1:
            PROGRAM_GL(Uniform1fv(location, length, carray));
            break;
        case 2:
            PROGRAM_GL(Uniform2fv(location, length / 2, carray));
            break;
        case 3:
            PROGRAM_GL(Uniform3fv(location, length / 3, carray));
            break;
        case 4:
            PROGRAM_GL(Uniform4fv(location, length / 4, carray));
            break;
    }

    return true;
}

bool JSCanvasGLProgram::JS_uniform1iv(v8::Isolate *cx, JSCallArgs &args)
{
    return this->uniformXiv(cx, args, 1);
}

bool JSCanvasGLProgram::JS_uniform2iv(v8::Isolate *cx, JSCallArgs &args)
{
    return this->uniformXiv(cx, args, 2);
}

bool JSCanvasGLProgram::JS_uniform3iv(v8::Isolate *cx, JSCallArgs &args)
{
    return this->uniformXiv(cx, args, 3);
}

bool JSCanvasGLProgram::JS_uniform4iv(v8::Isolate *cx, JSCallArgs &args)
{
    return this->uniformXiv(cx, args, 4);
}

bool JSCanvasGLProgram::JS_uniform1fv(v8::Isolate *cx, JSCallArgs &args)
{
    return this->uniformXfv(cx, args, 1);
}

bool JSCanvasGLProgram::JS_uniform2fv(v8::Isolate *cx, JSCallArgs &args)
{
    return this->uniformXfv(cx, args, 2);
}

bool JSCanvasGLProgram::JS_uniform3fv(v8::Isolate *cx, JSCallArgs &args)
{
    return this->uniformXfv(cx, args, 3);
}

bool JSCanvasGLProgram::JS_uniform4fv(v8::Isolate *cx, JSCallArgs &args)
{
    return this->uniformXfv(cx, args, 4);
}
// }}}

// {{{ Canvas2DContext
void Canvas2DContext::JS_onerror()
{
    NIDIUM_LOG_2D_CALL();

}

void Canvas2DContext::JS_fillRect(double x, double y, double width, double height, std::optional<double> rx, std::optional<double> ry)
{
    NIDIUM_LOG_2D_CALL();

    /* One radius is used for both axes */
    if (rx) {
        m_Skia->drawRect(x, y, width, height, *rx, ry.value_or(*rx), 0);
    } else {
        m_Skia->drawRect(x, y, width, height, 0);
    }
}

void Canvas2DContext::JS_strokeRect(double x, double y, double width, double height, std::optional<double> rx, std::optional<double> ry)
{
    NIDIUM_LOG_2D_CALL();

    if (rx) {
        m_Skia->drawRect(x, y, width, height, *rx, ry.value_or(*rx), 1);
    } else {
        m_Skia->drawRect(x, y, width, height, 1);
    }
}

void Canvas2DContext::JS_clearRect(double x, double y, double width, double height)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->clearRect(x, y, width, height);
}

bool Canvas2DContext::JS_breakText(v8::Isolate *cx, JSCallArgs &args)
{

    NIDIUM_LOG_2D_CALL();

#define SET_PROP(where, name, val)                        \
    JSUtils::DefineProperty(cx, where, (const char *)name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)
    double maxWidth;
    int length = 0;

    v8::Local<v8::String> str;
    if (!ConvertArgs(cx, args, 2, &str, &maxWidth)) {
        return false;
    }

    JSAutoByteString text;
    if (!text.encodeUtf8(cx, str)) {
        return false;
    }

    size_t len = strlen(text.ptr());

    if (len == 0) {
        args.rval().setNull();
        return true;
    }

    struct _Line *lines = new struct _Line[len];

    if (!lines) {
        JSUtils::ReportOutOfMemory(cx);
        return false;
    }

    memset(lines, 0, len * sizeof(struct _Line));

    SkScalar ret = m_Skia->breakText(text.ptr(), len, lines,
                                                   maxWidth, &length);
    v8::Local<v8::Object> alines = JSUtils::NewArray(cx, length);
    for (int i = 0; i < len && i < length; i++) {
        v8::Local<v8::String> str = JSUtils::NewString(
                    cx, lines[i].m_Line, lines[i].m_Len);
        v8::Local<v8::Value> val = v8::Local<v8::Value>(str);
        JSUtils::SetElement(cx, alines, i, val);
    }
    v8::Local<v8::Object> res = JSUtils::NewObject(cx);
    v8::Local<v8::Value> heightVal = v8::Number::New(cx, SkScalarToDouble(ret));
    v8::Local<v8::Value> linesVal = alines;
    SET_PROP(res, "height", heightVal);
    SET_PROP(res, "lines", linesVal);

    args.rval().setObjectOrNull(res);

    delete[] lines;

    return true;
#undef SET_PROP
}

bool Canvas2DContext::JS_fillText(v8::Isolate *cx, JSCallArgs &args)
{
    double x, y, maxwidth;

    NIDIUM_LOG_2D_CALL();
    v8::Local<v8::String> str;
    if (!ConvertArgs(cx, args, 3, &str, &x, &y, &maxwidth)) {
        return false;
    }

    JSAutoByteString text;
    text.encodeUtf8(cx, str);

    m_Skia->drawText(text.ptr(), x, y);

    return true;
}

/* drawParagraph(paragraph, x, y) : the text as it was laid out, its top left corner at this point */
void Canvas2DContext::JS_drawParagraph(JSParagraph &paragraph, double x, double y)
{
    /* Backgrounds and lines under the letters */
    m_Skia->willDraw(1, false);
    paragraph.paragraph()->paint(m_Skia->getCanvas(), x, y);
}

bool Canvas2DContext::JS_strokeText(v8::Isolate *cx, JSCallArgs &args)
{
    double x, y, maxwidth;

    NIDIUM_LOG_2D_CALL();
    v8::Local<v8::String> str;
    if (!ConvertArgs(cx, args, 3, &str, &x, &y, &maxwidth)) {
        return false;
    }

    JSAutoByteString text;
    text.encodeUtf8(cx, str);

    m_Skia->drawText(text.ptr(), x, y, true);

    return true;
}

void Canvas2DContext::JS_shadow()
{
    // m_Skia->setShadow();
}

void Canvas2DContext::JS_beginPath()
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->beginPath();
}

void Canvas2DContext::JS_moveTo(double x, double y)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->moveTo(x, y);
}

void Canvas2DContext::JS_lineTo(double x, double y)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->lineTo(x, y);
}

void Canvas2DContext::JS_fill()
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->fill();
}

void Canvas2DContext::JS_stroke()
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->stroke();
}
void Canvas2DContext::JS_closePath()
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->closePath();
}

void Canvas2DContext::JS_clip()
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->clip();
}

void Canvas2DContext::JS_rect(double x, double y, double width, double height)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->rect(x, y, width, height);
}

void Canvas2DContext::JS_roundRect(double x, double y, double width, double height, std::optional<double> radius)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->roundRect(x, y, width, height, radius.value_or(0));
}

void Canvas2DContext::JS_boxShadow(v8::Isolate *cx, double x, double y, double width, double height, double radius,
                                   double offsetX, double offsetY, double blur, double spread,
                                   v8::Local<v8::String> color, std::optional<bool> inset)
{
    NIDIUM_LOG_2D_CALL();

    JSAutoByteString text(cx, color);

    if (!text.ptr()) {
        return;
    }

    m_Skia->drawBoxShadow(x, y, width, height, radius, offsetX, offsetY, blur, spread,
                          SkiaContext::ParseColor(text.ptr()), inset.value_or(false));
}

void Canvas2DContext::JS_boxBorders(v8::Isolate *cx, double x, double y, double width, double height, double radius,
                                    v8::Local<v8::Object> widths, v8::Local<v8::Object> colors)
{
    NIDIUM_LOG_2D_CALL();

    double lines[4];
    uint32_t paints[4];

    if (widths.IsEmpty() || colors.IsEmpty()) {
        return;
    }

    /* Top, right, bottom, left */
    for (uint32_t side = 0; side < 4; side++) {
        v8::Local<v8::Value> line, color;

        /* A typed native that returns nothing can't fail */
        if (!NIDIUM_JS_QUIET(cx, JSUtils::GetElement(cx, widths, side, &line)
                                     && JSUtils::ToNumber(cx, line, &lines[side])
                                     && JSUtils::GetElement(cx, colors, side, &color))) {
            return;
        }

        /* No color : nothing is drawn on this side */
        paints[side] = 0;

        if (color->IsString()) {
            v8::Local<v8::String> str = color.As<v8::String>();
            JSAutoByteString text(cx, str);

            if (!text.ptr()) {
                return;
            }

            paints[side] = SkiaContext::ParseColor(text.ptr());
        }
    }

    m_Skia->drawBoxBorders(x, y, width, height, radius, lines, paints);
}

void Canvas2DContext::JS_arc(double x, double y, double radius, double startAngle, double endAngle, std::optional<bool> CCW)
{
    NIDIUM_LOG_2D_CALL();

    m_Skia->arc(x, y, radius, startAngle, endAngle, CCW.value_or(false));
}

void Canvas2DContext::JS_arcTo(double x1, double y1, double x2, double y2, double radius)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->arcTo(x1, y1, x2, y2, radius);
}

void Canvas2DContext::JS_quadraticCurveTo(double cpx, double cpy, double x, double y)
{
    m_Skia->quadraticCurveTo(cpx, cpy, x, y);
}

void Canvas2DContext::JS_bezierCurveTo(double cpx, double cpy, double cpx2, double cpy2, double x, double y)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->bezierCurveTo(cpx, cpy, cpx2, cpy2, x, y);
}

void Canvas2DContext::JS_rotate(double angle)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->rotate(angle);
}

void Canvas2DContext::JS_scale(double x, double y)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->scale(x, y);
}

void Canvas2DContext::JS_translate(double x, double y)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->translate(x, y);
}

void Canvas2DContext::JS_transform(double scalex, double skewx, double skewy, double scaley, double translatex, double translatey, std::optional<double> rotate)
{
    NIDIUM_LOG_2D_CALL();

    m_Skia->transform(scalex, skewx, skewy, scaley, translatex, translatey, 0);

    if (rotate) {
        m_Skia->rotate(*rotate);
    }
}

void Canvas2DContext::JS_iTransform(double scalex, double skewx, double skewy, double scaley, double translatex, double translatey)
{
    NIDIUM_LOG_2D_CALL();
    m_Skia->itransform(scalex, skewx, skewy, scaley, translatex, translatey);
}

void Canvas2DContext::JS_setTransform(double scalex, double skewx, double skewy, double scaley, double translatex, double translatey)
{
    NIDIUM_LOG_2D_CALL();

    /* The context of a canvas that lost it has no canvas */
    float coating = m_Handler ? m_Handler->p_Coating : 0;

    m_Skia->transform(scalex, skewx, skewy, scaley,
                       translatex + coating,
                       translatey + coating, 1);
}

void Canvas2DContext::JS_save()
{
    NIDIUM_LOG_2D_CALL();
    /*
        TODO: limit? (avoid while(1) ctx.save())
    */
    this->pushNewState();
    m_Skia->save();
}

void Canvas2DContext::JS_restore()
{
    NIDIUM_LOG_2D_CALL();
    this->popState();
    m_Skia->restore();
}

bool Canvas2DContext::JS_createLinearGradient(v8::Isolate *cx, JSCallArgs &args)
{
    NIDIUM_LOG_2D_CALL();
    double x1, y1, x2, y2;

    if (!ConvertArgs(cx, args, 4, &x1, &y1, &x2, &y2)) {
        return false;
    }

    Gradient *gradient = new Gradient(x1, y1, x2, y2);
    v8::Local<v8::Object> linearObject = JSGradient::CreateObject(cx, new JSGradient(gradient));

    args.rval().setObjectOrNull(linearObject);

    return true;
}

bool Canvas2DContext::JS_getImageData(v8::Isolate *cx, JSCallArgs &args)
{
    int left, top, width, height;
    uint8_t *data;

    NIDIUM_LOG_2D_CALL();
    if (!ConvertArgs(cx, args, 4, &left, &top, &width, &height)) {
        return false;
    }

    if (width <= 0 || height <= 0) {
        JSUtils::ReportError(cx, "getImageData() invalid size %dx%d", width, height);
        return false;
    }

    v8::Local<v8::ArrayBuffer> pixels
        = JSUtils::NewArrayBuffer(cx, static_cast<size_t>(width) * height * 4);
    if (pixels.IsEmpty()) {
        return false;
    }

    v8::Local<v8::Object> arrBuffer
        = v8::Uint8ClampedArray::New(pixels, 0, pixels->ByteLength());
    if (arrBuffer.IsEmpty()) {
        return false;
    }

    {

        data = static_cast<uint8_t *>(JSUtils::ViewData(arrBuffer));
        m_Skia->readPixels(top, left, width, height, data);
    }
    v8::Local<v8::Value> widthVal = v8::Number::New(cx, width);
    v8::Local<v8::Value> heightVal = v8::Number::New(cx, height);
    v8::Local<v8::Value> arVal = arrBuffer;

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

/* TODO: Huge memory leak? */
bool Canvas2DContext::JS_putImageData(v8::Isolate *cx, JSCallArgs &args)
{
    int x, y;
    uint8_t *pixels;
    int32_t w, h;

    NIDIUM_LOG_2D_CALL();
    v8::Local<v8::Object> dataObject;
    if (!ConvertArgs(cx, args, 3, &dataObject, &x, &y)) {
        return false;
    }

    if (dataObject.IsEmpty() || !JSImageData::InstanceOf(dataObject)) {
        JSUtils::ReportError(cx, "First argument must be a imageData object");
        return false;
    }

    v8::Local<v8::Value> jdata;
    v8::Local<v8::Value> jwidth;
    v8::Local<v8::Value> jheight;
    if (!JSUtils::GetProperty(cx, dataObject, "data", &jdata)
        || !JSUtils::GetProperty(cx, dataObject, "width", &jwidth)
        || !JSUtils::GetProperty(cx, dataObject, "height", &jheight)
        || !JSUtils::ToInt32(cx, jwidth, &w) || !JSUtils::ToInt32(cx, jheight, &h)) {
        return false;
    }

    /*
        These are plain properties, a script can set them to anything :
        the array must hold the pixels of the size it claims.
    */
    size_t length = 0;
    if (!jdata->IsObject()
        || !jdata->IsUint8ClampedArray()
        || !JSUtils::GetBufferData(jdata, &pixels, &length)
        || w <= 0 || h <= 0
        || static_cast<uint64_t>(w) * static_cast<uint64_t>(h) * 4 > length) {
        JSUtils::ReportError(cx, "Invalid imageData object");
        return false;
    }

    m_Skia->drawPixels(pixels, w, h, x, y);

    return true;
}

/* TODO: clamp max size */
bool Canvas2DContext::JS_createImageData(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t x, y;

    NIDIUM_LOG_2D_CALL();
    if (!ConvertArgs(cx, args, 2, &x, &y)) {
        return false;
    }

    if (x == 0) {
        x = 1;
    }
    if (y == 0) {
        y = 1;
    }

    v8::Local<v8::ArrayBuffer> pixels
        = JSUtils::NewArrayBuffer(cx, static_cast<size_t>(x) * y * 4);
    if (pixels.IsEmpty()) {
        return false;
    }

    v8::Local<v8::Object> arrBuffer
        = v8::Uint8ClampedArray::New(pixels, 0, pixels->ByteLength());
    if (arrBuffer.IsEmpty()) {
        return false;
    }

    v8::Local<v8::Value> array = arrBuffer;
    v8::Local<v8::Value> width = v8::Number::New(cx, x);
    v8::Local<v8::Value> height = v8::Number::New(cx, y);

    v8::Local<v8::Object> dataObject = JSImageData::CreateObject(cx, new JSImageData());

    JSUtils::DefineProperty(cx, dataObject, "width", width,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
    JSUtils::DefineProperty(cx, dataObject, "height", height,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
    JSUtils::DefineProperty(cx, dataObject, "data", array,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);

    args.rval().setObjectOrNull(dataObject);

    return true;
}

bool Canvas2DContext::JS_createPattern(v8::Isolate *cx, JSCallArgs &args)
{
    NIDIUM_LOG_2D_CALL();

    v8::Local<v8::Object> jsimage;
    v8::Local<v8::String> mode;
    if (!ConvertArgs(cx, args, 2, &jsimage, &mode)) {
        return false;
    }

    if (!JSImage::InstanceOf(jsimage)) {
        JSUtils::ReportError(cx, "First parameter is not an Image");
        return false;
    }

    JSImage *img = JSImage::GetInstanceUnsafe(jsimage);

    JSCanvasPattern::PATTERN_MODE pmode = JSCanvasPattern::PATTERN_REPEAT;

    JSAutoByteString cmode(cx, mode);
    if (strcasecmp(cmode.ptr(), "repeat") == 0) {
        pmode = JSCanvasPattern::PATTERN_REPEAT;
    } else if (strcasecmp(cmode.ptr(), "no-repeat") == 0) {
        pmode = JSCanvasPattern::PATTERN_NOREPEAT;
    } else if (strcasecmp(cmode.ptr(), "repeat-x") == 0) {
        pmode = JSCanvasPattern::PATTERN_REPEAT_X;
    } else if (strcasecmp(cmode.ptr(), "repeat-y") == 0) {
        pmode = JSCanvasPattern::PATTERN_REPEAT_Y;
    } else if (strcasecmp(cmode.ptr(), "repeat-mirror") == 0) {
        pmode = JSCanvasPattern::PATTERN_REPEAT_MIRROR;
    }

    v8::Local<v8::Object> patternObject = JSCanvasPattern::CreateObject(cx, new JSCanvasPattern(img, pmode));

    /*
        The pattern object retains a reference to the JSImage object
    */
    JSUtils::SetSlot(patternObject, 0, img->getJSObject());

    args.rval().setObjectOrNull(patternObject);

    return true;
}

bool Canvas2DContext::JS_createRadialGradient(v8::Isolate *cx, JSCallArgs &args)
{
    double x1, y1, x2, y2, r1, r2;

    NIDIUM_LOG_2D_CALL();
    if (!ConvertArgs(cx, args, 6, &x1, &y1, &r1, &x2, &y2, &r2)) {
        return false;
    }

    Gradient *gradient = new Gradient(x1, y1, r1, x2, y2, r2);
    v8::Local<v8::Object> radialObject = JSGradient::CreateObject(cx, new JSGradient(gradient));

    args.rval().setObjectOrNull(radialObject);

    return true;
}

bool Canvas2DContext::JS_drawImage(v8::Isolate *cx, JSCallArgs &args)
{
    Image *image;
    double x, y, width, height;
    double sx, sy, swidth, sheight;
    /* The pixels of a unit of the source : a canvas counts in its own units, as what is drawn in it */
    double ratio  = 1;
    int need_free = 0;

    NIDIUM_LOG_2D_CALL();
    v8::Local<v8::Object> jsimage;
    if (args.length() == 9) {
        if (!ConvertArgs(cx, args, 9, &jsimage, &sx, &sy, &swidth, &sheight, &x, &y, &width, &height)) {
            return false;
        }
    } else {
        if (!ConvertArgs(cx, args, 3, &jsimage, &x, &y, &width, &height)) {
            return false;
        }
    }
    /* The image is a Canvas : what its context has now, 2D or WebGL */
    if (!jsimage.IsEmpty() && JSCanvas::InstanceOf(jsimage)) {
        CanvasContext *drawctx = JSCanvas::GetInstanceUnsafe(jsimage)->getHandler()->getContext();

        if (drawctx == NULL || (drawctx->getContextType() != CanvasContext::CONTEXT_2D
                                && drawctx->getContextType() != CanvasContext::CONTEXT_WEBGL)) {
            JSUtils::ReportError(cx, "Invalid image canvas (must be backed by a 2D or a WebGL context)");
            return false;
        }

        image = JSCanvas::Snapshot(drawctx);

        if (image == NULL) {
            /* Nothing to read : nothing to draw */
            return true;
        }

        ratio     = drawctx->getPixelRatio();
        need_free = 1;
    } else if (jsimage.IsEmpty() || !JSImage::InstanceOf(jsimage)
               || (image = JSImage::JSObjectToImage(jsimage)) == NULL) {

        JSUtils::ReportWarning(cx, "Invalid image given");
        return true;
    }

    switch (args.length()) {
        case 3:
            if (ratio == 1) {
                m_Skia->drawImage(image, x, y);
            } else {
                m_Skia->drawImage(image, x, y, image->getWidth() / ratio, image->getHeight() / ratio);
            }
            break;
        case 5:
            m_Skia->drawImage(image, x, y, width, height);
            break;
        case 9:
            m_Skia->drawImage(image, sx * ratio, sy * ratio, swidth * ratio, sheight * ratio, x, y, width,
                              height);
            break;
        default:
            break;
    }

    /* TODO: add cache (keep an SkBitmap for the canvas) */
    if (need_free) {
        delete image;
    }

    return true;
}

bool Canvas2DContext::JS_measureText(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> text;
#define OBJ_PROP(name, val)               \
    JSUtils::DefineProperty(cx, obj, name, val, \
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY)

    NIDIUM_LOG_2D_CALL();
    if (!ConvertArgs(cx, args, 1, &text)) {
        return false;
    }

    v8::Local<v8::Object> obj = JSUtils::NewObject(cx);

    JSAutoByteString ctext;
    ctext.encodeUtf8(cx, text);

    v8::Local<v8::Value> widthVal = v8::Number::New(cx, m_Skia->measureText(ctext.ptr(), strlen(ctext.ptr())));
    OBJ_PROP("width", widthVal);

    args.rval().setObjectOrNull(obj);

    return true;
}

bool Canvas2DContext::JS_isPointInPath(double x, double y)
{
    NIDIUM_LOG_2D_CALL();

    return m_Skia->SkPathContainsPoint(x, y);
}

/* TODO: return undefined if the path is invalid */
bool Canvas2DContext::JS_getPathBounds(v8::Isolate *cx, JSCallArgs &args)
{
#define OBJ_PROP(name, val)               \
    JSUtils::DefineProperty(cx, obj, name, val, \
                      JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY)
    double left = 0, right = 0, top = 0, bottom = 0;
    v8::Local<v8::Object> obj = JSUtils::NewObject(cx);

    NIDIUM_LOG_2D_CALL();
    m_Skia->getPathBounds(&left, &right, &top, &bottom);
    v8::Local<v8::Value> leftVal = v8::Number::New(cx, left);
    v8::Local<v8::Value> rightVal = v8::Number::New(cx, right);
    v8::Local<v8::Value> topVal = v8::Number::New(cx, top);
    v8::Local<v8::Value> bottomVal = v8::Number::New(cx, bottom);
    OBJ_PROP("left", leftVal);
    OBJ_PROP("right", rightVal);
    OBJ_PROP("top", topVal);
    OBJ_PROP("bottom", bottomVal);

    args.rval().setObject(obj);

    return true;
}

void Canvas2DContext::JS_detachFragmentShader()
{
    NIDIUM_LOG_2D_CALL();
    this->detachShader();
}

void Canvas2DContext::JS_setVertexOffset(uint32_t vertex, double x, double y)
{
    NIDIUM_LOG_2D_CALL();
    this->setVertexDeformation(vertex, x, y);
}

bool Canvas2DContext::JS_attachFragmentShader(v8::Isolate *cx, JSCallArgs &args)
{
    uint32_t program;

    NIDIUM_LOG_2D_CALL();
    v8::Local<v8::String> glsl;
    if (!ConvertArgs(cx, args, 1, &glsl)) {
        return false;
    }

    JSAutoByteString cglsl(cx, glsl);
    if ((program = this->attachShader(cglsl.ptr())) == 0) {
        JSUtils::ReportError(cx, "Failed to compile GLSL shader");
        return false;
    }

    JSCanvasGLProgram *glProgram = new JSCanvasGLProgram(cx, program);
#ifdef NIDIUM_METAL
    glProgram->m_Layer = m_ShaderLayer;
#endif
    v8::Local<v8::Object> canvasProgram = glProgram->getJSObject();

    args.rval().setObjectOrNull(canvasProgram);

    return true;
}

bool Canvas2DContext::JSSetter_imageSmoothingEnabled(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsBoolean()) {
        m_Skia->setSmooth(vp->IsTrue());
    }

    return true;
}

bool Canvas2DContext::JSSetter_shadowOffsetX(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        m_Skia->setShadowOffsetX(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool Canvas2DContext::JSSetter_shadowOffsetY(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        m_Skia->setShadowOffsetY(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool Canvas2DContext::JSSetter_shadowBlur(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        m_Skia->setShadowBlur(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool Canvas2DContext::JSSetter_shadowColor(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString color(cx, vpStr);
    m_Skia->setShadowColor(color.ptr());

    return true;
}

bool Canvas2DContext::JSSetter_fontSize(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        m_Skia->setFontSize(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool Canvas2DContext::JSSetter_fontStyle(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString style(cx, vpStr);
    m_Skia->setFontStyle(style.ptr());

    return true;
}

bool Canvas2DContext::JSSetter_fontSkew(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        m_Skia->setFontSkew(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool Canvas2DContext::JSSetter_textBaseline(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString baseline(cx, vpStr);
    m_Skia->textBaseline(baseline.ptr());

    return true;
}

bool Canvas2DContext::JSSetter_textAlign(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString align(cx, vpStr);
    m_Skia->textAlign(align.ptr());

    return true;
}

bool Canvas2DContext::JSSetter_fontFamily(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString font(cx, vpStr);
    m_Skia->setFontType(font.ptr(), JSDocument::GetInstanceSingleton());;

    return true;
}

bool Canvas2DContext::JSSetter_fontFile(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{

    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString font(cx, vpStr);

    if (!m_Skia->setFontFile(font.ptr())) {
        JSUtils::ReportError(cx, "Can't set font (invalid file)");

        return false;
    }

    return true;
}

bool Canvas2DContext::JSSetter_fillStyle(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    Canvas2DContextState *state = getCurrentState();

    if (vp->IsString()) {
        v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
        JSAutoByteString colorName(cx, vpStr);
        m_Skia->setFillColor(colorName.ptr());

        state->m_CurrentShader.reset();
    } else if (vp->IsObject() && JSGradient::InstanceOf(vp)) {

        m_Skia->setFillColor(JSGradient::GetInstanceUnsafe(
                JSUtils::ToObjectOrNull(vp))->getGradient());

        /* Since out obj doesn't store the actual value (JSPROP_SHARED),
           we implicitly store and root our pattern obj */
        state->m_CurrentShader = vp;

    } else if (vp->IsObject() && JSCanvasPattern::InstanceOf(vp)) {

        m_Skia->setFillColor(JSCanvasPattern::GetInstanceUnsafe(JSUtils::ToObjectOrNull(vp)));

        state->m_CurrentShader = vp;
    }

    /* Anything else changes nothing */
    return true;
}

bool Canvas2DContext::JSSetter_strokeStyle(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    Canvas2DContextState *state = getCurrentState();

    if (vp->IsString()) {
        v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
        JSAutoByteString colorName(cx, vpStr);
        m_Skia->setStrokeColor(colorName.ptr());

        state->m_CurrentStrokeShader.reset();

    } else if (vp->IsObject() && JSGradient::InstanceOf(vp)) {

        m_Skia->setStrokeColor(JSGradient::GetInstanceUnsafe(
                JSUtils::ToObjectOrNull(vp))->getGradient());

        /* Since out obj doesn't store the actual value (JSPROP_SHARED),
           we implicitly store and root our pattern obj */
        state->m_CurrentStrokeShader = vp;
    }

    return true;
}

bool Canvas2DContext::JSSetter_lineWidth(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        m_Skia->setLineWidth(vp.As<v8::Number>()->Value());
    }

    return true;
}

/*
    setLineDash(segments) : the lengths of the dashes and of the gaps of
    what is stroked, as in HTML : a list with a length that isn't a number
    or is negative changes nothing, an odd number of them is the list
    twice, none is a line.
*/
bool Canvas2DContext::JS_setLineDash(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Value> segments = args[0];
    std::vector<SkScalar> dash;
    bool isArray = false;

    args.rval().setUndefined();

    if (!segments->IsObject()) {
        JSUtils::ReportError(cx, "setLineDash() : a list of lengths is expected");
        return false;
    }

    v8::Local<v8::Object> list = segments.As<v8::Object>();
    uint32_t length = 0;

    if (!JSUtils::IsArrayObject(cx, list, &isArray) || !isArray
        || !JSUtils::GetArrayLength(cx, list, &length)) {
        if (!JSUtils::IsExceptionPending(cx)) {
            JSUtils::ReportError(cx, "setLineDash() : a list of lengths is expected");
        }
        return false;
    }

    for (uint32_t i = 0; i < length; i++) {
        v8::Local<v8::Value> item;
        double value;

        if (!JSUtils::GetElement(cx, list, i, &item) || !JSUtils::ToNumber(cx, item, &value)) {
            return false;
        }

        if (!std::isfinite(value) || value < 0) {
            return true;
        }

        dash.push_back(SkDoubleToScalar(value));
    }

    if (dash.size() % 2) {
        std::vector<SkScalar> once(dash);

        dash.insert(dash.end(), once.begin(), once.end());
    }

    m_Skia->setLineDash(dash);

    return true;
}

v8::Local<v8::Object> Canvas2DContext::JS_getLineDash(v8::Isolate *cx)
{
    const std::vector<SkScalar> &dash = m_Skia->getLineDash();
    std::vector<v8::Local<v8::Value>> items;

    for (SkScalar value : dash) {
        items.push_back(v8::Number::New(cx, SkScalarToDouble(value))); if (false) {
            return {};
        }
    }

    return JSUtils::NewArray(cx, items);
}

bool Canvas2DContext::JSSetter_lineDashOffset(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsNumber() && std::isfinite(vp.As<v8::Number>()->Value())) {
        m_Skia->setLineDashOffset(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool Canvas2DContext::JSGetter_lineDashOffset(v8::Isolate *cx,
    JSRval vp)
{
    vp.setDouble(m_Skia->getLineDashOffset());

    return true;
}

bool Canvas2DContext::JSSetter_miterLimit(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        m_Skia->setMiterLimit(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool Canvas2DContext::JSSetter_globalAlpha(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        m_Skia->setGlobalAlpha(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool Canvas2DContext::JSSetter_globalCompositeOperation(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString composite(cx, vpStr);
    m_Skia->setGlobalComposite(composite.ptr());

    return true;
}

bool Canvas2DContext::JSSetter_lineCap(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString lineCap(cx, vpStr);
    m_Skia->setLineCap(lineCap.ptr());

    return true;
}

bool Canvas2DContext::JSSetter_lineJoin(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);
    JSAutoByteString lineJoin(cx, vpStr);
    m_Skia->setLineJoin(lineJoin.ptr());

    return true;
}

bool Canvas2DContext::JSGetter_width(v8::Isolate *cx,
    JSRval vp)
{
    vp.setInt32(m_Skia->getWidth());

    return true;
}

bool Canvas2DContext::JSGetter_height(v8::Isolate *cx,
    JSRval vp)
{
    vp.setInt32(m_Skia->getHeight());

    return true;
}

bool Canvas2DContext::JSGetter_fillStyle(v8::Isolate *cx,
    JSRval vp)
{
    v8::Local<v8::Value> ret;
    uint32_t curColor;

    ret      = getCurrentState()->m_CurrentShader;
    curColor = m_Skia->getFillColor();

    /* Empty when it's a color */
    if (ret.IsEmpty() || ret->IsUndefined()) {
        char rgba_str[64];

        SkiaContext::GetStringColor(curColor, rgba_str);

        vp.setString(JSUtils::NewString(cx, rgba_str));
    } else {
        vp.set(ret);
    }

    return true;
}

bool Canvas2DContext::JSGetter_strokeStyle(v8::Isolate *cx,
    JSRval vp)
{
    v8::Local<v8::Value> ret;
    uint32_t curColor;

    ret      = getCurrentState()->m_CurrentStrokeShader;
    curColor = m_Skia->getStrokeColor();

    /* Empty when it's a color */
    if (ret.IsEmpty() || ret->IsUndefined()) {
        char rgba_str[64];

        SkiaContext::GetStringColor(curColor, rgba_str);

        vp.setString(JSUtils::NewString(cx, rgba_str));
    } else {
        vp.set(ret);
    }

    return true;
}

bool Canvas2DContext::JSGetter_lineWidth(v8::Isolate *cx,
    JSRval vp)
{
    vp.setDouble(m_Skia->getLineWidth());

    return true;
}

bool Canvas2DContext::JSGetter_miterLimit(v8::Isolate *cx,
    JSRval vp)
{
    vp.setDouble(m_Skia->getMiterLimit());

    return true;
}

bool Canvas2DContext::JSGetter_globalAlpha(v8::Isolate *cx,
    JSRval vp)
{
    vp.setDouble(m_Skia->getGlobalAlpha());

    return true;
}

bool Canvas2DContext::JSGetter_imageSmoothingEnabled(v8::Isolate *cx,
    JSRval vp)
{
    vp.setBoolean(!!m_Skia->getSmooth());

    return true;
}

bool Canvas2DContext::JSGetter_shadowOffsetX(v8::Isolate *cx,
    JSRval vp)
{
    vp.setDouble(m_Skia->getShadowOffsetX());

    return true;
}

bool Canvas2DContext::JSGetter_shadowOffsetY(v8::Isolate *cx,
    JSRval vp)
{
    vp.setDouble(m_Skia->getShadowOffsetY());

    return true;
}

bool Canvas2DContext::JSGetter_shadowBlur(v8::Isolate *cx,
    JSRval vp)
{
    vp.setDouble(m_Skia->getShadowBlur());

    return true;
}

bool Canvas2DContext::JSGetter_lineCap(v8::Isolate *cx,
    JSRval vp)
{
    vp.setString(JSUtils::NewString(cx, m_Skia->getLineCap()));

    return true;
}

bool Canvas2DContext::JSGetter_lineJoin(v8::Isolate *cx,
    JSRval vp)
{
    vp.setString(JSUtils::NewString(cx, m_Skia->getLineJoin()));

    return true;
}

bool Canvas2DContext::JSGetter_shadowColor(v8::Isolate *cx,
    JSRval vp)
{
    char rgba_str[64];

    SkiaContext::GetStringColor(m_Skia->getShadowColor(), rgba_str);

    vp.setString(JSUtils::NewString(cx, rgba_str));

    return true;
}

bool Canvas2DContext::JSGetter_globalCompositeOperation(v8::Isolate *cx,
    JSRval vp)
{
    vp.set(JSUtils::NewString(cx, m_Skia->getGlobalComposite()));

    return true;
}

bool Canvas2DContext::JSGetter_fontSize(v8::Isolate *cx,
    JSRval vp)
{
    JSUtils::ReportWarning(cx, "Not implemented");
    vp.setUndefined();

    return true;
}

bool Canvas2DContext::JSGetter_textAlign(v8::Isolate *cx,
    JSRval vp)
{
    v8::Local<v8::String> str = JSUtils::NewString(cx, m_Skia->getTextAlign());

    if (str.IsEmpty()) {
        return false;
    }

    vp.setString(str);

    return true;
}

/*
    fontText : a text, saved and restored with the rest of the state.
    The context doesn't read it : what the font is comes from fontSize,
    fontFamily and fontStyle. It's where the DOM keeps the "font" of CSS
    a context was given, after it set them from it (dom/html.js).
*/
bool Canvas2DContext::JSSetter_fontText(v8::Isolate *cx,
    v8::Local<v8::Value> vp)
{
    v8::Local<v8::String> vpStr = JSUtils::ToString(cx, vp);

    if (vpStr.IsEmpty()) {
        return false;
    }

    JSAutoByteString font;

    font.encodeUtf8(cx, vpStr);
    m_Skia->setFontText(font.ptr() ? font.ptr() : "");

    return true;
}

bool Canvas2DContext::JSGetter_fontText(v8::Isolate *cx,
    JSRval vp)
{
    const std::string &font = m_Skia->getFontText();
    v8::Local<v8::String> str = JSUtils::NewStringWithEncoding(cx, font.c_str(), font.length(), "utf8");

    if (str.IsEmpty()) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool Canvas2DContext::JSGetter_textBaseline(v8::Isolate *cx,
    JSRval vp)
{
    v8::Local<v8::String> str = JSUtils::NewString(cx, m_Skia->getTextBaseline());

    if (str.IsEmpty()) {
        return false;
    }

    vp.setString(str);

    return true;
}

bool Canvas2DContext::JSGetter_fontFamily(v8::Isolate *cx,
    JSRval vp)
{
    JSUtils::ReportWarning(cx, "Not implemented");
    vp.setUndefined();

    return true;
}

bool Canvas2DContext::JSGetter_fontStyle(v8::Isolate *cx,
    JSRval vp)
{
    JSUtils::ReportWarning(cx, "Not implemented");
    vp.setUndefined();

    return true;
}

bool Canvas2DContext::JSGetter_fontSkew(v8::Isolate *cx,
    JSRval vp)
{
    JSUtils::ReportWarning(cx, "Not implemented");
    vp.setUndefined();

    return true;
}

bool Canvas2DContext::JSGetter_fontFile(v8::Isolate *cx,
    JSRval vp)
{
    JSUtils::ReportWarning(cx, "Not implemented");
    vp.setUndefined();

    return true;
}

void Canvas2DContext::jsTrace(JSTracer *trc)
{
    this->traceHandler(trc);

    for (Canvas2DContextState *state = this->getCurrentState();
         state != NULL; state = state->m_Next) {

        /* Does this matter if we trace an UndefinedValue? */
        state->m_CurrentShader.trace(trc);
        state->m_CurrentStrokeShader.trace(trc);
    }
}

void Canvas2DContext::clear(uint32_t color)
{
    m_Skia->clear(color);
}

uint32_t Canvas2DContext::createProgram(const char *data)
{

    const char *shaders[] = {  getCoopFragmentShader(), data };

    uint32_t fragment = CanvasContext::TranslateAndCompileShader(
        shaders, 2, CanvasContext::SHADER_FRAGMENT);

    if (fragment == 0) {
        return 0;
    }

    uint32_t vertex = this->CreatePassThroughVertex();

    GLuint programHandle;

    GLContext *iface = m_GLState->getNidiumGLContext();

    NIDIUM_GL_CALL_RET(iface, CreateProgram(), programHandle);

    GLint linkSuccess;

    NIDIUM_GL_CALL(iface, AttachShader(programHandle, vertex));
    NIDIUM_GL_CALL(iface, AttachShader(programHandle, fragment));

    NIDIUM_GL_CALL(iface, BindAttribLocation(programHandle,
                                             CanvasContext::SH_ATTR_POSITION,
                                             Graphics::ShaderMappedName("Position").c_str()));

    NIDIUM_GL_CALL(iface, BindAttribLocation(programHandle,
                                             CanvasContext::SH_ATTR_TEXCOORD,
                                             Graphics::ShaderMappedName("TexCoordIn").c_str()));

    NIDIUM_GL_CALL(iface, LinkProgram(programHandle));

    NIDIUM_GL_CALL(
        iface, GetProgramiv(programHandle, GL_LINK_STATUS, &linkSuccess));
    if (linkSuccess == GL_FALSE) {
        GLchar messages[1024];
        NIDIUM_GL_CALL(iface, GetProgramInfoLog(programHandle, sizeof(messages),
                                                0, &messages[0]));
        ndm_logf(NDM_LOG_ERROR, "JSCanvas2DContext", "createProgram error : %s", messages);
        return 0;
    }

    return programHandle;
}

static const char *getCoopFragmentShader()
{
    return
        "precision mediump float;\n"
        "uniform sampler2D n_texture;\n"
        "uniform vec2 n_Position;\n"
        "uniform vec2 n_Resolution;\n"
        "uniform float u_opacity;\n"
        "uniform float n_Padding;\n"
        "varying vec2 n_TexCoord;\n"
        "vec4 _nm_gl_FragCoord;\n"
        "void user_redefined_main(void);\n"

        "void main(void) {\n"
        "_nm_gl_FragCoord = vec4(gl_FragCoord.x-n_Position.x-n_Padding, "
        "gl_FragCoord.y-n_Position.y-n_Padding, gl_FragCoord.zw);\n"

        "if (_nm_gl_FragCoord.x+n_Padding < n_Padding ||\n"
        "    _nm_gl_FragCoord.x > n_Resolution.x ||\n"
        "    _nm_gl_FragCoord.y+n_Padding < n_Padding ||\n"
        "    _nm_gl_FragCoord.y > n_Resolution.y) {\n"
        "     gl_FragColor = texture2D(n_texture, n_TexCoord.xy);\n"
        "} else {\n"
        "    user_redefined_main();\n"
        "}\n"
        "gl_FragColor = gl_FragColor * u_opacity;"
        "}\n#define main user_redefined_main\n"
        /* For the shader of the application, the pixels of its canvas, from its bottom left corner */
        "#define gl_FragCoord _nm_gl_FragCoord\n";
}

uint32_t Canvas2DContext::compileCoopFragmentShader(const char *glslversion)
{
    const char *shader = getCoopFragmentShader();

    return this->CompileShader(&shader, 1, GL_FRAGMENT_SHADER);
}

void Canvas2DContext::drawTexture(uint32_t textureID, bool border)
{
#ifndef NIDIUM_METAL
    NIDIUM_GL_CALL_MAIN(BindTexture(GL_TEXTURE_2D, textureID));
    /*
        Skia leaves the sampler it last drew with on the unit, and a sampler
        wins over the parameters of the texture : what a shader read out of
        its canvas depended on what was drawn before it. Put back after, Skia
        remembers what it bound.
    */
    GLint unit = GL_TEXTURE0, sampler = 0;

    NIDIUM_GL_CALL_MAIN(GetIntegerv(GL_ACTIVE_TEXTURE, &unit));
    NIDIUM_GL_CALL_MAIN(GetIntegerv(GL_SAMPLER_BINDING, &sampler));
    NIDIUM_GL_CALL_MAIN(BindSampler(unit - GL_TEXTURE0, 0));

    // FIXME : OpenGLES2 does not define GL_CLAMP_TO_BORDER
    GLint wrap = border ? GL_CLAMP_TO_BORDER : GL_CLAMP_TO_EDGE;

    NIDIUM_GL_CALL_MAIN(TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap));
    NIDIUM_GL_CALL_MAIN(TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap));

    /* Anti Aliasing */
    NIDIUM_GL_CALL_MAIN(
        TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    NIDIUM_GL_CALL_MAIN(
        TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));

    NIDIUM_GL_CALL_MAIN(DrawElements(GL_TRIANGLE_STRIP,
                                     m_GLState->m_GLObjects.vtx->nindices,
                                     GL_UNSIGNED_INT, 0));

    NIDIUM_GL_CALL_MAIN(BindTexture(GL_TEXTURE_2D, 0));
    NIDIUM_GL_CALL_MAIN(BindSampler(unit - GL_TEXTURE0, sampler));

    /* Unbind vertex array bound by resetGLContext() */
    NIDIUM_GL_CALL_MAIN(BindVertexArray(0));
#endif
}

sk_sp<SkPicture> Canvas2DContext::composePicture(double opacity, bool *flat)
{
    /* A shader or deformed vertices need the texture of a surface */
    if (this->hasProgram()) {
        m_Skia->useSurface();

        return nullptr;
    }

    sk_sp<SkPicture> picture = m_Skia->picture();

    *flat = !m_Skia->record().needsLayer();

    if (picture && m_Skia->record().cache(opacity < 1.0)) {
        /* composeImage() has it */
        return nullptr;
    }

    return picture;
}

sk_sp<SkImage> Canvas2DContext::composeImage(Composed *info)
{
    sk_sp<SkImage> image;

#ifdef NIDIUM_METAL
    /* A shader or deformed vertices : the image is what the program draws */
    if (m_ShaderLayer) {
        Graphics::CanvasHandler *handler = this->getHandler();
        float ratio = Interface::SystemInterface::GetInstance()->backingStorePixelRatio();
        UIInterface *ui = Interface::__NidiumUI;

        image = m_ShaderLayer->render(m_Skia->getSurface().get(),
                                      handler ? handler->p_Coating * ratio : 0,
                                      ui->getWidth() * ratio, ui->getHeight() * ratio,
                                      &info->origin);
        /* The same as long as the program wasn't run again */
        info->content = m_ShaderLayer->drawCount();

        return image;
    }
#endif
    /* A shader or deformed vertices : drawn with the program of the canvas */
    if (this->hasOwnGLState()) {
        return nullptr;
    }

    if (m_Skia->isRecording()) {
        image = m_Skia->record().image();
    } else {
        /*
            Not a copy : the image shares the texture of the surface as long as
            nothing else is drawn on it, and the surface keeps it until then.
        */
        image = m_Skia->getSurface()->makeImageSnapshot();
    }

    /* The same image until something is drawn */
    info->content = image ? image->uniqueID() : 0;

    return image;
}

#ifdef NIDIUM_METAL
bool Canvas2DContext::useShaderLayer()
{
    if (!m_ShaderLayer) {
        m_ShaderLayer = Graphics::ShaderLayer::Create();
    }

    return m_ShaderLayer != nullptr;
}
#endif

uint32_t Canvas2DContext::attachShader(const char *string)
{
#ifdef NIDIUM_METAL
    /* No OpenGL : the program is run by ANGLE, see Graphics::ShaderLayer */
    if (!this->useShaderLayer() || !m_ShaderLayer->setShader(string)) {
        return 0;
    }

    return m_ShaderLayer->program();
#endif
    if (!m_GLState) {
        return 0;
    }

    uint32_t program = this->createProgram(string);

    if (program) {
        UIInterface *ui = m_GLState->getNidiumGLContext()->getUI();
        /* Destroy the old context (if it's not shared) */
        m_GLState->destroy();
        /* Create a new state without program */
        GLState *nstate = new GLState(ui, false);
        nstate->setShared(false);

        m_GLState = nstate;

        m_GLState->setProgram(program);

        GLContext *iface = m_GLState->getNidiumGLContext();

        NIDIUM_GL_CALL_RET(iface, GetUniformLocation(program, Graphics::ShaderMappedName("n_Resolution").c_str()),
                           m_GLState->m_GLObjects.uniforms.u_resolution);

        NIDIUM_GL_CALL_RET(iface, GetUniformLocation(program, Graphics::ShaderMappedName("n_Position").c_str()),
                           m_GLState->m_GLObjects.uniforms.u_position);

        NIDIUM_GL_CALL_RET(iface, GetUniformLocation(program, Graphics::ShaderMappedName("n_Padding").c_str()),
                           m_GLState->m_GLObjects.uniforms.u_padding);
    }

    return program;
}

void Canvas2DContext::detachShader()
{
}

void Canvas2DContext::setVertexDeformation(uint32_t vertex, float x, float y)
{
#ifdef NIDIUM_METAL
    if (this->useShaderLayer()) {
        m_ShaderLayer->setVertexDeformation(vertex, x, y);
    }

    return;
#endif
    GLState *state = m_GLState;

    if (!state) {
        return;
    }

    /*
        If the GL state is shared among other Canvas, create a new one
    */
    if (state->isShared()) {
        ndm_logf(NDM_LOG_INFO, "JScanvas2DContext", "New GL state created !");
        state = new GLState(m_GLState->getNidiumGLContext()->getUI());
        state->setShared(false);

        m_GLState = state;
    }

    state->setVertexDeformation(vertex, x, y);
}

uint32_t Canvas2DContext::getTextureID() const
{
    return m_Skia->getOpenGLTextureId();
}

void Canvas2DContext::flush()
{
    m_Skia->flush();
}

void Canvas2DContext::getSize(int *width, int *height) const
{
    SkISize size = m_Skia->getCanvas()->getBaseLayerSize();

    *width  = size.width();
    *height = size.height();
}

void Canvas2DContext::setSize(float width, float height, bool redraw)
{
    m_Skia->setSize(width, height, redraw);
    this->countPixels();
}

/* What its surface takes (four bytes a pixel) : a recording has no surface */
void Canvas2DContext::countPixels()
{
    if (!m_Skia || m_Skia->isRecording()) {
        this->setPixelBytes(0);
        return;
    }

    this->setPixelBytes(static_cast<size_t>(m_Skia->getWidth())
                        * static_cast<size_t>(m_Skia->getHeight()) * 4);
}

void Canvas2DContext::translate(double x, double y)
{
    m_Skia->getCanvas()->translate(SkDoubleToScalar(x), SkDoubleToScalar(y));
}

Canvas2DContext::Canvas2DContext(CanvasHandler *handler,
                                 v8::Isolate *cx,
                                 int width,
                                 int height,
                                 UIInterface *ui,
                                 bool ownSurface)
    : CanvasContext(handler), m_SetterDisabled(false), m_CurrentState(NULL)
{
    m_Mode = CONTEXT_2D;

    this->pushNewState();

    width = nidium_max(width, 1);
    height = nidium_max(height, 1);

    if (ownSurface) {
        m_Skia = SkiaContext::CreateWithTextureBackend(ui->getNidiumContext(), width, height,
                                                       this->getPixelRatio());
    } else {
        /* What is drawn is recorded, and drawn on the window at each frame */
        m_Skia = SkiaContext::CreateRecording(width, height, this->getPixelRatio());
    }

    if (!m_Skia) {
        return;
    }

    m_Skia->set2dContext(this);

    if (ownSurface) {
        /* Vertex buffers were unbound by parent constructor */
        m_Skia->resetGrBackendContext();
    }

    this->countPixels();
}

Canvas2DContext::Canvas2DContext(
    CanvasHandler *handler, int width, int height, UIInterface *ui, bool isGL)
    : CanvasContext(handler), m_SetterDisabled(false)
{
    m_Mode = CONTEXT_2D;

    width = nidium_max(width, 1);
    height = nidium_max(height, 1);

    if (isGL) {
        m_Skia = SkiaContext::CreateWithFBOBackend(ui->getNidiumContext(), width, height);
    } else {
        if (!ui) {
            ui = Interface::__NidiumUI;
        }
        m_Skia = SkiaContext::CreateWithTextureBackend(ui->getNidiumContext(), width, height);
    }

    if (!m_Skia) {
        return;
    }

    m_Skia->set2dContext(this);

    assert(m_Skia != nullptr);
    if (m_Skia == nullptr) {
        nlogf("ERROR");
    }
    /* Vertex buffers were unbound by parent constructor */
    m_Skia->resetGrBackendContext();

    this->countPixels();
}

void Canvas2DContext::setScale(double x, double y, double px, double py)
{
    m_Skia->scale(1. / px, 1. / py);

    m_Skia->scale(x, y);
}

void Canvas2DContext::markFrame(uint64_t frame)
{
    if (m_Skia) {
        m_Skia->mark(frame);
    }
}

void Canvas2DContext::contextIsGone()
{
    if (m_Handler) {
        m_Handler->contextLost();
    }
}

Canvas2DContext::~Canvas2DContext()
{
    delete m_Skia;

    while (m_CurrentState) {
        Canvas2DContextState *next = m_CurrentState->m_Next;

        delete m_CurrentState;
        m_CurrentState = next;
    }
}


// }}}

// {{{ JSGradient
bool JSGradient::JS_addColorStop(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> color;
    double position;

    NIDIUM_LOG_2D_CALL();
    if (!ConvertArgs(cx, args, 2, &position, &color)) {
        return false;
    }

    JSAutoByteString colorstr(cx, color);

    m_Gradient->addColorStop(position, colorstr.ptr());

    return true;
}
// }}}

// {{{ Registration
JSPropertySpec *Canvas2DContext::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(Canvas2DContext, fillStyle),
        CLASSMAPPER_PROP_GS(Canvas2DContext, strokeStyle),
        CLASSMAPPER_PROP_GS(Canvas2DContext, lineWidth),
        CLASSMAPPER_PROP_GS(Canvas2DContext, miterLimit),
        CLASSMAPPER_PROP_GS(Canvas2DContext, lineDashOffset),
        CLASSMAPPER_PROP_GS(Canvas2DContext, fontText),
        CLASSMAPPER_PROP_GS(Canvas2DContext, globalAlpha),
        CLASSMAPPER_PROP_GS(Canvas2DContext, globalCompositeOperation),
        CLASSMAPPER_PROP_GS(Canvas2DContext, fontSize),
        CLASSMAPPER_PROP_GS(Canvas2DContext, textAlign),
        CLASSMAPPER_PROP_GS(Canvas2DContext, textBaseline),
        CLASSMAPPER_PROP_GS(Canvas2DContext, fontFamily),
        CLASSMAPPER_PROP_GS(Canvas2DContext, fontStyle),
        CLASSMAPPER_PROP_GS(Canvas2DContext, fontSkew),
        CLASSMAPPER_PROP_GS(Canvas2DContext, fontFile),
        CLASSMAPPER_PROP_GS(Canvas2DContext, lineCap),
        CLASSMAPPER_PROP_GS(Canvas2DContext, lineJoin),
        CLASSMAPPER_PROP_GS(Canvas2DContext, shadowOffsetX),
        CLASSMAPPER_PROP_GS(Canvas2DContext, shadowOffsetY),
        CLASSMAPPER_PROP_GS(Canvas2DContext, shadowBlur),
        CLASSMAPPER_PROP_GS(Canvas2DContext, shadowColor),
        CLASSMAPPER_PROP_GS(Canvas2DContext, imageSmoothingEnabled),
        CLASSMAPPER_PROP_G(Canvas2DContext, width),
        CLASSMAPPER_PROP_G(Canvas2DContext, height),
        JS_PS_END
    };

    return props;
}

JSFunctionSpec *Canvas2DContext::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(Canvas2DContext, breakText, 2),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, shadow),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, onerror),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, fillRect),
        CLASSMAPPER_FN(Canvas2DContext, fillText, 3),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, drawParagraph),
        CLASSMAPPER_FN(Canvas2DContext, strokeText, 3),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, strokeRect),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, clearRect),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, beginPath),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, moveTo),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, lineTo),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, fill),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, stroke),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, closePath),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, clip),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, arc),
        CLASSMAPPER_FN(Canvas2DContext, setLineDash, 1),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, getLineDash),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, arcTo),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, rect),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, roundRect),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, boxShadow),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, boxBorders),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, quadraticCurveTo),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, bezierCurveTo),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, rotate),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, scale),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, save),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, restore),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, translate),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, transform),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, iTransform),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, setTransform),
        CLASSMAPPER_FN(Canvas2DContext, createLinearGradient, 4),
        CLASSMAPPER_FN(Canvas2DContext, createRadialGradient, 6),
        CLASSMAPPER_FN(Canvas2DContext, createImageData, 2),
        CLASSMAPPER_FN(Canvas2DContext, createPattern, 2),
        CLASSMAPPER_FN(Canvas2DContext, putImageData, 3),
        CLASSMAPPER_FN(Canvas2DContext, getImageData, 4),
        CLASSMAPPER_FN(Canvas2DContext, drawImage, 3),
        CLASSMAPPER_FN(Canvas2DContext, measureText, 1),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, isPointInPath),
        CLASSMAPPER_FN(Canvas2DContext, getPathBounds, 0),
        CLASSMAPPER_FN(Canvas2DContext, attachFragmentShader, 1),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, detachFragmentShader),
        CLASSMAPPER_FN_TYPED(Canvas2DContext, setVertexOffset),
        JS_FS_END
    };

    return funcs;
}

void Canvas2DContext::RegisterObject(v8::Isolate *cx)
{
    Canvas2DContext::ExposeClass(cx, "CanvasRenderingContext2D",
        0, kJSTracer_ExposeFlag);

    JSGradient::ExposeClass(cx, "CanvasGradient");

    JSCanvasGLProgram::ExposeClass(cx, "CanvasGLProgram");

    JSCanvasPattern::ExposeClass(cx, "CanvasPattern",
      NIDIUM_JSCLASS_HAS_SLOTS(1));
}
// }}}

} // namespace Binding
} // namespace Nidium
