/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_openglheader_h__
#define graphics_openglheader_h__

#ifdef NIDIUM_NO_OPENGL
/*
    No OpenGL at all (Metal, Direct3D) : the types and the names of what ANGLE runs, from
    its headers of OpenGL ES. Its functions are called GL_Xxx() (angle_entry_points.h).
*/
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#elif __APPLE__
#define GL_SILENCE_DEPRECATION
/* Only what exists in the core profile */
#include <OpenGL/gl3.h>
#include <OpenGL/gl3ext.h>
#else
#include <GL/gl.h>
#include <GL/glext.h>
#endif

#endif
