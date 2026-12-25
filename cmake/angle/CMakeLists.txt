# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build the shader translator of ANGLE (ESSL and GLSL outputs) and its GLES
# implementation : on Metal on macOS and iOS (ANGLE_METAL), on the OpenGL ES of the system
# on Linux (ANGLE_GL), see the end of this file. Without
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
set(ZLIB_INCLUDE "" CACHE PATH "Directory of zlib.h, for ANGLE_METAL and ANGLE_GL")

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

# The GLES implementation (libANGLE) on the OpenGL ES of the system, through EGL : see the end of this file
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(angle_gl_default ON)
else()
    set(angle_gl_default OFF)
endif()
option(ANGLE_GL "Build libANGLE with its OpenGL backend, on EGL (Linux)" ${angle_gl_default})

if(ANGLE_GL)
    # What the "angle_static_config", "libANGLE_config", "angle_frame_capture_disabled"
    # and "angle_gl_backend_config" configs of BUILD.gn define. Without ANGLE_USE_X11, ANGLE_USE_WAYLAND,
    # ANGLE_USE_GBM nor ANGLE_HAS_LIBDRM : the display is the "surfaceless" one of Mesa, nothing is drawn
    # in a window
    set(ANGLE_DEFINITIONS
        ANGLE_ENABLE_OPENGL
        ANGLE_STATIC=1 ANGLE_EXPORT= ANGLE_UTIL_EXPORT= EGLAPI= GL_APICALL= GL_API=
        LIBANGLE_IMPLEMENTATION LIBGLESV2_IMPLEMENTATION
        ANGLE_CAPTURE_ENABLED=0)
    set(ANGLE_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR} ${ZLIB_INCLUDE} ${ANGLE_SRC}/third_party/khronos)
endif()

# The GLES implementation (libANGLE) on Direct3D 11 (Windows)
option(ANGLE_D3D11 "Build libANGLE with its Direct3D 11 backend (Windows)" ${WIN32})

if(ANGLE_D3D11)
    # What the "angle_static_config", "libANGLE_config", "angle_frame_capture_disabled", "angle_d3d_shared_config"
    # and "angle_d3d11_backend_config" configs of BUILD.gn define
    set(ANGLE_DEFINITIONS
        ANGLE_ENABLE_D3D11 ANGLE_ENABLE_HLSL
        "ANGLE_PRELOADED_D3DCOMPILER_MODULE_NAMES={ \"d3dcompiler_47.dll\" }"
        ANGLE_STATIC=1 ANGLE_EXPORT= ANGLE_UTIL_EXPORT= EGLAPI= GL_APICALL= GL_API=
        LIBANGLE_IMPLEMENTATION LIBGLESV2_IMPLEMENTATION
        ANGLE_CAPTURE_ENABLED=0
        # clang++ is given -fno-exceptions : the headers of the C++ library of Microsoft have to know
        _HAS_EXCEPTIONS=0 NOMINMAX _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
    set(ANGLE_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR} ${ZLIB_INCLUDE} ${ANGLE_SRC}/third_party/khronos)
endif()

# What src/libGLESv2.gni adds to libangle_common_sources for a platform
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(ANGLE_COMMON_PLATFORM
        src/common/apple_platform_utils.mm
        src/common/system_utils_apple.cpp
        src/common/system_utils_posix.cpp
        src/common/system_utils_ios.cpp)
    # What libANGLE and its information on the GPU have for iOS
    set(ANGLE_METAL_PLATFORM src/libGLESv2.gni:libangle_gpu_info_util_ios_sources)
elseif(APPLE)
    set(ANGLE_COMMON_PLATFORM
        src/common/apple_platform_utils.mm
        src/common/system_utils_apple.cpp
        src/common/system_utils_posix.cpp
        src/common/system_utils_mac.cpp)
    set(ANGLE_METAL_PLATFORM
        src/libGLESv2.gni:libangle_mac_sources
        src/libGLESv2.gni:libangle_gpu_info_util_mac_sources)
