/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/ShaderLayer.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>

#include <vector>

#include "include/core/SkSurface.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/gpu/ganesh/GrDirectContext.h"

#include "Core/Utils.h"
#include "Graphics/ANGLEContext.h"
#include "Graphics/CanvasContext.h"
#include "Graphics/NativeDevice.h"
#include "Graphics/SkiaContext.h"

#include <angle_entry_points.h>

/* As the GLState */
#define SHADER_LAYER_GRID_RESOLUTION 4
/* The room for the vertices out of the canvas grows by steps, in pixels */
#define SHADER_LAYER_OUTSET_STEP 64
/* The textures of Metal and of Direct3D : 16384 at most */
#define SHADER_LAYER_MAX_SIZE 16384

namespace Nidium {
namespace Graphics {

static const char *g_VertexShader
    = "attribute vec4 Position;\n"
      "attribute vec2 TexCoordIn;\n"
      "attribute vec2 Modifier;\n"
      "varying vec2 n_TexCoord;\n"
      "uniform vec2 u_modifierScale;\n"
      "uniform vec2 u_layerScale;\n"
      "uniform vec2 u_layerOffset;\n"
      "void main(void) {\n"
      "    vec2 inCanvas = Position.xy + Modifier * u_modifierScale;\n"
      "    gl_Position = vec4(inCanvas * u_layerScale + u_layerOffset, Position.zw);\n"
      "    n_TexCoord = TexCoordIn;\n"
      "}";

static const char *g_PassThroughFragment
    = "precision mediump float;\n"
      "uniform sampler2D n_texture;\n"
      "varying vec2 n_TexCoord;\n"
      "void main(void) {\n"
      "    gl_FragColor = texture2D(n_texture, n_TexCoord.xy);\n"
      "}";

/*
    What comes before the shader of the application, as with OpenGL : its
    main() is only called for the pixels inside the padding of the canvas,
    with a gl_FragCoord relative to it.
    GLES has no border for the textures : reading out of the canvas gives
    transparent pixels through _nm_texture2D().
*/
static const char *g_FragmentPrologue
    = "precision mediump float;\n"
      "uniform sampler2D n_texture;\n"
      "uniform vec2 n_Position;\n"
      "uniform vec2 n_Resolution;\n"
      "uniform float n_Padding;\n"
      "varying vec2 n_TexCoord;\n"
      "vec4 _nm_gl_FragCoord;\n"
      "bool _nm_outside(vec2 uv) {\n"
      "    return uv.x < 0. || uv.x > 1. || uv.y < 0. || uv.y > 1.;\n"
      "}\n"
      "vec4 _nm_texture2D(sampler2D s, vec2 uv) {\n"
      "    return _nm_outside(uv) ? vec4(0.) : texture2D(s, uv);\n"
      "}\n"
      "vec4 _nm_texture2D(sampler2D s, vec2 uv, float bias) {\n"
      "    return _nm_outside(uv) ? vec4(0.) : texture2D(s, uv, bias);\n"
      "}\n"
      "void user_redefined_main(void);\n"
      "void main(void) {\n"
      "_nm_gl_FragCoord = vec4(gl_FragCoord.x-n_Position.x-n_Padding, "
      "gl_FragCoord.y-n_Position.y-n_Padding, gl_FragCoord.wz);\n"
      "if (_nm_gl_FragCoord.x+n_Padding < n_Padding ||\n"
      "    _nm_gl_FragCoord.x > n_Resolution.x ||\n"
      "    _nm_gl_FragCoord.y+n_Padding < n_Padding ||\n"
      "    _nm_gl_FragCoord.y > n_Resolution.y) {\n"
      "     gl_FragColor = texture2D(n_texture, n_TexCoord.xy);\n"
      "} else {\n"
      "    user_redefined_main();\n"
      "}\n"
      "}\n"
      "#define main user_redefined_main\n"
      "#define gl_FragCoord _nm_gl_FragCoord\n"
      "#define texture2D _nm_texture2D\n";

static uint32_t Compile(uint32_t type, const char *sources[], int count)
{
    GLuint shader = GL_CreateShader(type);

    GL_ShaderSource(shader, count, sources, nullptr);
    GL_CompileShader(shader);

    GLint compiled = GL_FALSE;
    GL_GetShaderiv(shader, GL_COMPILE_STATUS, &compiled);

    if (!compiled) {
        char message[4096] = "";

        GL_GetShaderInfoLog(shader, sizeof(message), nullptr, message);
        ndm_logf(NDM_LOG_ERROR, "ShaderLayer", "Shader error : %s", message);
        GL_DeleteShader(shader);

        return 0;
    }

    return shader;
}

std::shared_ptr<ShaderLayer> ShaderLayer::Create()
{
    std::shared_ptr<ShaderLayer> layer = std::make_shared<ShaderLayer>();

    /* Resized by render() */
    layer->m_ANGLE = ANGLEContext::Create(1, 1, true);

    if (!layer->m_ANGLE || !layer->m_ANGLE->makeCurrent()) {
        return nullptr;
    }

    Vertices *grid = CanvasContext::BuildVerticesStripe(SHADER_LAYER_GRID_RESOLUTION);

    layer->m_Grid       = grid;
    layer->m_IndexCount = grid->nindices;

    /* GLES 2 : 16 bits indices */
    std::vector<uint16_t> indices(grid->indices, grid->indices + grid->nindices);

    GL_GenBuffers(2, layer->m_Buffers);

    GL_BindBuffer(GL_ARRAY_BUFFER, layer->m_Buffers[0]);
    GL_BufferData(GL_ARRAY_BUFFER, sizeof(Vertex) * grid->nvertices, grid->vertices,
                  GL_DYNAMIC_DRAW);

    GL_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, layer->m_Buffers[1]);
    GL_BufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint16_t) * indices.size(),
                  indices.data(), GL_STATIC_DRAW);

    /* The context draws nothing else : its state is set once */
    GL_EnableVertexAttribArray(CanvasContext::SH_ATTR_POSITION);
    GL_EnableVertexAttribArray(CanvasContext::SH_ATTR_TEXCOORD);
    GL_EnableVertexAttribArray(CanvasContext::SH_ATTR_MODIFIER);

    GL_VertexAttribPointer(CanvasContext::SH_ATTR_POSITION, 3, GL_FLOAT, GL_FALSE,
                           sizeof(Vertex), nullptr);
    GL_VertexAttribPointer(CanvasContext::SH_ATTR_TEXCOORD, 2, GL_FLOAT, GL_FALSE,
                           sizeof(Vertex),
                           reinterpret_cast<const void *>(offsetof(Vertex, TexCoord)));
    GL_VertexAttribPointer(CanvasContext::SH_ATTR_MODIFIER, 2, GL_FLOAT, GL_FALSE,
                           sizeof(Vertex),
                           reinterpret_cast<const void *>(offsetof(Vertex, Modifier)));

    GL_Disable(GL_BLEND);
    GL_Disable(GL_DEPTH_TEST);
    GL_Disable(GL_CULL_FACE);
    GL_ClearColor(0, 0, 0, 0);

    if (!layer->link(&g_PassThroughFragment, 1)) {
        return nullptr;
    }

    return layer;
}

