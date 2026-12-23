/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/GLState.h"

#include <stdlib.h>
#include <stddef.h>
#include <string.h>

#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/gl/GrGLTypes.h"

#include "Graphics/CanvasContext.h"
#include "Graphics/GLHeader.h"
#include "Graphics/SkiaContext.h"

using Nidium::Frontend::Context;
using Nidium::Interface::UIInterface;

#define SURFACE_VERTICE_RESOLUTION 4

namespace Nidium {
namespace Graphics {

/*
    The vertex array, the buffers and the program of a state are objects of
    the main context, whatever context the state has : they are bound there
    when they are made or changed. Skia draws with that context and remembers
    what it bound : it's told to forget it (notes/skia.md). This happens when a
    script asks (a canvas gets a context, a shader, moves its vertices), not
    only where a frame expects it : until 2026-12-20 what Skia drew next in the
    same turn was lost.
*/
static void MainContextChanged(uint32_t what)
{
    if (GrDirectContext *gr = SkiaContext::GetGrContext()) {
        gr->resetContext(what);
    }
}

GLState::GLState(UIInterface *ui, bool withProgram, bool webgl) : m_Shared(true)
{
    memset(&m_GLObjects, 0, sizeof(m_GLObjects));
    memset(&m_GLObjects.uniforms, -1, sizeof(m_GLObjects.uniforms));

    m_GLContext = new GLContext(ui, webgl ? NULL : ui->getGLContext(), webgl);

    if (!this->initGLBase(withProgram)) {
        ndm_logf(NDM_LOG_ERROR, "GLState", "Failed to init base GL");
    }
}

GLState::GLState(Context *nctx) : m_Shared(true)
{
    UIInterface *ui = nctx->getUI();

    memset(&m_GLObjects, 0, sizeof(m_GLObjects));
    memset(&m_GLObjects.uniforms, -1, sizeof(m_GLObjects.uniforms));

    m_GLContext = new GLContext(ui, ui->getGLContext(), false);
}

void GLState::CreateForContext(Context *nctx)
{
    UIInterface *ui;
    if ((ui = nctx->getUI()) == NULL || ui->m_NidiumCtx->getGLState()) {
        ndm_logf(NDM_LOG_ERROR, "GLState", "Failed to init the first GLState");
        return;
    }

    GLState *_this = new GLState(nctx);

    nctx->setGLState(_this);
    _this->initGLBase(true);
}

void GLState::destroy()
{
    if (!m_Shared) {
        delete this;
    }
}

void GLState::setVertexDeformation(uint32_t vertex, float x, float y)
{
    NIDIUM_GL_CALL_MAIN(BindBuffer(GL_ARRAY_BUFFER, m_GLObjects.vbo[0]));

    float mod[2] = { x, y };

    NIDIUM_GL_CALL_MAIN(BufferSubData(
        GL_ARRAY_BUFFER, (sizeof(Vertex) * vertex) + offsetof(Vertex, Modifier),
        sizeof(((Vertex *)0)->Modifier), &mod));

    /* A buffer bound : what Skia knows of its vertices */
    MainContextChanged(kVertex_GrGLBackendState);
}

bool GLState::initGLBase(bool withProgram)
{
    // glctx->iface()->fExtensions.print();

    NIDIUM_GL_CALL_MAIN(GenBuffers(2, m_GLObjects.vbo));
    NIDIUM_GL_CALL_MAIN(GenVertexArrays(1, &m_GLObjects.vao));

    Vertices *vtx = m_GLObjects.vtx = CanvasContext::BuildVerticesStripe(SURFACE_VERTICE_RESOLUTION);

    NIDIUM_GL_CALL_MAIN(BindVertexArray(m_GLObjects.vao));

    NIDIUM_GL_CALL_MAIN(
        EnableVertexAttribArray(CanvasContext::SH_ATTR_POSITION));
    NIDIUM_GL_CALL_MAIN(
        EnableVertexAttribArray(CanvasContext::SH_ATTR_TEXCOORD));
    NIDIUM_GL_CALL_MAIN(
        EnableVertexAttribArray(CanvasContext::SH_ATTR_MODIFIER));

    /* Upload the list of vertex */
    NIDIUM_GL_CALL_MAIN(BindBuffer(GL_ARRAY_BUFFER, m_GLObjects.vbo[0]));
    NIDIUM_GL_CALL_MAIN(BufferData(GL_ARRAY_BUFFER,
                                   sizeof(Vertex) * vtx->nvertices,
                                   vtx->vertices, GL_DYNAMIC_DRAW));

    /* Upload the indexes for triangle strip */
    NIDIUM_GL_CALL_MAIN(
        BindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_GLObjects.vbo[1]));
    NIDIUM_GL_CALL_MAIN(BufferData(GL_ELEMENT_ARRAY_BUFFER,
                                   sizeof(int) * vtx->nindices, vtx->indices,
                                   GL_STATIC_DRAW));

