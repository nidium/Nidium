/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/CanvasContext.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#include <unordered_set>

#include "include/core/SkCanvas.h"

#include "Interface/SystemInterface.h"
#include "Core/Utils.h"

#include "Graphics/GLHeader.h"
#include "Graphics/SkiaContext.h"
#include "Binding/JSCanvas2DContext.h"

using Nidium::Interface::SystemInterface;
using Nidium::Frontend::Context;
using Nidium::Binding::Canvas2DContext;
using Nidium::Binding::NidiumJS;

namespace Nidium {
namespace Graphics {

char *CanvasContext::ProcessMultipleShader(const char *content[],
    int numcontent, shaderType type)
{
    ShHandle compiler = NULL;

    Frontend::Context *frontendContext
        = Context::GetObject<Frontend::Context>(NidiumJS::GetObject());

    /*
        Nothing when it's done already : with ANGLE for WebGL next to the OpenGL
        of the system, its contexts have the same translator, and end it when the
        last of their shaders goes
    */
    sh::Initialize();

    compiler = sh::ConstructCompiler((sh::GLenum)type, SH_WEBGL_SPEC,
                                   frontendContext->getShaderOutputVersion(),
                                   frontendContext->getShaderResources());

    if (compiler == NULL) {
        ndm_logf(NDM_LOG_ERROR, "CanvasContext", "Shader : Compiler not supported");
        return NULL;
    }

    ShCompileOptions options = {};

    options.objectCode          = true;
    options.limitCallStackDepth = true;
    options.initGLPosition      = true;

    if (!sh::Compile(compiler, content, numcontent, options)) {

        std::string log = sh::GetInfoLog(compiler);
        ndm_logf(NDM_LOG_ERROR, "CanvasContext", "Shader error : %s", log.c_str());

        sh::Destruct(compiler);

        return NULL;
    }

    std::string buffer = sh::GetObjectCode(compiler);

    sh::Destruct(compiler);

    return strdup(buffer.c_str());
}

char *CanvasContext::ProcessShader(const char *content, shaderType type)
{
    return ProcessMultipleShader(&content, 1, type);
}

uint32_t CanvasContext::CompileShader(const char *data[], int numdata, int type)
{
#ifdef NIDIUM_NO_OPENGL
    /* No OpenGL : a program is compiled by ANGLE (ShaderLayer) */
    return 0;
#else
    GLuint shaderHandle = glCreateShader(type);

    std::vector<int> lens;
    lens.resize(numdata);

    for (int i = 0; i < numdata; i++) {
        lens[i] = strlen(data[i]);
    }
    

    glShaderSource(shaderHandle, numdata, data, &lens[0]);
    glCompileShader(shaderHandle);

    GLint compileSuccess = GL_TRUE;

    glGetShaderiv(shaderHandle, GL_COMPILE_STATUS, &compileSuccess);

    if (compileSuccess == GL_FALSE) {
        GLchar messages[4096];
        int elen;

        glGetShaderInfoLog(shaderHandle, sizeof(messages), &elen, messages);
        if (glGetError() != GL_NO_ERROR) {
            return 0;
        }

        ndm_logf(NDM_LOG_ERROR, "CanvasContext", "Shader error %d : %s\n%s", elen, messages, data[0]);
        return 0;
    }

    return shaderHandle;
#endif
}

Vertices *CanvasContext::BuildVerticesStripe(int resolution)
{
    int x = resolution;
    int y = resolution;
    int t = 0;

    float xstep = 2. / (static_cast<float>(x) - 1.);
    float ystep = 2. / (static_cast<float>(y) - 1.);

    float txstep = 1. / (static_cast<float>(x) - 1.);
    float tystep = 1. / (static_cast<float>(y) - 1.);

    Vertices *info = static_cast<Vertices *>(malloc(sizeof(Vertices)));

    info->vertices = static_cast<Vertex *>(malloc(sizeof(Vertex) * x * y));

    info->nvertices = x * y;

    info->indices
        = static_cast<unsigned int *>(malloc((sizeof(int) * x * y) * 2));
    info->nindices = 0;

    Vertex *vert          = info->vertices;
    unsigned int *indices = info->indices;

    for (int i = 0; i < y; i++) {
        for (int j = 0; j < x; j++, t++) {
            /* TODO: Normalize using glAttributeVertex? */
            vert[t].Position[0] = -1. + (static_cast<float>(j) * xstep);
            vert[t].Position[1] = 1. - (static_cast<float>(i) * ystep);
            vert[t].Position[2] = 0.;

            // ndm_printf("Create vertex: %f %f", vert[t].Position[0],
            // vert[t].Position[1]);

            vert[t].TexCoord[0] = (static_cast<float>(j) * txstep);
            vert[t].TexCoord[1] = 1 - ((static_cast<float>(i) * tystep));

            vert[t].Modifier[0] = 0.;
            vert[t].Modifier[1] = 0.;
        }
    }

    int n        = 0;
    int colSteps = x * 2;
    int rowSteps = y - 1;
    int pos      = 0;
    int r, c;

    for (r = 0; r < rowSteps; r++) {
        for (c = 0; c < colSteps; c++, pos++) {
            int tc = c + r * colSteps;

            if (c == colSteps - 1) {
                indices[pos] = n;
            } else {
                indices[pos] = n;

                if (tc % 2 == 0) {
                    n += x;
                } else {
                    if (r % 2 == 0) {
                        n -= x - 1;
                    } else {
                        n -= x + 1;
                    }
                }
            }
        }
    }
    info->nindices = pos;
    return info;
}

void CanvasContext::resetGLContext()
{
#ifndef NIDIUM_NO_OPENGL
    if (m_GLState) {
        m_GLState->setActive();
    }
#endif
}

uint32_t CanvasContext::TranslateAndCompileShader(const char *content[],
    int numcontent, shaderType type)
{
    char *output = ProcessMultipleShader(content, numcontent, type);

    if (!output) {
        return 0;
    }

    uint32_t shader = CompileShader(const_cast<const char **>(&output), 1, type);

    free(output);

    return shader;
}

uint32_t CanvasContext::CreatePassThroughVertex()
{
    /* PassThrough Vertex shader */
    const char *vertex_s
        = "attribute vec4 Position;\n"
          "attribute vec2 TexCoordIn;\n"
          "attribute vec2 Modifier;\n"
          "varying vec2 n_TexCoord;\n"
          "uniform mat4 u_projectionMatrix;\n"
          "void main(void) {\n"
          "    gl_Position = u_projectionMatrix * Position + vec4(Modifier, "
          "0., 0.);\n"
          "    n_TexCoord = TexCoordIn;\n"
          "}";

    return TranslateAndCompileShader(&vertex_s, 1, SHADER_VERTEX);
}

uint32_t CanvasContext::CreatePassThroughFragment()
{
    const char *fragment_s
        = "precision mediump float;\n"
          "uniform sampler2D Texture;\n"
          "uniform float u_opacity;\n"
          "varying vec2 n_TexCoord;\n"
          "void main(void) {\n"
          "    gl_FragColor = texture2D(Texture, n_TexCoord.xy) * u_opacity;\n"
          "}";

    return TranslateAndCompileShader(&fragment_s, 1, SHADER_FRAGMENT);
}

uint32_t CanvasContext::CreatePassThroughProgram()
{
#ifdef NIDIUM_NO_OPENGL
    return 0;
#else
    uint32_t vertexshader   = CanvasContext::CreatePassThroughVertex();
    uint32_t fragmentshader = CanvasContext::CreatePassThroughFragment();

    if (vertexshader == 0 || fragmentshader == 0) {
        return 0;
    }

    GLuint programHandle = glCreateProgram();

    GLint linkSuccess;

    NIDIUM_GL_CALL_MAIN(AttachShader(programHandle, vertexshader));

    NIDIUM_GL_CALL_MAIN(AttachShader(programHandle, fragmentshader));

    /* The program keeps them */
    NIDIUM_GL_CALL_MAIN(DeleteShader(vertexshader));
    NIDIUM_GL_CALL_MAIN(DeleteShader(fragmentshader));

    NIDIUM_GL_CALL_MAIN(BindAttribLocation(
        programHandle, CanvasContext::SH_ATTR_POSITION,
        ShaderMappedName("Position").c_str()));

    NIDIUM_GL_CALL_MAIN(BindAttribLocation(
        programHandle, CanvasContext::SH_ATTR_TEXCOORD,
        ShaderMappedName("TexCoordIn").c_str()));

    NIDIUM_GL_CALL_MAIN(BindAttribLocation(
        programHandle, CanvasContext::SH_ATTR_MODIFIER,
        ShaderMappedName("Modifier").c_str()));

    NIDIUM_GL_CALL_MAIN(LinkProgram(programHandle));

    NIDIUM_GL_CALL_MAIN(
        GetProgramiv(programHandle, GL_LINK_STATUS, &linkSuccess));

    if (linkSuccess == GL_FALSE) {
        GLchar messages[256];
        glGetProgramInfoLog(programHandle, sizeof(messages), 0, &messages[0]);
        ndm_logf(NDM_LOG_ERROR, "CanvasContext", "createProgram error : %s", messages);
        return 0;
    }

    return programHandle;
#endif
}

/* Only the thread of the window makes them */
static std::unordered_set<CanvasContext *> &Contexts()
{
    static auto *contexts = new std::unordered_set<CanvasContext *>();

    return *contexts;
}

CanvasContext::CanvasContext(CanvasHandler *handler)
    : m_Mode(CONTEXT_2D), m_Handler(handler),
      m_PixelRatio(handler ? handler->getPixelRatio()
                           : SystemInterface::GetInstance()->backingStorePixelRatio()),
      m_GLState(NULL)
{
    Contexts().insert(this);
}

void CanvasContext::DeviceLost()
{
    for (CanvasContext *context : Contexts()) {
        context->deviceLost();
    }
}

void CanvasContext::PixelRatioChanged()
{
    for (CanvasContext *context : Contexts()) {
        /* The ones without a canvas are drawn in images : nothing of the display */
        if (context->m_Handler && context->m_Handler->getPixelRatio() != context->m_PixelRatio) {
            context->m_PixelRatio = context->m_Handler->getPixelRatio();
            context->m_Handler->setPropCoating(context->m_Handler->p_Coating);
            context->pixelRatioChanged();
            context->m_Handler->invalidate();
        }
    }
}

void CanvasContext::pixelRatioChanged()
{
    m_Handler->fitContext();
}

void CanvasContext::getComposedSize(int *width, int *height) const
{
    if (m_Handler && m_Handler->hasSurfaceSize()) {
        float ratio = SystemInterface::GetInstance()->backingStorePixelRatio();

        *width  = roundf(m_Handler->getComputedWidth() * ratio);
        *height = roundf(m_Handler->getComputedHeight() * ratio);

        return;
    }

    this->getSize(width, height);
}

void CanvasContext::setPixelBytes(size_t bytes)
{
    v8::Isolate *cx = v8::Isolate::TryGetCurrent();

    if (!cx || bytes == m_PixelBytes) {
        return;
    }

    m_PixelMemory.Update(cx, static_cast<int64_t>(bytes)
                                 - static_cast<int64_t>(m_PixelBytes));
    m_PixelBytes = bytes;
}

CanvasContext::~CanvasContext()
{
    Contexts().erase(this);

    if (m_PixelBytes) {
        if (v8::Isolate *cx = v8::Isolate::TryGetCurrent()) {
            m_PixelMemory.Decrease(cx, m_PixelBytes);
        }
    }

    /*
        The canvas and its context are two JS objects, finalized in any
        order and not always at the same time : the first one to go
        tells the other.
    */
    if (m_Handler && m_Handler->m_Context == this) {
        m_Handler->m_Context = nullptr;
    }

#ifndef NIDIUM_NO_OPENGL
    if (m_GLState) {
        m_GLState->destroy();
        m_GLState = NULL;
    }
#endif
}


void CanvasContext::traceHandler(JSTracer *trc)
{
    if (m_Handler) {
        m_Handler->m_JsObj.trace(trc);
    }
}

void CanvasContext::updateMatrix(
    float left, float top, float layerWidth, float layerHeight, GLState *glstate,
    const TransformScope *scope, float ratio)
{

    if (!m_GLState) {
        return;
    }

    float px = layerWidth,
          py = layerHeight;
    int w, h;

    /* The size in device pixels : the texture is stretched to it */
    this->getComposedSize(&w, &h);

    m_Transform.setIdentity();

    /*
        X position : -1 ----- 0 ------ 1

        The canvas is scalled to match its size relative to the window ratio.
        Scale to (e.g.) 0.5 will shift the left position from -1 to 0
        and the right position from 1 to 0 -- thus center the canvas.
        We therefore have to translate the canvas back to its original position
    */

    float ratioX  = (static_cast<float>(w)) / px,
          ratioY  = (static_cast<float>(h)) / py;
    float offsetX = -1. + ratioX, offsetY = 1 - ratioY;

    float ratioL = left / px;
    float ratioT = top / py;

    m_Transform.preTranslate(
        /*
          We multiply by two because we're using the left-to-windowSize
          percentage whereas the coordinate has a space from -1 to 1
          (percentage*2)
        */
        (offsetX) + ((ratioL) * 2.f),
        (offsetY) - ((ratioT) * 2.f), 0);

    m_Transform.preScale((ratioX), (ratioY), 1);

    if (scope) {
        /* It's in pixels, from the top of the window : there, transformed, and back */
        SkMatrix pixels = scope->toWindow;

        pixels.setTranslateX(pixels.getTranslateX() * ratio);
        pixels.setTranslateY(pixels.getTranslateY() * ratio);

        SkM44 fromPixels = SkM44::Translate(-1, 1), toPixels = SkM44::Scale(px / 2, -py / 2);

        fromPixels.preScale(2 / px, -2 / py);
        toPixels.preTranslate(1, -1);

        m_Transform = fromPixels * SkM44(pixels) * toPixels * m_Transform;
    }

    if (m_GLState->m_GLObjects.uniforms.u_projectionMatrix != -1) {
        GLfloat mat4[16];
        m_Transform.getColMajor(mat4);

        /*
            Execute the call on the specified (should be main) OpenGL context
        */
        NIDIUM_GL_CALL(
            glstate->getNidiumGLContext(),
            UniformMatrix4fv(m_GLState->m_GLObjects.uniforms.u_projectionMatrix,
                             1, GL_FALSE, mat4));
    } else {
        ndm_logf(NDM_LOG_ERROR, "CanvasContext", "No uniform found");
    }
}


void CanvasContext::setupShader(float opacity,
                                int width,
                                int height,
                                float left,
                                float top,
                                float wWidth,
                                float wHeight,
                                const TransformScope *scope)
{
    uint32_t program = this->getProgram();
    NIDIUM_GL_CALL_MAIN(UseProgram(program));

    float ratio = SystemInterface::GetInstance()->backingStorePixelRatio();

    if (program > 0) {
        if (m_GLState->m_GLObjects.uniforms.u_opacity != -1) {
            NIDIUM_GL_CALL_MAIN(
                Uniform1f(m_GLState->m_GLObjects.uniforms.u_opacity, opacity));
        }
        float padding = this->getHandler()->p_Coating * ratio;

        if (m_GLState->m_GLObjects.uniforms.u_resolution != -1)
            NIDIUM_GL_CALL_MAIN(
                Uniform2f(m_GLState->m_GLObjects.uniforms.u_resolution,
                          ((float)width) - (padding * 2), ((float)height) - (padding * 2)));
        if (m_GLState->m_GLObjects.uniforms.u_position != -1)
            NIDIUM_GL_CALL_MAIN(Uniform2f(
                m_GLState->m_GLObjects.uniforms.u_position, ratio * left,
                ratio * wHeight - ((float)height + ratio * top)));
        if (m_GLState->m_GLObjects.uniforms.u_padding != -1)
            NIDIUM_GL_CALL_MAIN(
                Uniform1f(m_GLState->m_GLObjects.uniforms.u_padding, padding));

        if (m_GLState->m_GLObjects.uniforms.u_untransform != -1) {
            SkMatrix back;

            if (scope && scope->toWindow.invert(&back)) {
                /* In pixels, from the bottom of the window */
                SkMatrix flip = SkMatrix::Translate(0, ratio * wHeight);

                flip.preScale(1, -1);
                back.setTranslateX(back.getTranslateX() * ratio);
                back.setTranslateY(back.getTranslateY() * ratio);
                back = SkMatrix::Concat(flip, SkMatrix::Concat(back, flip));
            }

            GLfloat mat3[9];

            for (int i = 0; i < 9; i++) {
                /* By columns */
                mat3[i] = back.get(i % 3 * 3 + i / 3);
            }

            NIDIUM_GL_CALL_MAIN(UniformMatrix3fv(m_GLState->m_GLObjects.uniforms.u_untransform, 1, GL_FALSE, mat3));
        }
    }
}

void CanvasContext::preComposeOn(Canvas2DContext *layer,
                                 float left,
                                 float top,
                                 double opacity,
                                 const TransformScope *scope,
                                 const Rect *rclip)
{
    bool revertScissor = false;
    float ratio        = SystemInterface::GetInstance()->backingStorePixelRatio();

    SkiaContext *skia = layer->getSkiaContext();
    SkISize layerSize = skia->getCanvas()->getBaseLayerSize();

    /*
        Activate alpha blending
    */
    NIDIUM_GL_CALL(layer->m_GLState->getNidiumGLContext(), Enable(GL_BLEND));
    NIDIUM_GL_CALL(layer->m_GLState->getNidiumGLContext(),
                   BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA));