ShaderLayer::~ShaderLayer()
{
    /* Its objects go with the context */
    delete m_ANGLE;

    if (m_Grid) {
        free(m_Grid->vertices);
        free(m_Grid->indices);
        free(m_Grid);
    }
}

bool ShaderLayer::makeCurrent()
{
    /* A uniform, the program or a vertex is about to change */
    m_Dirty = true;

    return m_ANGLE && m_ANGLE->makeCurrent();
}

bool ShaderLayer::link(const char *fragment[], int count)
{
    uint32_t vertexShader   = Compile(GL_VERTEX_SHADER, &g_VertexShader, 1);
    uint32_t fragmentShader = Compile(GL_FRAGMENT_SHADER, fragment, count);

    if (!vertexShader || !fragmentShader) {
        GL_DeleteShader(vertexShader);
        GL_DeleteShader(fragmentShader);

        return false;
    }

    GLuint program = GL_CreateProgram();

    GL_AttachShader(program, vertexShader);
    GL_AttachShader(program, fragmentShader);

    GL_BindAttribLocation(program, CanvasContext::SH_ATTR_POSITION, "Position");
    GL_BindAttribLocation(program, CanvasContext::SH_ATTR_TEXCOORD, "TexCoordIn");
    GL_BindAttribLocation(program, CanvasContext::SH_ATTR_MODIFIER, "Modifier");

    GL_LinkProgram(program);

    /* Kept by the program */
    GL_DeleteShader(vertexShader);
    GL_DeleteShader(fragmentShader);

    GLint linked = GL_FALSE;
    GL_GetProgramiv(program, GL_LINK_STATUS, &linked);

    if (!linked) {
        char message[1024] = "";

        GL_GetProgramInfoLog(program, sizeof(message), nullptr, message);
        ndm_logf(NDM_LOG_ERROR, "ShaderLayer", "Program error : %s", message);
        GL_DeleteProgram(program);

        return false;
    }

    if (m_Program) {
        GL_DeleteProgram(m_Program);
    }

    m_Program = program;

    /* The only one of the context : the uniforms can be set at any time */
    GL_UseProgram(program);

    m_Uniforms.resolution    = GL_GetUniformLocation(program, "n_Resolution");
    m_Uniforms.position      = GL_GetUniformLocation(program, "n_Position");
    m_Uniforms.padding       = GL_GetUniformLocation(program, "n_Padding");
    m_Uniforms.modifierScale = GL_GetUniformLocation(program, "u_modifierScale");
    m_Uniforms.layerScale    = GL_GetUniformLocation(program, "u_layerScale");
    m_Uniforms.layerOffset   = GL_GetUniformLocation(program, "u_layerOffset");

    return true;
}

