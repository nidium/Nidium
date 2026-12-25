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

#if defined(_WIN32) || defined(NIDIUM_DAWN)
// What Graphite draws with on Windows (Direct3D), and on macOS in a build that tests it
#define SK_DAWN
#endif
#ifndef _WIN32
#define SK_GANESH
#define SK_GL
#endif
#ifdef NIDIUM_GRAPHITE
// The renderer that replaces Ganesh, on Metal (NIDIUM_GRAPHITE), with what compiles its pipelines ahead
#define SK_GRAPHITE
#define SK_ENABLE_PRECOMPILE
#endif
#define SK_DISABLE_TRACING

#define SK_CODEC_DECODES_BMP
#define SK_CODEC_DECODES_WBMP

// The text modules : skparagraph, skshaper (HarfBuzz) and skunicode
#define SK_ENABLE_PARAGRAPH
#define SK_SHAPER_PRIMITIVE_AVAILABLE
#define SK_SHAPER_HARFBUZZ_AVAILABLE
#define SK_SHAPER_UNICODE_AVAILABLE
#define SK_UNICODE_AVAILABLE

#ifdef __APPLE__
// The boundaries of lines, words and graphemes are the ones of CoreFoundation
#define SK_UNICODE_APPLE_IMPLEMENTATION
// The Metal backend of Ganesh, next to the OpenGL one
#define SK_METAL
#define SK_FONTMGR_CORETEXT_AVAILABLE
#define SK_TYPEFACE_FACTORY_CORETEXT
#else
#ifndef _WIN32
// The Vulkan backend of Ganesh, next to the OpenGL one
#define SK_VULKAN
// The fonts of fontconfig, read by FreeType
#define SK_FONTMGR_FONTCONFIG_AVAILABLE
#define SK_TYPEFACE_FACTORY_FREETYPE
#else
// The fonts of DirectWrite
#define SK_FONTMGR_DIRECTWRITE_AVAILABLE
#define SK_TYPEFACE_FACTORY_DIRECTWRITE
#endif
// The boundaries and the bidi of ICU (the one of SpiderMonkey)
#define SK_UNICODE_ICU_IMPLEMENTATION
// The images of libpng, libjpeg and libwebp
#define SK_CODEC_DECODES_PNG_WITH_LIBPNG
#define SK_CODEC_ENCODES_PNG_WITH_LIBPNG
#define SK_CODEC_DECODES_JPEG
#define SK_CODEC_ENCODES_JPEG
#define SK_CODEC_DECODES_WEBP
#define SK_CODEC_ENCODES_WEBP
#endif

#endif
