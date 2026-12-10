# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build libskia.a for macOS without GN, depot_tools nor skia's third party
# dependencies. The lists of files come from skia's own .gni files, what is built is
# skia_component("skia") of skia/BUILD.gn with :
#   - Ganesh on OpenGL and, on Apple platforms, on Metal as GPU backends
#   - CoreText for the fonts
#   - CoreGraphics to decode & encode images (no libpng, libjpeg-turbo, libwebp, ...)
#   - the text modules : skparagraph (layout of rich text), skshaper with HarfBuzz
#     (built here from its single source file) and skunicode, on CoreFoundation for
#     the boundaries (lines, words, graphemes) and on the bidi files of ICU
#   - no PDF, SVG, XML, skottie, ...
#
# usage: cmake -G Ninja -DSKIA_SRC=path/to/skia -DHARFBUZZ_SRC=path/to/harfbuzz
#              -DICU_SRC=path/to/icu/source path/to/this/dir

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
set(HARFBUZZ_SRC "" CACHE PATH "Root of the HarfBuzz sources")
set(ICU_SRC "" CACHE PATH "The source directory of ICU (only its bidi files are built)")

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

# Text : what skia_component("skparagraph"), ("skshaper"), ("skunicode_core") and
# ("skunicode_apple") of the modules build. The definitions the headers of the
# modules read are in SkUserConfig.h.
gni_sources(TEXT_SOURCES
    modules/skparagraph/skparagraph.gni:skparagraph_core_sources
    modules/skshaper/skshaper.gni:skia_shaper_primitive_sources
    modules/skshaper/skshaper.gni:skia_shaper_harfbuzz_sources
    modules/skshaper/skshaper.gni:skia_shaper_skunicode_sources
    modules/skunicode/skunicode.gni:skia_unicode_sources
    modules/skunicode/skunicode.gni:skia_unicode_icu_bidi_sources
    modules/skunicode/skunicode.gni:skia_unicode_bidi_subset_sources)
if(APPLE)
    gni_sources(UNICODE_SOURCES modules/skunicode/skunicode.gni:skia_unicode_apple_sources)
else()
    message(FATAL_ERROR "No skunicode implementation chosen for this platform")
endif()

# The names of ICU get a suffix : SpiderMonkey has a whole ICU of its own
set(ICU_DEFINES
    U_USING_ICU_NAMESPACE=0
    U_DISABLE_RENAMING=0
    U_DISABLE_VERSION_SUFFIX=1
    U_HAVE_LIB_SUFFIX=1
    U_LIB_SUFFIX_C_NAME=_skia)

add_library(skiatext OBJECT ${TEXT_SOURCES} ${UNICODE_SOURCES})
target_compile_features(skiatext PRIVATE cxx_std_20)
target_compile_options(skiatext PRIVATE -w -ffp-contract=off -fno-exceptions -fno-rtti
    -fvisibility=hidden -fvisibility-inlines-hidden)
target_compile_definitions(skiatext PRIVATE
    SKSHAPER_IMPLEMENTATION=1
    SKUNICODE_IMPLEMENTATION=1
    SK_USING_THIRD_PARTY_ICU
    ${ICU_DEFINES})
target_include_directories(skiatext PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/config
    ${SKIA_SRC}
    ${SKIA_SRC}/third_party/harfbuzz
    ${HARFBUZZ_SRC}/src
    ${ICU_SRC}/common)

# third_party("icu_bidi") of skia/third_party/icu_bidi/BUILD.gn
set(ICU_BIDI_SOURCES cmemory.cpp cstring.cpp ubidi.cpp ubidi_props.cpp ubidiln.cpp
    ubidiwrt.cpp uchar.cpp ucptrie.cpp udataswp.cpp uinvchar.cpp ustring.cpp
    ustrtrns.cpp utf_impl.cpp utrie2.cpp utypes.cpp)
list(TRANSFORM ICU_BIDI_SOURCES PREPEND ${ICU_SRC}/common/)
add_library(icu_bidi OBJECT ${ICU_BIDI_SOURCES})
target_compile_features(icu_bidi PRIVATE cxx_std_17)
target_compile_options(icu_bidi PRIVATE -w -fvisibility=hidden -fvisibility-inlines-hidden)
target_compile_definitions(icu_bidi PRIVATE
    U_COMMON_IMPLEMENTATION U_STATIC_IMPLEMENTATION U_I18N_IMPLEMENTATION
    ${ICU_DEFINES})
target_include_directories(icu_bidi PRIVATE ${ICU_SRC}/common ${ICU_SRC}/i18n)

# third_party("harfbuzz") of skia/third_party/harfbuzz/BUILD.gn : harfbuzz.cc includes
# every source file
add_library(harfbuzz OBJECT ${HARFBUZZ_SRC}/src/harfbuzz.cc)
target_compile_features(harfbuzz PRIVATE cxx_std_17)
target_compile_options(harfbuzz PRIVATE -w -fno-exceptions -fno-rtti
    -fvisibility=hidden -fvisibility-inlines-hidden)
target_compile_definitions(harfbuzz PRIVATE
    HAVE_OT HAVE_CONFIG_OVERRIDE_H HB_NO_FALLBACK_SHAPE HB_NO_WIN1256)
target_include_directories(harfbuzz PRIVATE
    ${SKIA_SRC}/third_party/harfbuzz ${HARFBUZZ_SRC}/src)

target_sources(skia PRIVATE $<TARGET_OBJECTS:skiatext> $<TARGET_OBJECTS:icu_bidi>
    $<TARGET_OBJECTS:harfbuzz>)
