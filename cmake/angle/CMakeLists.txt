# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build the shader translator of ANGLE (the only part used by nidium) without
# gclient/depot_tools, which need python 2.7 and fetch most of chromium's toolchain.
#
# usage: cmake -G Ninja -DANGLE_SRC=path/to/angle path/to/this/dir

cmake_minimum_required(VERSION 3.20)
project(angle CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(ANGLE_SRC "" CACHE PATH "Root of the ANGLE sources")

find_package(Python3 REQUIRED COMPONENTS Interpreter)

function(angle_library NAME)
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gypi_sources.py
                ${ANGLE_SRC} ${ARGN}
        OUTPUT_VARIABLE sources COMMAND_ERROR_IS_FATAL ANY)

    add_library(${NAME} STATIC ${sources})
    target_compile_features(${NAME} PRIVATE cxx_std_11)
    target_compile_options(${NAME} PRIVATE -w -fno-exceptions -fno-rtti)
    target_compile_definitions(${NAME} PRIVATE
        NDEBUG ANGLE_STANDALONE_BUILD ANGLE_ENABLE_ESSL ANGLE_ENABLE_GLSL)
    target_include_directories(${NAME} PRIVATE
        ${ANGLE_SRC}/src
        ${ANGLE_SRC}/include
        ${ANGLE_SRC}/src/common/third_party/base)
endfunction()

angle_library(angle_common
    libGLESv2.gypi:libangle_common_sources
    libGLESv2.gypi:libangle_common_mac_sources)
angle_library(preprocessor
    compiler.gypi:angle_preprocessor_sources)
angle_library(translator
    compiler.gypi:angle_translator_sources
    compiler.gypi:angle_translator_essl_sources
    compiler.gypi:angle_translator_glsl_sources)