bool ShaderLayer::setShader(const char *source)
{
    if (!this->makeCurrent()) {
        return false;
    }

    const char *sources[] = { g_FragmentPrologue, source };

    return this->link(sources, 2);
}

void ShaderLayer::setVertexDeformation(uint32_t vertex, float x, float y)
{
    if (!m_Grid || vertex >= m_Grid->nvertices || !this->makeCurrent()) {
        return;
    }

    float modifier[2] = { x, y };

    /* Kept to know where the vertices are, see updateOutsets() */
    m_Grid->vertices[vertex].Modifier[0] = x;
    m_Grid->vertices[vertex].Modifier[1] = y;

    GL_BindBuffer(GL_ARRAY_BUFFER, m_Buffers[0]);
    GL_BufferSubData(GL_ARRAY_BUFFER,
                     sizeof(Vertex) * vertex + offsetof(Vertex, Modifier),
                     sizeof(modifier), modifier);
}

void ShaderLayer::updateOutsets(int width, int height, float windowWidth,
                                float windowHeight)
{
    /*
        Where the vertices are, the canvas being -1..1 : a deformation is
        relative to the window (1 is half of it), as with OpenGL
    */
    float scaleX = windowWidth / width, scaleY = windowHeight / height;
    float minX = -1, maxX = 1, minY = -1, maxY = 1;

    for (uint32_t i = 0; i < m_Grid->nvertices; i++) {
        const Vertex &vertex = m_Grid->vertices[i];
        float x = vertex.Position[0] + vertex.Modifier[0] * scaleX;
        float y = vertex.Position[1] + vertex.Modifier[1] * scaleY;

        minX = nidium_min(minX, x);
        maxX = nidium_max(maxX, x);
        minY = nidium_min(minY, y);
        maxY = nidium_max(maxY, y);
    }

    /* In pixels. The y axis goes up */
    float needed[4] = { (-1 - minX) / 2 * width, (maxY - 1) / 2 * height,
                        (maxX - 1) / 2 * width, (-1 - minY) / 2 * height };

    if (needed[0] <= 0 && needed[1] <= 0 && needed[2] <= 0 && needed[3] <= 0) {
        /* Nothing out of the canvas (anymore) */
        m_Outsets[0] = m_Outsets[1] = m_Outsets[2] = m_Outsets[3] = 0;

        return;
    }

    for (int i = 0; i < 4; i++) {
        /* What is further than the size of the window isn't in it */
        bool horizontal = i == 0 || i == 2;
        float most = nidium_min(horizontal ? windowWidth : windowHeight,
                                (SHADER_LAYER_MAX_SIZE - (horizontal ? width : height)) / 2);
        int outset = static_cast<int>(ceilf(nidium_clamp(needed[i], 0.f, nidium_max(most, 0.f))));

        /*
            Vertices are moved at each frame : the IOSurface isn't created
            again each time, it only grows, and by steps
        */
        if (outset > m_Outsets[i]) {
            m_Outsets[i] = nidium_min(
                (outset + SHADER_LAYER_OUTSET_STEP - 1) / SHADER_LAYER_OUTSET_STEP
                    * SHADER_LAYER_OUTSET_STEP,
                static_cast<int>(nidium_max(most, 0.f)));
        }
    }
}

