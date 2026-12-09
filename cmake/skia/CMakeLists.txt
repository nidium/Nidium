# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build libskia.a for macOS without GN, depot_tools nor skia's third party
# dependencies. The lists of files come from skia's own .gni files, what is built is
# skia_component("skia") of skia/BUILD.gn with :
#   - Ganesh on OpenGL and, on Apple platforms, on Metal as GPU backends
#   - CoreText for the fonts
#   - CoreGraphics to decode & encode images (no libpng, libjpeg-turbo, libwebp, ...)
#   - no PDF, SVG, XML, skottie, paragraph, ...
#
# usage: cmake -G Ninja -DSKIA_SRC=path/to/skia path/to/this/dir

cmake_minimum_required(VERSION 3.20)
if(APPLE)
    project(skia C CXX OBJCXX)
else()
    project(skia C CXX)
endif()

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
    gn/core.gni:skia_core_sources
    gn/core.gni:skia_encode_srcs
    gn/codec.gni:skia_codec_shared
    gn/codec.gni:skia_codec_decode_bmp
    gn/effects.gni:skia_effects_sources
    gn/effects.gni:skia_colorfilters_sources
    gn/effects_imagefilters.gni:skia_effects_imagefilter_sources
    gn/pathops.gni:skia_pathops_sources
    gn/ports.gni:skia_ports_sources
    gn/ports.gni:skia_ports_fontmgr_coretext_sources
    gn/utils.gni:skia_utils_private
    gn/utils.gni:skia_clipstack_utils_sources
    gn/sksl.gni:skia_sksl_core_sources
    gn/sksl.gni:skia_sksl_core_module_sources
    gn/sksl.gni:skia_sksl_tracing_sources
    gn/sksl.gni:skia_sksl_pipeline_sources
    gn/sksl.gni:skia_sksl_codegen_sources
    gn/gpu.gni:skia_shared_gpu_sources
    gn/gpu.gni:skia_ganesh_private
    gn/gpu.gni:skia_gpu_gl_private
    modules/skcms/skcms.gni:skcms_public
    modules/skcms/skcms.gni:skcms_TransformBaseline)

set(PORT_SOURCES
    src/codec/SkAndroidCodec.cpp
    src/codec/SkAndroidCodecAdapter.cpp
    src/codec/SkSampledCodec.cpp
    src/gpu/ganesh/gl/mac/GrGLMakeNativeInterface_mac.cpp
    src/ports/SkDiscardableMemory_none.cpp
    src/ports/SkImageGeneratorCG.cpp
    src/ports/SkLog_stdio.cpp
    src/ports/SkMemory_malloc.cpp
    src/ports/SkOSFile_posix.cpp
    src/sfnt/SkOTTable_name.cpp
    src/sfnt/SkOTUtils.cpp)
list(TRANSFORM PORT_SOURCES PREPEND ${SKIA_SRC}/)

add_library(skia STATIC SkPngEncoder_CG.cpp ${SOURCES} ${PORT_SOURCES})

# The Metal backend of Ganesh (SK_METAL in SkUserConfig.h) : "skia_use_metal" in BUILD.gn
if(APPLE)
    gni_sources(METAL_SOURCES
        gn/gpu.gni:skia_shared_mtl_sources:objc
        gn/gpu.gni:skia_gpu_metal_private:objc
        gn/gpu.gni:skia_gpu_metal_cpp:objc)
    target_sources(skia PRIVATE ${METAL_SOURCES})
    target_compile_options(skia PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
    set_target_properties(skia PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
endif()

if(CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    target_compile_definitions(skia PRIVATE SKCMS_DISABLE_HSW SKCMS_DISABLE_SKX)
else()
    foreach(opt "gn/opts.gni:ml3|-march=x86-64-v3"
                "gn/opts.gni:ml4|-march=x86-64-v4 -mprefer-vector-width=512"
                "modules/skcms/skcms.gni:skcms_TransformHsw|-mavx2 -mf16c"
                "modules/skcms/skcms.gni:skcms_TransformSkx|-mavx512f -mavx512dq -mavx512cd -mavx512bw -mavx512vl")
        string(REGEX MATCH "^([^|]+)\\|(.+)$" _ ${opt})
        set(flags ${CMAKE_MATCH_2})
        gni_sources(files ${CMAKE_MATCH_1})
        set_source_files_properties(${files} PROPERTIES COMPILE_FLAGS "${flags}")
        target_sources(skia PRIVATE ${files})
    endforeach()
endif()

target_compile_features(skia PRIVATE cxx_std_20)
target_compile_options(skia PRIVATE -w -ffp-contract=off -fno-exceptions -fno-rtti
    -fvisibility=hidden -fvisibility-inlines-hidden)

# The definitions that change the public headers are in
# config/include/config/SkUserConfig.h, which replaces the one of skia and is shared with
# nidium
target_compile_definitions(skia PRIVATE
    SKIA_IMPLEMENTATION=1
    SK_GAMMA_APPLY_TO_A8
    SK_ENABLE_AVX512_OPTS
    GL_SILENCE_DEPRECATION)
target_include_directories(skia PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/config
    ${SKIA_SRC})
