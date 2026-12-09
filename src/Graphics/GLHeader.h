/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_openglheader_h__
#define graphics_openglheader_h__

#if __APPLE__
#define GL_SILENCE_DEPRECATION
/* Only what exists in the core profile */
#include <OpenGL/gl3.h>
#include <OpenGL/gl3ext.h>
#else
#include <GL/gl.h>
#include <GL/glext.h>
#endif

#endif
