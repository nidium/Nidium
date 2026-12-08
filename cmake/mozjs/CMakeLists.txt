# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build libjs_static.a & libmozglue.a (SpiderMonkey 45) for macOS without the
# mozilla build system, which needs python 2.7, autoconf 2.13 and doesn't know
# about arm64 macs.
#
# usage: cmake -G Ninja -DMOZJS_SRC=path/to/mozilla-central path/to/this/dir

cmake_minimum_required(VERSION 3.20)
project(mozjs C CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(MOZJS_SRC "" CACHE PATH "Root of the mozjs sources")
set(JS_SRC ${MOZJS_SRC}/js/src)
set(DIST ${CMAKE_BINARY_DIR}/dist/include)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

execute_process(COMMAND xcrun --show-sdk-path
    OUTPUT_VARIABLE SDK_PATH OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)

function(mozbuild_list OUT FILE NAME)
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/mozbuild_sources.py
                ${MOZJS_SRC}/${FILE} ${NAME}
        OUTPUT_VARIABLE list COMMAND_ERROR_IS_FATAL ANY)
    set(${OUT} ${list} PARENT_SCOPE)
endfunction()

# {{{ Public headers (dist/include)
function(export_headers BASE DEST)
    foreach(header ${ARGN})
        get_filename_component(name ${header} NAME)
        configure_file(${MOZJS_SRC}/${BASE}/${header} ${DIST}/${DEST}/${name} COPYONLY)
    endforeach()
endfunction()

mozbuild_list(HEADERS js/src/moz.build EXPORTS)
export_headers(js/src . ${HEADERS})
mozbuild_list(HEADERS js/src/moz.build EXPORTS.js)
export_headers(js/src js ${HEADERS})
mozbuild_list(HEADERS mfbt/moz.build EXPORTS.mozilla)
export_headers(mfbt mozilla ${HEADERS})
mozbuild_list(HEADERS mozglue/misc/moz.build EXPORTS.mozilla)
export_headers(mozglue/misc mozilla ${HEADERS})

configure_file(js-config.h ${DIST}/js-config.h COPYONLY)
configure_file(js-config.h ${CMAKE_BINARY_DIR}/js/src/js-config.h COPYONLY)
# }}}

# {{{ Generated files
add_executable(host_jskwgen ${JS_SRC}/jskwgen.cpp)
target_include_directories(host_jskwgen PRIVATE ${JS_SRC} ${DIST})

add_custom_command(
    OUTPUT jsautokw.h
    COMMAND host_jskwgen jsautokw.h
    DEPENDS host_jskwgen)

# The inputs of the self-hosted code can't be read with mozbuild_list() since
# the order matters and headers must be included first
set(SELF_HOSTED
    TypedObjectConstants.h SelfHostingDefines.h
    Utilities.js Array.js Date.js Error.js Generator.js Intl.js IntlData.js
    Iterator.js Map.js Module.js Number.js Object.js Reflect.js RegExp.js
    String.js Set.js TypedArray.js TypedObject.js WeakSet.js)
list(TRANSFORM SELF_HOSTED PREPEND ${JS_SRC}/builtin/)
set(SELF_HOSTED_JS ${SELF_HOSTED})
list(FILTER SELF_HOSTED_JS INCLUDE REGEX "\\.js$")

add_custom_command(
    OUTPUT selfhosted.out.h
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/embedjs.py
            ${CMAKE_CXX_COMPILER} ${CMAKE_CURRENT_SOURCE_DIR}/js-confdefs.h
            ${JS_SRC}/js.msg selfhosted.out.h ${SELF_HOSTED_JS}
    DEPENDS embedjs.py js-confdefs.h ${JS_SRC}/js.msg ${SELF_HOSTED})
# }}}

add_library(mozjs_flags INTERFACE)
target_compile_features(mozjs_flags INTERFACE cxx_std_11)
target_compile_options(mozjs_flags INTERFACE
    -include ${CMAKE_CURRENT_SOURCE_DIR}/js-confdefs.h
    -w
    -fno-strict-aliasing
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti -fno-exceptions>)
target_include_directories(mozjs_flags INTERFACE ${DIST})

# {{{ libmozglue
mozbuild_list(MFBT_SRC mfbt/objs.mozbuild mfbt_src_lcppsrcs)
mozbuild_list(MFBT_NONUNIFIED_SRC mfbt/objs.mozbuild mfbt_nonunified_src_lcppsrcs)
list(TRANSFORM MFBT_SRC PREPEND ${MOZJS_SRC}/mfbt/)
list(TRANSFORM MFBT_NONUNIFIED_SRC PREPEND ${MOZJS_SRC}/mfbt/)

add_library(mozglue STATIC
    ${MFBT_SRC} ${MFBT_NONUNIFIED_SRC}
    ${MOZJS_SRC}/mozglue/misc/TimeStamp.cpp
    ${MOZJS_SRC}/mozglue/misc/TimeStamp_darwin.cpp)
target_compile_definitions(mozglue PRIVATE IMPL_MFBT)
target_link_libraries(mozglue PRIVATE mozjs_flags)
# }}}

# {{{ libjs_static
mozbuild_list(JS_UNIFIED js/src/moz.build UNIFIED_SOURCES)
mozbuild_list(JS_NONUNIFIED js/src/moz.build SOURCES)
list(APPEND JS_UNIFIED vm/PosixNSPR.cpp jit/none/Trampoline-none.cpp)
list(APPEND JS_NONUNIFIED
    jit/ExecutableAllocatorPosix.cpp
    perf/pm_stub.cpp
    ctypes/CTypes.cpp
    ctypes/Library.cpp)
list(TRANSFORM JS_UNIFIED PREPEND ${JS_SRC}/)
list(TRANSFORM JS_NONUNIFIED PREPEND ${JS_SRC}/)

add_library(js_static STATIC
    ${JS_UNIFIED} ${JS_NONUNIFIED}
    ${CMAKE_CURRENT_BINARY_DIR}/jsautokw.h
    ${CMAKE_CURRENT_BINARY_DIR}/selfhosted.out.h)
# Some files lack includes and only build when they are unified the same way
# mozilla does (FILES_PER_UNIFIED_FILE)
set_target_properties(js_static PROPERTIES
    UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 6)
set_source_files_properties(${JS_NONUNIFIED} PROPERTIES
    SKIP_UNITY_BUILD_INCLUSION ON)
target_include_directories(js_static PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR} # prlink.h & prerror.h
    ${JS_SRC}
    ${SDK_PATH}/usr/include/ffi)
target_link_libraries(js_static PRIVATE mozjs_flags)
# }}}

# Minimal shell, to test the engine alone: ninja jseval && ./jseval file.js
add_executable(jseval EXCLUDE_FROM_ALL jseval.cpp)
target_link_libraries(jseval PRIVATE mozjs_flags js_static mozglue z ffi)
