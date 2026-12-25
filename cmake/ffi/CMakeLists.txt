# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Build libffi as a static library for Windows x64, which has none (macOS and Linux have theirs).
# Its own build needs autoconf's configure and a script that gives cl.exe the options of gcc.
#
# usage: cmake -G Ninja -DFFI_SRC=path/to/libffi -DFFI_VERSION=3.8.3 path/to/this/dir

cmake_minimum_required(VERSION 3.25)
project(ffi C ASM)

set(FFI_SRC "" CACHE PATH "Root of the sources of libffi")
set(FFI_VERSION "" CACHE STRING "Its version")

if(NOT EXISTS ${FFI_SRC}/include/ffi.h.in)
    message(FATAL_ERROR "No sources found in ${FFI_SRC}")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR CMAKE_SYSTEM_PROCESSOR MATCHES "ARM")
    message(FATAL_ERROR "Only for x64")
endif()

# What its configure script finds
set(TARGET X86_WIN64)
set(HAVE_LONG_DOUBLE 0)
set(FFI_EXEC_TRAMPOLINE_TABLE 0)
set(VERSION ${FFI_VERSION})
set(FFI_VERSION_STRING ${FFI_VERSION})
string(REPLACE "." ";" version "${FFI_VERSION}")
list(GET version 0 major)
list(GET version 1 minor)
list(GET version 2 micro)
math(EXPR FFI_VERSION_NUMBER "${major} * 10000 + ${minor} * 100 + ${micro}")
configure_file(${FFI_SRC}/include/ffi.h.in ${CMAKE_BINARY_DIR}/include/ffi.h @ONLY)
configure_file(${FFI_SRC}/src/x86/ffitarget.h ${CMAKE_BINARY_DIR}/include/ffitarget.h COPYONLY)
file(WRITE ${CMAKE_BINARY_DIR}/include/fficonfig.h
"#define STDC_HEADERS 1
#define HAVE_INTTYPES_H 1
#define HAVE_MEMCPY 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define SIZEOF_DOUBLE 8
#define SIZEOF_LONG_DOUBLE 8
#define SIZEOF_SIZE_T 8
#ifdef LIBFFI_ASM
#define FFI_HIDDEN(name)
#else
#define FFI_HIDDEN
#endif
")

add_library(ffi STATIC
    ${FFI_SRC}/src/closures.c
    ${FFI_SRC}/src/prep_cif.c
    ${FFI_SRC}/src/tramp.c
    ${FFI_SRC}/src/types.c
    ${FFI_SRC}/src/x86/ffiw64.c
    ${FFI_SRC}/src/x86/win64.S)
target_include_directories(ffi PRIVATE ${CMAKE_BINARY_DIR}/include ${FFI_SRC}/include ${FFI_SRC}/src/x86)
target_compile_definitions(ffi PRIVATE X86_WIN64 FFI_STATIC_BUILD _CRT_SECURE_NO_WARNINGS)
target_compile_options(ffi PRIVATE -w)
