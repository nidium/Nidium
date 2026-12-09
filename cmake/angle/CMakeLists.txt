# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build the shader translator of ANGLE (ESSL and GLSL outputs) and, on macOS, its
# GLES implementation on Metal (ANGLE_METAL, see the end of this file), without
# gclient/depot_tools, which fetch most of chromium's toolchain : no abseil,
# SPIR-V nor the Rust IR.
#
# usage: cmake -G Ninja -DANGLE_SRC=path/to/angle [-DZLIB_INCLUDE=path/to/zlib]
#              path/to/this/dir

cmake_minimum_required(VERSION 3.20)

if(APPLE)
    project(angle C CXX OBJCXX)
else()
    project(angle C CXX)
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(ANGLE_SRC "" CACHE PATH "Root of the ANGLE sources")
set(ZLIB_INCLUDE "" CACHE PATH "Directory of zlib.h, for ANGLE_METAL")

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Headers generated from git by the build of ANGLE (src/commit_id.py and
# src/program_serialize_data_version.py). Nothing nidium uses depends on them.
set(ANGLE_GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
file(WRITE ${ANGLE_GEN}/angle_commit.h
"#define ANGLE_COMMIT_HASH \"unknown hash\"
#define ANGLE_COMMIT_HASH_SIZE 12
#define ANGLE_COMMIT_DATE \"unknown date\"
#define ANGLE_COMMIT_POSITION 0
")
file(WRITE ${ANGLE_GEN}/ANGLEShaderProgramVersion.h
"#define ANGLE_PROGRAM_VERSION \"nidium\"
#define ANGLE_PROGRAM_VERSION_HASH_SIZE 6
")

function(angle_library NAME)
    cmake_parse_arguments(ARG "" "" "LISTS;SOURCES" ${ARGN})

    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gni_sources.py
                ${ANGLE_SRC} ${ARG_LISTS}
        OUTPUT_VARIABLE sources COMMAND_ERROR_IS_FATAL ANY)

    foreach(source ${ARG_SOURCES})
        list(APPEND sources ${ANGLE_SRC}/${source})
    endforeach()

    add_library(${NAME} STATIC ${sources})
    set_target_properties(${NAME} PROPERTIES
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
        OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
    target_compile_options(${NAME} PRIVATE -w -fno-exceptions -fno-rtti)
    target_compile_definitions(${NAME} PRIVATE
        NDEBUG ANGLE_STANDALONE_BUILD ANGLE_ENABLE_ESSL ANGLE_ENABLE_GLSL
        ${ANGLE_DEFINITIONS})
    target_include_directories(${NAME} PRIVATE
        ${ANGLE_SRC}
        ${ANGLE_SRC}/src
        ${ANGLE_SRC}/include
        ${ANGLE_SRC}/src/common/base
        ${ANGLE_SRC}/src/common/third_party/xxhash/src
        ${ANGLE_GEN}
        ${ANGLE_INCLUDES})
endfunction()

# The GLES implementation (libANGLE) on Metal, see the end of this file
option(ANGLE_METAL "Build libANGLE with its Metal backend" ${APPLE})

if(ANGLE_METAL)
    # What the "angle_static_config", "libANGLE_config", "angle_frame_capture_disabled"
    # and "angle_metal_backend_config" configs of BUILD.gn define
    set(ANGLE_DEFINITIONS
        ANGLE_ENABLE_METAL
        ANGLE_STATIC=1 ANGLE_EXPORT= ANGLE_UTIL_EXPORT= EGLAPI= GL_APICALL= GL_API=
        LIBANGLE_IMPLEMENTATION LIBGLESV2_IMPLEMENTATION
        ANGLE_CAPTURE_ENABLED=0)
    # compression_utils_portable.h : see compression_utils_portable.cc
    set(ANGLE_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR} ${ZLIB_INCLUDE})
endif()

# What src/libGLESv2.gni adds to libangle_common_sources for a platform
if(APPLE)
    set(ANGLE_COMMON_PLATFORM
        src/common/apple_platform_utils.mm
        src/common/system_utils_apple.cpp
        src/common/system_utils_posix.cpp
        src/common/system_utils_mac.cpp)
else()
    set(ANGLE_COMMON_PLATFORM
        src/common/system_utils_linux.cpp
        src/common/system_utils_posix.cpp)
endif()

angle_library(angle_common
    LISTS
        src/libGLESv2.gni:libangle_common_sources
        src/libGLESv2.gni:libangle_common_shader_state_sources
        src/libGLESv2.gni:xxhash_sources
    SOURCES
        src/common/backtrace_utils_noop.cpp
        src/common/angle_version_info.cpp
        ${ANGLE_COMMON_PLATFORM})

angle_library(preprocessor
    LISTS
        src/compiler.gni:angle_preprocessor_sources)

# The lists of the "translator" target of BUILD.gn, for the ESSL and GLSL outputs
if(APPLE)
    set(ANGLE_TRANSLATOR_PLATFORM src/compiler.gni:angle_translator_glsl_apple_sources)
endif()

angle_library(translator
    LISTS
        src/compiler.gni:angle_translator_sources
        src/compiler.gni:angle_translator_essl_symbol_table_sources
        src/compiler.gni:angle_translator_essl_sources
        src/compiler.gni:angle_translator_glsl_sources
        src/compiler.gni:angle_translator_glsl_base_sources
        src/compiler.gni:angle_translator_glsl_and_vulkan_base_sources
        ${ANGLE_TRANSLATOR_PLATFORM})

# libANGLE with the Metal backend and the entry points of libGLESv2 and libEGL, as
# one static library. Only the GL_Xxx() and EGL_Xxx() functions are built, not their
# glXxx() and eglXxx() aliases (libGLESv2_autogen.cpp, libEGL) : a static glClear()
# would replace the one of the OpenGL of the system for the whole executable.
#
# The shaders the backend needs are compiled from their source when the display is
# created (mtl_internal_shaders_src_autogen.h), so the Metal toolchain, which
# isn't installed with Xcode anymore, isn't needed to build.
if(ANGLE_METAL)
    angle_library(angle_metal
        LISTS
            src/libGLESv2.gni:libangle_sources
            src/libGLESv2.gni:libangle_mac_sources
            src/libGLESv2.gni:libangle_image_util_sources
            src/libGLESv2.gni:libangle_gpu_info_util_sources
            src/libGLESv2.gni:libangle_gpu_info_util_mac_sources
            src/libGLESv2.gni:libglesv2_entry_point_sources
            src/compiler.gni:angle_translator_lib_msl_sources
            src/libANGLE/renderer/metal/metal_backend.gni:metal_backend_sources:src/libANGLE/renderer/metal
        SOURCES
            src/image_util/AstcDecompressorNoOp.cpp
            src/common/gl_enum_utils.cpp
            src/common/gl_enum_utils_autogen.cpp
            src/libANGLE/capture/FrameCapture_mock.cpp
            src/libANGLE/capture/serialize_mock.cpp)
    target_sources(angle_metal PRIVATE compression_utils_portable.cc)

    # What nidium includes to call the library
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/entry_points.py
                ${ANGLE_SRC} ${CMAKE_CURRENT_BINARY_DIR}/include/angle_entry_points.h
        COMMAND_ERROR_IS_FATAL ANY)
    target_compile_options(angle_metal PRIVATE
        $<$<COMPILE_LANGUAGE:OBJCXX>:-fno-objc-arc>)
endif()
