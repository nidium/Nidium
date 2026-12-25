/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_shaderlayer_h__
#define graphics_shaderlayer_h__

#include <stdint.h>

#include <memory>

#include "include/core/SkImage.h"
#include "include/core/SkPoint.h"
#include "include/core/SkRefCnt.h"

#include "include/core/SkSurface.h"

namespace Nidium {
namespace Graphics {

class ANGLEContext;
struct _Vertices;

/*
    The shader (or the deformed vertices) of a 2D canvas in a build with
    NIDIUM_METAL, where there is no OpenGL : what the GLState and
    CanvasContext::preComposeOn() do with OpenGL.

    The program is a GLES one, run by ANGLE in a context of its own. At each
    frame it draws the content of the canvas (the texture of its Skia surface,
    used as it is) in an IOSurface, which the compositor draws as the image
    of the canvas. A shader sees what it does with OpenGL (n_texture,
    n_Resolution, n_Padding, gl_FragCoord relative to the canvas).

    The IOSurface has the size of the canvas, plus what the vertices moved
    out of it need on each side : the image then starts before the canvas.

    Shared by the context of the canvas and by the program object given to JS.
*/
class ShaderLayer
{
public:
    /* With a program that draws the canvas as it is. Null if ANGLE can't */
    static std::shared_ptr<ShaderLayer> Create();
    ~ShaderLayer();

    /* The fragment shader, in the GLSL of WebGL. The program is kept on error */
    bool setShader(const char *source);

    /* Moves a vertex of the grid the canvas is drawn with, see GLState */
    void setVertexDeformation(uint32_t vertex, float x, float y);

    /*
        Before any GL_Xxx() call about the program (the one in use) : what it
        draws may change
    */
    bool makeCurrent();

    uint32_t program() const
    {
        return m_Program;
    }

    /* Changes each time render() ran the program : its image is another one */
    uint64_t drawCount() const
    {
        return m_DrawCount;
    }

    /*
        Runs the program over |content|. |padding| is in pixels, as the size
        of the window. |origin| : where the image is, relative to the canvas
        (negative when vertices are out of it).
    */
    sk_sp<SkImage> render(SkSurface *content, float padding, float windowWidth,
                          float windowHeight, SkIPoint *origin);

    ShaderLayer() = default;

private:
    bool link(const char *fragment[], int count);
    /* Updates m_Outsets for a canvas of this size */
    void updateOutsets(int width, int height, float windowWidth, float windowHeight);

    ANGLEContext *m_ANGLE     = nullptr;
    struct _Vertices *m_Grid  = nullptr;
    uint32_t m_Program        = 0;
    uint32_t m_Buffers[2]     = { 0, 0 };
    int m_IndexCount          = 0;
    uint64_t m_DrawCount      = 0;

    /*
        What the last image was drawn from : the same content with the same
        program gives the same image
    */
    bool m_Dirty              = true;
    void *m_ContentTexture    = nullptr;
#ifdef NIDIUM_GRAPHITE
    /*
        A copy of the content, the bottom row first, in a texture ANGLE can have : Graphite doesn't give
        the one of a surface. m_SourceTexture is the one of m_Source.
    */
    sk_sp<SkSurface> m_Source;
    void *m_SourceTexture     = nullptr;
#endif
    uint32_t m_ContentVersion = 0;
    float m_Geometry[3]       = { -1, -1, -1 };

    /*
        Pixels around the canvas the deformed vertices draw in : left, top,
        right, bottom
    */
    int m_Outsets[4]          = { 0, 0, 0, 0 };

    struct
    {
        int32_t resolution    = -1;
        int32_t position      = -1;
        int32_t padding       = -1;
        int32_t modifierScale = -1;
        int32_t layerScale    = -1;
        int32_t layerOffset   = -1;
    } m_Uniforms;
};

} // namespace Graphics
} // namespace Nidium

#endif
