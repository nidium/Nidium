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
#include "include/core/SkRefCnt.h"

class SkSurface;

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
    used as it is) in an IOSurface of the same size, which the compositor
    draws as the image of the canvas. A shader sees what it does with OpenGL
    (n_texture, n_Resolution, n_Padding, gl_FragCoord relative to the canvas),
    but for what is drawn out of the canvas, which isn't visible.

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

    /*
        Runs the program over |content|. |padding| is in pixels, as the size
        of the window.
    */
    sk_sp<SkImage> render(SkSurface *content, float padding, float windowWidth,
                          float windowHeight);

    ShaderLayer() = default;

private:
    bool link(const char *fragment[], int count);

    ANGLEContext *m_ANGLE     = nullptr;
    struct _Vertices *m_Grid  = nullptr;
    uint32_t m_Program        = 0;
    uint32_t m_Buffers[2]     = { 0, 0 };
    int m_IndexCount          = 0;

    /*
        What the last image was drawn from : the same content with the same
        program gives the same image
    */
    bool m_Dirty              = true;
    void *m_ContentTexture    = nullptr;
    uint32_t m_ContentVersion = 0;
    float m_Geometry[3]       = { -1, -1, -1 };

    struct
    {
        int32_t resolution    = -1;
        int32_t position      = -1;
        int32_t padding       = -1;
        int32_t modifierScale = -1;
    } m_Uniforms;
};

} // namespace Graphics
} // namespace Nidium

#endif
