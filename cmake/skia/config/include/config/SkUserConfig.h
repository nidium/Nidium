/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// Build options of skia that are visible from its public headers. Both skia
// (cmake/skia/CMakeLists.txt) and nidium (src/CMakeLists.txt) must see the same values.
// The whole list is documented in skia/include/config/SkUserConfig.h
#ifndef SkUserConfig_DEFINED
#define SkUserConfig_DEFINED

// libskia.a is always a release build, even when nidium isn't : SK_DEBUG changes the
// layout of the public classes
#define SK_RELEASE

#define SK_GANESH
#define SK_GL
#define SK_DISABLE_TRACING

#define SK_CODEC_DECODES_BMP
#define SK_CODEC_DECODES_WBMP

#ifdef __APPLE__
// The Metal backend of Ganesh, next to the OpenGL one
#define SK_METAL
#define SK_FONTMGR_CORETEXT_AVAILABLE
#define SK_TYPEFACE_FACTORY_CORETEXT
#endif

#endif