sk_sp<SkImage> ShaderLayer::render(SkSurface *content, float padding,
                                   float windowWidth, float windowHeight,
                                   SkIPoint *origin)
{
    SkiaGPU *gr = SkiaContext::GetGrContext();
#ifdef NIDIUM_GRAPHITE
    if (gr && content
        && (!m_Source || m_Source->width() != content->width() || m_Source->height() != content->height())) {
        m_Source         = NativeDevice::MakeSharedSurface(gr, content->width(), content->height(), &m_SourceTexture);
        m_ContentTexture = nullptr;
    }

    void *texture = m_Source ? m_SourceTexture : nullptr;
#else
    /* Also has Skia draw what the canvas still waits for */
    void *texture = NativeDevice::TextureOf(content);
#endif

    if (!gr || !texture || !m_Program) {
        return nullptr;
    }

    int width  = content->width();
    int height = content->height();

    bool sameGeometry = !m_Dirty && m_Geometry[0] == padding && m_Geometry[1] == windowWidth
                        && m_Geometry[2] == windowHeight;

    if (!sameGeometry) {
        this->updateOutsets(width, height, windowWidth, windowHeight);
    }

    /* The canvas and what is drawn around it */
    int layerWidth  = width + m_Outsets[0] + m_Outsets[2];
    int layerHeight = height + m_Outsets[1] + m_Outsets[3];

    origin->set(-m_Outsets[0], -m_Outsets[1]);

    /* Changes each time something is drawn on the canvas */
    uint32_t version = content->generationID();
    bool sameContent = texture == m_ContentTexture && version == m_ContentVersion;
    bool sameSize    = m_ANGLE->width() == layerWidth && m_ANGLE->height() == layerHeight;

    if (sameContent && sameSize && sameGeometry) {
        /* Nothing changed since the last frame : what was drawn is still right */
        return m_ANGLE->image();
    }

    /*
        ANGLE has its own queue of commands : the GPU has to run the ones of
        Skia that draw the canvas first. They were, if the content is the one
        of the last frame.
    */
#ifdef NIDIUM_GRAPHITE
    if (!sameContent) {
        SkCanvas *copy = m_Source->getCanvas();
        SkPaint paint;

        paint.setBlendMode(SkBlendMode::kSrc);
        copy->save();
        copy->translate(0, height);
        copy->scale(1, -1);
        copy->drawImage(ImageOfSurface(content), 0, 0, SkSamplingOptions(), &paint);
        copy->restore();
    }
#endif
    uint64_t drawn = sameContent ? 0 : NativeDevice::SignalWhenDrawn(gr, content);

    if (!m_ANGLE->makeCurrent()) {
        return nullptr;
    }

    if (!sameSize && !m_ANGLE->setSize(layerWidth, layerHeight)) {
        return nullptr;
    }

    m_DrawCount++;

    m_ContentTexture = texture;
    m_ContentVersion = version;
    m_Geometry[0]    = padding;
    m_Geometry[1]    = windowWidth;
    m_Geometry[2]    = windowHeight;
    m_Dirty          = false;

    if (drawn) {
        m_ANGLE->waitEvent(NativeDevice::Event(), drawn);
    }

    uint32_t source = m_ANGLE->wrapTexture(texture);

    if (!source) {
        return nullptr;
    }

    GL_BindFramebuffer(GL_FRAMEBUFFER, 0);
    GL_Viewport(0, 0, layerWidth, layerHeight);
    GL_Clear(GL_COLOR_BUFFER_BIT);

    GL_ActiveTexture(GL_TEXTURE0);
    GL_BindTexture(GL_TEXTURE_2D, source);
    GL_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    GL_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    GL_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    GL_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    if (m_Uniforms.resolution != -1) {
        GL_Uniform2f(m_Uniforms.resolution, width - padding * 2, height - padding * 2);
    }

    if (m_Uniforms.position != -1) {
        /* Where the canvas is in the framebuffer, from its bottom */
        GL_Uniform2f(m_Uniforms.position, m_Outsets[0], m_Outsets[3]);
    }

    if (m_Uniforms.padding != -1) {
        GL_Uniform1f(m_Uniforms.padding, padding);
    }

    if (m_Uniforms.modifierScale != -1) {
        /* The deformations are relative to the window, as with OpenGL */
        GL_Uniform2f(m_Uniforms.modifierScale, windowWidth / width, windowHeight / height);
    }

    /* The canvas is a part of the framebuffer : -1..1 of the canvas to the one of the layer */
    GL_Uniform2f(m_Uniforms.layerScale, static_cast<float>(width) / layerWidth,
                 static_cast<float>(height) / layerHeight);
    GL_Uniform2f(m_Uniforms.layerOffset,
                 (2.f * m_Outsets[0] + width) / layerWidth - 1,
                 (2.f * m_Outsets[3] + height) / layerHeight - 1);

    GL_BindBuffer(GL_ARRAY_BUFFER, m_Buffers[0]);
    GL_BindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_Buffers[1]);
    GL_DrawElements(GL_TRIANGLE_STRIP, m_IndexCount, GL_UNSIGNED_SHORT, nullptr);

    /* Scheduled before what Skia does next with the image */
    m_ANGLE->flush();

    return m_ANGLE->image();
}

} // namespace Graphics
} // namespace Nidium
