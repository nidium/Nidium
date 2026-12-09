# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build the core of Yoga as a static library. Its own CMake files build with -Werror,
# which breaks with every new compiler.
#
# usage: cmake -G Ninja -DYOGA_SRC=path/to/yoga path/to/this/dir

cmake_minimum_required(VERSION 3.20)
project(yoga CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(YOGA_SRC "" CACHE PATH "Root of the Yoga sources")

file(GLOB_RECURSE sources ${YOGA_SRC}/yoga/*.cpp)

if(NOT sources)
    message(FATAL_ERROR "No sources found in ${YOGA_SRC}/yoga")
endif()

add_library(yogacore STATIC ${sources})
target_compile_features(yogacore PRIVATE cxx_std_20)
set_target_properties(yogacore PROPERTIES
    CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
# Yoga throws when one of its assertions fails
target_compile_options(yogacore PRIVATE
    -w -O2 -fexceptions -fno-rtti -ffunction-sections -fdata-sections)
target_include_directories(yogacore PRIVATE ${YOGA_SRC})
