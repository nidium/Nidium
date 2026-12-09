# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build the shader translator of ANGLE (the only part used by nidium) without
# gclient/depot_tools, which fetch most of chromium's toolchain. Only the ESSL
# and GLSL outputs are built : no abseil, SPIR-V, Metal nor the Rust IR.
#
# usage: cmake -G Ninja -DANGLE_SRC=path/to/angle path/to/this/dir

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
        NDEBUG ANGLE_STANDALONE_BUILD ANGLE_ENABLE_ESSL ANGLE_ENABLE_GLSL)
    target_include_directories(${NAME} PRIVATE
        ${ANGLE_SRC}
        ${ANGLE_SRC}/src
        ${ANGLE_SRC}/include
        ${ANGLE_SRC}/src/common/base
        ${ANGLE_SRC}/src/common/third_party/xxhash/src
        ${ANGLE_GEN})
endfunction()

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