    NIDIUM_GL_CALL_MAIN(VertexAttribPointer(CanvasContext::SH_ATTR_POSITION, 3,
                                            GL_FLOAT, GL_FALSE,
                                            sizeof(Vertex), 0));

    NIDIUM_GL_CALL_MAIN(VertexAttribPointer(
        CanvasContext::SH_ATTR_TEXCOORD, 2, GL_FLOAT, GL_FALSE,
        sizeof(Vertex), (GLvoid *)offsetof(Vertex, TexCoord)));

    NIDIUM_GL_CALL_MAIN(VertexAttribPointer(
        CanvasContext::SH_ATTR_MODIFIER, 2, GL_FLOAT, GL_FALSE,
        sizeof(Vertex), (GLvoid *)offsetof(Vertex, Modifier)));

    if (withProgram) {
        m_OwnProgram = m_GLObjects.program = CanvasContext::CreatePassThroughProgram();

        if (m_GLObjects.program == 0) {
            return false;
        }

        NIDIUM_GL_CALL_RET_MAIN(
            GetUniformLocation(m_GLObjects.program,
                           ShaderMappedName("u_projectionMatrix").c_str()),
            m_GLObjects.uniforms.u_projectionMatrix);

        NIDIUM_GL_CALL_RET_MAIN(
            GetUniformLocation(m_GLObjects.program,
                           ShaderMappedName("u_opacity").c_str()),
            m_GLObjects.uniforms.u_opacity);
    }

    NIDIUM_GL_CALL_MAIN(BindVertexArray(0));

    MainContextChanged(kAll_GrBackendState);

    return true;
}

void GLState::setProgram(uint32_t program)
{
    m_GLObjects.program = program;

    NIDIUM_GL_CALL_RET_MAIN(
        GetUniformLocation(m_GLObjects.program,
                           ShaderMappedName("u_projectionMatrix").c_str()),
        m_GLObjects.uniforms.u_projectionMatrix);
    NIDIUM_GL_CALL_RET_MAIN(
        GetUniformLocation(m_GLObjects.program,
                           ShaderMappedName("u_opacity").c_str()),
        m_GLObjects.uniforms.u_opacity);
}

void GLState::setActive()
{
    NIDIUM_GL_CALL_MAIN(BindVertexArray(m_GLObjects.vao));
    NIDIUM_GL_CALL_MAIN(ActiveTexture(GL_TEXTURE0));
}

GLState::~GLState()
{
#ifndef NIDIUM_METAL
    /* They were made in the main context, whatever the one of this state : another one may be current */
    UIInterface *ui = m_GLContext->getUI();

    if (ui->makeGLCurrent(ui->getGLContext())) {
        glDeleteProgram(m_OwnProgram);
        glDeleteBuffers(2, m_GLObjects.vbo);
        glDeleteVertexArrays(1, &m_GLObjects.vao);
        MainContextChanged(kAll_GrBackendState);
    }
#endif

    free(m_GLObjects.vtx->indices);
    free(m_GLObjects.vtx->vertices);
    free(m_GLObjects.vtx);

    if (m_GLContext) {
        delete m_GLContext;
    }
}

} // namespace Graphics
} // namespace Nidium
