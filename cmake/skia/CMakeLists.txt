# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build libskia.a (chrome/m58) for macOS without GN : the GN files of that branch
# need python 2.7, prebuilt x86_64 binaries and don't know about arm64 macs.
#
# Images are decoded & encoded by CoreGraphics, so libpng, libjpeg-turbo, libwebp,
# ICU, ... aren't needed. PDF, SVG and XML aren't used by nidium, hence not built.
#
# usage: cmake -G Ninja -DSKIA_SRC=path/to/skia path/to/this/dir

cmake_minimum_required(VERSION 3.20)
project(skia C CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(SKIA_SRC "" CACHE PATH "Root of the skia sources")

find_package(Python3 REQUIRED COMPONENTS Interpreter)

function(gni_sources OUT)
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gni_sources.py
                ${SKIA_SRC} ${ARGN}
        OUTPUT_VARIABLE list COMMAND_ERROR_IS_FATAL ANY)
    set(${OUT} ${list} PARENT_SCOPE)
endfunction()

gni_sources(SOURCES
    core.gni:skia_core_sources
    utils.gni:skia_utils_sources
    effects.gni:skia_effects_sources
    gpu.gni:skia_gpu_sources
    sksl.gni:skia_sksl_sources)
list(FILTER SOURCES EXCLUDE REGEX "GrGL(CreateNative|Default)Interface_none\\.cpp$")

# See component("skia") in skia/BUILD.gn
set(PORT_SOURCES
    src/codec/SkAndroidCodec.cpp
    src/codec/SkBmpCodec.cpp
    src/codec/SkBmpMaskCodec.cpp
    src/codec/SkBmpRLECodec.cpp
    src/codec/SkBmpStandardCodec.cpp
    src/codec/SkCodec.cpp
    src/codec/SkCodecImageGenerator.cpp
    src/codec/SkGifCodec.cpp
    src/codec/SkMaskSwizzler.cpp
    src/codec/SkMasks.cpp
    src/codec/SkSampledCodec.cpp
    src/codec/SkSampler.cpp
    src/codec/SkStreamBuffer.cpp
    src/codec/SkSwizzler.cpp
    src/codec/SkWbmpCodec.cpp
    src/gpu/gl/GrGLDefaultInterface_native.cpp
    src/gpu/gl/mac/GrGLCreateNativeInterface_mac.cpp
    src/images/SkImageEncoder.cpp
    src/pdf/SkDocument_PDF_None.cpp
    src/ports/SkDebug_stdio.cpp
    src/ports/SkDiscardableMemory_none.cpp
    src/ports/SkFontHost_mac.cpp
    src/ports/SkGlobalInitialization_default.cpp
    src/ports/SkImageEncoder_CG.cpp
    src/ports/SkImageGeneratorCG.cpp
    src/ports/SkMemory_malloc.cpp
    src/ports/SkOSFile_posix.cpp
    src/ports/SkOSFile_stdio.cpp
    src/ports/SkOSLibrary_posix.cpp
    src/ports/SkTLS_pthread.cpp
    src/sfnt/SkOTTable_name.cpp
    src/sfnt/SkOTUtils.cpp
    src/utils/mac/SkStream_mac.cpp
    third_party/etc1/etc1.cpp
    third_party/gif/SkGifImageReader.cpp)
list(TRANSFORM PORT_SOURCES PREPEND ${SKIA_SRC}/)

if(CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    gni_sources(OPTS_SOURCES opts.gni:arm64 opts.gni:crc32)
else()
    gni_sources(OPTS_SOURCES opts.gni:sse2)
    foreach(opt "ssse3:-mssse3" "sse41:-msse4.1" "sse42:-msse4.2" "avx:-mavx"
                "hsw:-mavx2 -mbmi -mbmi2 -mf16c -mfma")
        string(REGEX MATCH "^([^:]+):(.+)$" _ ${opt})
        set(flags ${CMAKE_MATCH_2})
        gni_sources(files opts.gni:${CMAKE_MATCH_1})
        set_source_files_properties(${files} PROPERTIES COMPILE_FLAGS "${flags}")
        list(APPEND OPTS_SOURCES ${files})
    endforeach()
endif()

add_library(skia STATIC SkImageGenerator_nidium.cpp ${SOURCES} ${PORT_SOURCES} ${OPTS_SOURCES})

target_compile_features(skia PRIVATE cxx_std_11)
target_compile_options(skia PRIVATE -w -fstrict-aliasing -fno-exceptions -fno-rtti
    -fno-threadsafe-statics)
target_compile_definitions(skia PRIVATE
    NDEBUG
    SKIA_IMPLEMENTATION=1
    SK_INTERNAL
    SK_GAMMA_APPLY_TO_A8
    SK_ALLOW_STATIC_GLOBAL_INITIALIZERS=0
    SK_ENABLE_DISCRETE_GPU
    SK_USE_CG_ENCODER
    GL_SILENCE_DEPRECATION
    "GR_GL_CUSTOM_SETUP_HEADER=<${CMAKE_CURRENT_SOURCE_DIR}/../../patch/skia_gl_config.h>")

# skia_public & skia_private configs of skia/BUILD.gn
foreach(dir
        include/android include/c include/codec include/config include/core
        include/effects include/gpu include/gpu/gl include/pathops include/ports
        include/svg include/utils include/utils/mac include/private
        src/c src/codec src/core src/effects src/effects/gradients src/fonts
        src/gpu src/image src/images src/lazy src/opts src/pathops src/pdf
        src/ports src/sfnt src/sksl src/utils third_party/etc1 third_party/gif)
    target_include_directories(skia PRIVATE ${SKIA_SRC}/${dir})
endforeach()