    /*
        Setup clipping
    */
    if (rclip != NULL) {
        SkRect r = SkRect::MakeLTRB(rclip->m_fLeft * ratio, rclip->m_fTop * ratio,
                                    rclip->m_fRight * ratio,
                                    rclip->m_fBottom * ratio);

        if (scope) {
            /* The rectangle around it : OpenGL clips nothing that is turned */
            const SkRect around = scope->toWindow.mapRect(
                SkRect::MakeLTRB(rclip->m_fLeft, rclip->m_fTop, rclip->m_fRight, rclip->m_fBottom));

            r = SkRect::MakeLTRB(around.left() * ratio, around.top() * ratio, around.right() * ratio, around.bottom() * ratio);

            for (const TransformScope *cur = scope; cur; cur = cur->outer) {
                if (cur->clips) {
                    SkRect clip = SkRect::MakeLTRB(cur->clip.m_fLeft, cur->clip.m_fTop, cur->clip.m_fRight, cur->clip.m_fBottom);

                    if (cur->outer) {
                        clip = cur->outer->toWindow.mapRect(clip);
                    }

                    if (!r.intersect(SkRect::MakeLTRB(clip.left() * ratio, clip.top() * ratio, clip.right() * ratio,
                                                      clip.bottom() * ratio))) {
                        r.setEmpty();
                    }
                }
            }
        }

        NIDIUM_GL_CALL(layer->m_GLState->getNidiumGLContext(),
                       Enable(GL_SCISSOR_TEST));
        NIDIUM_GL_CALL(layer->m_GLState->getNidiumGLContext(),
                       Scissor(r.left(),
                               layerSize.height() - (r.top() + r.height()),
                               r.width(), r.height()));
        revertScissor = true;
    }