elseif(WIN32)
    set(ANGLE_COMMON_PLATFORM
        src/common/system_utils_win.cpp
        src/common/system_utils_win32.cpp)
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
elseif(WIN32)
    set(ANGLE_TRANSLATOR_PLATFORM src/compiler.gni:angle_translator_hlsl_sources)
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
            ${ANGLE_METAL_PLATFORM}
            src/libGLESv2.gni:libangle_image_util_sources
            src/libGLESv2.gni:libangle_gpu_info_util_sources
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

# libANGLE with the OpenGL backend on EGL (what gl_backend.gni adds for Linux to its list), and
# the same entry points. It loads the libEGL.so.1 of the system when a display is created :
# nothing links with it.
if(ANGLE_GL)
    set(ANGLE_GL_EGL ContextEGL.cpp DeviceEGL.cpp DisplayEGL.cpp DmaBufImageSiblingEGL.cpp FunctionsEGL.cpp
        FunctionsEGLDL.cpp ImageEGL.cpp PbufferSurfaceEGL.cpp RendererEGL.cpp SurfaceEGL.cpp SyncEGL.cpp
        WindowSurfaceEGL.cpp egl_utils.cpp)
    list(TRANSFORM ANGLE_GL_EGL PREPEND src/libANGLE/renderer/gl/egl/)
    angle_library(angle_gl
        LISTS
            src/libGLESv2.gni:libangle_sources
            src/libGLESv2.gni:libangle_image_util_sources
            src/libGLESv2.gni:libangle_gpu_info_util_sources
            src/libGLESv2.gni:libangle_gpu_info_util_linux_sources
            src/libGLESv2.gni:libglesv2_entry_point_sources
            src/libANGLE/renderer/gl/gl_backend.gni:gl_backend_sources:src/libANGLE/renderer/gl
        SOURCES
            ${ANGLE_GL_EGL}
            src/common/linux/dma_buf_utils.cpp
            src/common/linux/window_system.cpp
            src/image_util/AstcDecompressorNoOp.cpp
            src/common/gl_enum_utils.cpp
            src/common/gl_enum_utils_autogen.cpp
            src/libANGLE/capture/FrameCapture_mock.cpp
            src/libANGLE/capture/serialize_mock.cpp)
    target_sources(angle_gl PRIVATE compression_utils_portable.cc)

    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/entry_points.py
                ${ANGLE_SRC} ${CMAKE_CURRENT_BINARY_DIR}/include/angle_entry_points.h
        COMMAND_ERROR_IS_FATAL ANY)
endif()

# libANGLE with the Direct3D 11 backend, and the same entry points
if(ANGLE_D3D11)
    angle_library(angle_d3d11
        LISTS
            src/libGLESv2.gni:libangle_sources
            src/libGLESv2.gni:libangle_image_util_sources
            src/libGLESv2.gni:libangle_gpu_info_util_sources
            src/libGLESv2.gni:libangle_gpu_info_util_win_sources
            src/libGLESv2.gni:libglesv2_entry_point_sources
            src/libANGLE/renderer/d3d/d3d_backend.gni:d3d_shared_sources:src/libANGLE/renderer/d3d
            src/libANGLE/renderer/d3d/d3d_backend.gni:d3d11_backend_sources:src/libANGLE/renderer/d3d
        SOURCES
            src/libANGLE/renderer/d3d/d3d11/win32/NativeWindow11Win32.cpp
            src/libANGLE/renderer/dxgi_format_map_autogen.cpp
            src/libANGLE/renderer/dxgi_support_table_autogen.cpp
            src/image_util/AstcDecompressorNoOp.cpp
            src/common/gl_enum_utils.cpp
            src/common/gl_enum_utils_autogen.cpp
            src/libANGLE/capture/FrameCapture_mock.cpp
            src/libANGLE/capture/serialize_mock.cpp)
    target_sources(angle_d3d11 PRIVATE compression_utils_portable.cc)

    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/entry_points.py
                ${ANGLE_SRC} ${CMAKE_CURRENT_BINARY_DIR}/include/angle_entry_points.h
        COMMAND_ERROR_IS_FATAL ANY)
endif()
