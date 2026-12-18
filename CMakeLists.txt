# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The build of nidium :
#
#   cmake --preset release            Downloads and builds the dependencies (once)
#   cmake --build --preset release    bin/nidium.app and bin/nidium-server
#
# See README.md.

cmake_minimum_required(VERSION 3.25)

# Before project() : it is also the one of the dependencies. The one of iOS (18.0) is given by its presets
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "Minimum version of macOS (or of iOS)")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    # Optimized, with the symbols
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Debug or RelWithDebInfo" FORCE)
endif()

project(nidium VERSION 0.2 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

# iOS (the presets ios and ios-sim) : everything is cross-compiled, the dependencies included
# (cmake/Dependencies.cmake), and only the frontend is built
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(NIDIUM_IOS ON)
else()
    set(NIDIUM_IOS OFF)
endif()
if(NIDIUM_IOS)
    set(not_ios OFF)
else()
    set(not_ios ON)
endif()

if(CMAKE_CONFIGURATION_TYPES)
    message(FATAL_ERROR "Use a single configuration generator (Ninja), the debug and the "
        "release builds don't have the same dependencies")
endif()
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(debug ON)
    set(bin bin-debug)
else()
    set(debug OFF)
    set(bin bin)
endif()

option(NIDIUM_FRONTEND "Build the frontend (nidium.app)" ON)
option(NIDIUM_SERVER "Build nidium-server (not on iOS)" ${not_ios})
option(NIDIUM_AUDIO "Frontend: audio and video" ON)
# What plays the sound (src/AV/AudioOutput.h) : cubeb, or portaudio ; on iOS the AudioUnit of the system
if(NIDIUM_IOS)
    set(audio_backend audiounit)
else()
    set(audio_backend cubeb)
endif()
set(NIDIUM_AUDIO_BACKEND "${audio_backend}" CACHE STRING
    "Frontend: the library of the audio output (cubeb, portaudio ; audiounit on iOS)")
set_property(CACHE NIDIUM_AUDIO_BACKEND PROPERTY STRINGS cubeb portaudio audiounit)
# cubeb has two backends for macOS : the one in Rust, which is the one Firefox uses and the one that is
# maintained, and the older one in C++, which cubeb keeps for now and which needs neither cargo nor crates
if(APPLE AND NOT NIDIUM_IOS)
    set(cubeb_rust ON)
else()
    set(cubeb_rust OFF)
endif()
option(NIDIUM_CUBEB_RUST "cubeb: build its backend in Rust (macOS)" ${cubeb_rust})
if(NOT NIDIUM_AUDIO_BACKEND MATCHES "^(cubeb|portaudio|audiounit)$")
    message(FATAL_ERROR "NIDIUM_AUDIO_BACKEND is cubeb, portaudio or audiounit, not '${NIDIUM_AUDIO_BACKEND}'")
endif()
if(NIDIUM_AUDIO_BACKEND STREQUAL "audiounit" AND NOT NIDIUM_IOS)
    message(FATAL_ERROR "NIDIUM_AUDIO_BACKEND=audiounit is the one of iOS")
endif()
option(NIDIUM_WEBGL_ANGLE "WebGL contexts are GLES contexts of ANGLE : on Metal (macOS), on the OpenGL ES of the system with NIDIUM_VULKAN (Linux)" ${APPLE})
option(NIDIUM_WEBGL "Frontend: WebGL" ON)
# The default on macOS. OpenGL (the only choice elsewhere) stays available there : -DNIDIUM_METAL=OFF,
# and -DNIDIUM_WEBGL_ANGLE=OFF for WebGL on the OpenGL of the system too, as on Linux
if(APPLE AND (NIDIUM_WEBGL_ANGLE OR NOT NIDIUM_WEBGL))
    set(metal ON)
else()
    set(metal OFF)
endif()
option(NIDIUM_METAL "Frontend: draw with Metal instead of OpenGL (macOS only)" ${metal})
option(NIDIUM_VULKAN "Frontend: draw with Vulkan instead of OpenGL (Linux only; WebGL then needs NIDIUM_WEBGL_ANGLE)" OFF)
# WebGPU is Dawn, the implementation of Chrome, on Metal : only on macOS for now (Linux needs its Vulkan
# backend, and a way to give its textures to Skia)
option(NIDIUM_WEBGPU "Frontend: WebGPU (macOS only)" ${APPLE})
option(NIDIUM_UI_CONSOLE "Frontend: console window" ON)
option(NIDIUM_EMBED "Frontend: package src/Embed in the executable, instead of reading it at run time" ${NIDIUM_IOS})
option(NIDIUM_GL_DEBUG "Frontend: check the errors of OpenGL after each call" ${debug})
option(NIDIUM_SERVER_NO_FORK "Server: run the JS in the main process, to debug it" OFF)
option(NIDIUM_ASAN "Build nidium with the address sanitizer (same as NIDIUM_SANITIZE=address)" OFF)
set(NIDIUM_SANITIZE "" CACHE STRING
    "Sanitizers nidium is built with, as given to -fsanitize : address,undefined or thread. The dependencies aren't instrumented")
if(NIDIUM_ASAN AND NOT NIDIUM_SANITIZE)
    set(NIDIUM_SANITIZE address)
endif()
option(NIDIUM_UNIT_TESTS "Build the C++ unit tests (gtest)" OFF)
# What iOS allows : no memory that is written then run, so no JIT (an application of the App Store can't have
# one). The engine is then built with its portable baseline interpreter, which runs the inline caches of
# CacheIR without making code : faster than its interpreter alone (NIDIUM_NO_JIT=1). Also possible on
# macOS and Linux, to see what an application costs there (another build of the engine)
option(NIDIUM_JS_PBL "The JS engine without JIT, with its portable baseline interpreter (always on iOS)" ${NIDIUM_IOS})
# For a profiler that samples (perf on Linux) to name the JS the engine compiled : run with IONPERF=func and
# PERF_SPEW_DIR=<a directory>, the engine then writes jit-<pid>.dump there as it compiles. It's another build of
# the engine, beside the one of release
option(NIDIUM_JS_PERF "The JS engine tells perf the names of the code it compiles (IONPERF=func), release only" OFF)

# The frontend looks for src/Embed next to the directory of its bundle : the
# executables must be in a directory of the root of the sources
set(NIDIUM_BIN_DIR "${CMAKE_SOURCE_DIR}/${bin}" CACHE PATH "Where the executables are built")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${NIDIUM_BIN_DIR}")

# The one of SpiderMonkey
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_EXTENSIONS OFF)

if(NIDIUM_IOS)
    if(NIDIUM_SERVER OR NIDIUM_UNIT_TESTS)
        message(FATAL_ERROR "iOS : only the frontend (nidium-server forks, the tests are executables)")
    endif()
    if(NOT NIDIUM_METAL OR NIDIUM_VULKAN)
        message(FATAL_ERROR "iOS : Metal only, there is no OpenGL")
    endif()
    if(NOT NIDIUM_EMBED)
        message(FATAL_ERROR "iOS : NIDIUM_EMBED, src/Embed has to be in the application")
    endif()
    if(NOT NIDIUM_JS_PBL)
        message(FATAL_ERROR "iOS : NIDIUM_JS_PBL, the JS engine can't have a JIT")
    endif()
    if(NIDIUM_AUDIO AND NOT NIDIUM_AUDIO_BACKEND STREQUAL "audiounit")
        message(FATAL_ERROR "iOS : NIDIUM_AUDIO_BACKEND=audiounit (cubeb doesn't build for iOS)")
    endif()
endif()

include(cmake/Dependencies.cmake)
include(cmake/NidiumModule.cmake)
add_subdirectory(src)
if(NIDIUM_UNIT_TESTS)
    add_subdirectory(tests/gunittest)
endif()