    this->flush();
    this->resetGLContext();

    int width, height;

    this->getSize(&width, &height);

    this->setupShader(static_cast<float>(opacity), width, height, left, top,
                      layer->getHandler()->getComputedWidth(),
                      layer->getHandler()->getComputedHeight(), scope);

    this->updateMatrix(left * ratio, top * ratio, layerSize.width(),
                       layerSize.height(), layer->m_GLState, scope, ratio);

    /*
        The shader of a 2D canvas reads nothing out of it. A WebGL canvas has
        no such shader, and one that is stretched (setSurfaceSize()) would
        fade on half a pixel of its surface along its sides.
    */
    layer->drawTexture(this->getTextureID(), m_Mode == CONTEXT_2D);

    if (revertScissor) {
        NIDIUM_GL_CALL(layer->m_GLState->getNidiumGLContext(),
                       Disable(GL_SCISSOR_TEST));
    }
}

bool CanvasContext::validateCurrentFBO()
{
    GLenum status;
    NIDIUM_GL_CALL_RET(m_GLState->getNidiumGLContext(),
                       CheckFramebufferStatus(GL_FRAMEBUFFER), status);

    switch (status) {
        // FIXME : GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE is not defined for OpenGLES2
        case GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE:
            ndm_logf(NDM_LOG_DEBUG, "CanvasContext", "fbo %x (incomplete multisample)", status);
            break;
        case GL_FRAMEBUFFER_COMPLETE:
            break;
        case GL_FRAMEBUFFER_UNSUPPORTED:
            ndm_log(NDM_LOG_WARN, "CanvasContext", "fbo unsupported");
            return false;
        default:
            ndm_logf(NDM_LOG_ERROR, "CanvasContext", "fbo fatal error %x", status);
            Core::Utils::Exit(1);
            return false;
    }

    return true;
}

/*
    TODO: implement
*/

} // namespace Graphics
} // namespace Nidium
