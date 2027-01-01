# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The dependencies of nidium, see NidiumDependency.cmake. Each one is an archive of a
# release or of a commit, checked with its SHA-256. To update one : change its version
# (or commit) and the SHA-256 of the new archive (shasum -a 256), cmake does the rest.

include(${CMAKE_CURRENT_LIST_DIR}/NidiumDependency.cmake)

set(patches ${CMAKE_SOURCE_DIR}/patch)

# --- Tools ---------------------------------------------------------------------------

find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)

set(programs sh make patch curl tar git cargo)
if(CMAKE_HOST_WIN32)
    # The others come with Git (NidiumDependency.cmake)
    set(programs git cargo)
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$" AND (NIDIUM_FRONTEND OR WIN32))
    # Assembler of FFmpeg, and of OpenSSL on Windows
    list(APPEND programs nasm)
endif()
set(missing "")
foreach(program ${programs})
    find_program(NIDIUM_PROGRAM_${program} ${program} PATHS "$ENV{ProgramFiles}/NASM")
    mark_as_advanced(NIDIUM_PROGRAM_${program})
    if(NOT NIDIUM_PROGRAM_${program})
        list(APPEND missing ${program})
    endif()
endforeach()
if(missing)
    list(JOIN missing ", " missing)
    message(FATAL_ERROR
        "Needed to build the dependencies of nidium, and not found: ${missing}\n"
        "git fetches V8, cargo builds the host of Stylo (macOS: brew install rust)\n")
endif()

# --- Environment & commands ----------------------------------------------------------

set(make "make -j${NIDIUM_JOBS}")
# The dependencies are always optimized, whatever the configuration of nidium is
set(cmake_configure "'${CMAKE_COMMAND}' -G '${CMAKE_GENERATOR}' -DCMAKE_BUILD_TYPE=Release")
if(CMAKE_MAKE_PROGRAM)
    string(APPEND cmake_configure " -DCMAKE_MAKE_PROGRAM='${CMAKE_MAKE_PROGRAM}'")
endif()
# The names of the static libraries that CMake builds
set(lib lib)
set(a .a)
if(WIN32)
    set(lib "")
    set(a .lib)
    # The C library is in the executable, as in everything it's linked with
    string(APPEND cmake_configure " -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded")
endif()
# For the ones whose CMake files only know the command line of Microsoft there (warnings, assembler, names)
set(cmake_configure_cl "${cmake_configure}")
if(WIN32)
    string(APPEND cmake_configure_cl " -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl")
endif()
# What a configure script that cross-compiles is given (--host)
set(autoconf_host "")

if(NIDIUM_IOS)
    # Everything is cross-compiled for iOS or its simulator (arm64). The compiler of each dependency is a
    # script that gives the target and the SDK to the clang of Xcode : autoconf, make, CMake and the
    # crates of Rust (the cc crate) then build for iOS without flags in CFLAGS, which the tools a build
    # makes for itself (and the crates built for the machine) would get too.
    if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
        set(ios_sdk_name iphonesimulator)
        set(ios_triple arm64-apple-ios${CMAKE_OSX_DEPLOYMENT_TARGET}-simulator)
        set(NIDIUM_RUST_TARGET aarch64-apple-ios-sim)
    else()
        set(ios_sdk_name iphoneos)
        set(ios_triple arm64-apple-ios${CMAKE_OSX_DEPLOYMENT_TARGET})
        set(NIDIUM_RUST_TARGET aarch64-apple-ios)
    endif()
    execute_process(COMMAND xcrun --sdk ${ios_sdk_name} --show-sdk-path
        OUTPUT_VARIABLE ios_sdk OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE result)
    execute_process(COMMAND xcrun --sdk ${ios_sdk_name} --find clang
        OUTPUT_VARIABLE ios_clang OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT result EQUAL 0 OR NOT IS_DIRECTORY "${ios_sdk}")
        message(FATAL_ERROR "The SDK ${ios_sdk_name} isn't there (Xcode, xcode-select)")
    endif()
    set(ios_toolchain ${NIDIUM_DEPS_DIR}/.toolchain)
    foreach(tool cc c++)
        set(compiler "${ios_clang}")
        if(tool STREQUAL "c++")
            set(compiler "${ios_clang}++")
        endif()
        file(WRITE ${ios_toolchain}/${tool}
            "#!/bin/sh\nexec '${compiler}' -target ${ios_triple} -isysroot '${ios_sdk}' \"$@\"\n")
        file(CHMOD ${ios_toolchain}/${tool} PERMISSIONS
            OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    endforeach()

    # The standard library of Rust for iOS only comes with rustup (Homebrew's Rust has none) : the
    # toolchain of the same version as the cargo of the PATH, first in the PATH of the dependencies
    execute_process(COMMAND rustc --version OUTPUT_VARIABLE rust_version OUTPUT_STRIP_TRAILING_WHITESPACE)
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" rust_version "${rust_version}")
    set(NIDIUM_RUST_TOOLCHAIN "${rust_version}" CACHE STRING "The toolchain of rustup the dependencies of iOS are built with")
    find_program(NIDIUM_RUSTUP rustup PATHS /opt/homebrew/opt/rustup/bin $ENV{HOME}/.cargo/bin)
    if(NOT NIDIUM_RUSTUP)
        message(FATAL_ERROR "iOS needs rustup (brew install rustup), then : rustup toolchain install "
            "${NIDIUM_RUST_TOOLCHAIN} --profile minimal --target ${NIDIUM_RUST_TARGET}")
    endif()
    execute_process(COMMAND ${NIDIUM_RUSTUP} run ${NIDIUM_RUST_TOOLCHAIN} rustc --print sysroot
        OUTPUT_VARIABLE rust_sysroot OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE result)
    if(NOT result EQUAL 0 OR NOT IS_DIRECTORY "${rust_sysroot}/lib/rustlib/${NIDIUM_RUST_TARGET}")
        message(FATAL_ERROR "The Rust of iOS isn't installed : rustup toolchain install "
            "${NIDIUM_RUST_TOOLCHAIN} --profile minimal --target ${NIDIUM_RUST_TARGET}")
    endif()

    set(NIDIUM_DEPS_ENV
        CC=${ios_toolchain}/cc CXX=${ios_toolchain}/c++
        # The ones the crates of Rust use for what they build for the machine that builds
        HOST_CC=/usr/bin/cc HOST_CXX=/usr/bin/c++
        # For the scripts of tools/ (and in the keys of the builds : another target, another build)
        NIDIUM_IOS_TRIPLE=${ios_triple} NIDIUM_IOS_SDK=${ios_sdk} NIDIUM_RUST_TARGET=${NIDIUM_RUST_TARGET})
    string(APPEND cmake_configure " -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_SYSTEM_PROCESSOR=arm64"
        " -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_SYSROOT='${ios_sdk}'"
        " -DCMAKE_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
    # The minimum version for rustc and the cc crate. Only theirs : the clang of Xcode builds for iOS
    # whatever it builds when it's in the environment, the tools a build makes for itself included
    set(rust_ios_env IPHONEOS_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET})
    # Before the rest of the PATH (NidiumDependency.cmake) : its cargo and rustc
    set(NIDIUM_DEPS_PATH ${rust_sysroot}/bin)
    set(autoconf_host " --host=aarch64-apple-darwin")
else()
    set(NIDIUM_DEPS_ENV CC=${CMAKE_C_COMPILER} CXX=${CMAKE_CXX_COMPILER})
    if(APPLE)
        set(min_version -mmacosx-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET})
        list(APPEND NIDIUM_DEPS_ENV
            MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}
            CPPFLAGS=${min_version} CXXFLAGS=${min_version} LDFLAGS=${min_version})
    endif()
endif()
set(cmake_build "'${CMAKE_COMMAND}' --build . --parallel ${NIDIUM_JOBS}")

function(cmake_options out value)
    set(options "")
    foreach(option ${ARGN})
        string(APPEND options " -D${option}=${value}")
    endforeach()
    set(${out} "${options}" PARENT_SCOPE)
endfunction()

# --- Network (src/libapenetwork) -----------------------------------------------------

if(WIN32)
    set(zlib_build BUILD_DIR out
        BUILD "${cmake_configure} -DZLIB_BUILD_SHARED=OFF -DZLIB_BUILD_TESTING=OFF -DZLIB_INSTALL=OFF .."
              "${cmake_build}")
    set(zlib_library out/zs.lib)
else()
    set(zlib_build BUILD "./configure --static" "${make}")
    set(zlib_library libz.a)
endif()
nidium_dependency(zlib VERSION 1.4
    URL https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.gz
    SHA256 02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584
    ${zlib_build}
    INCLUDES .
    LIBRARIES ${zlib_library})

# DNS on Linux: elsewhere, the resolver of the system (ape_dns.c)
if(NOT APPLE AND NOT WIN32)
    nidium_dependency(c-ares VERSION 1.34.9
        URL https://github.com/c-ares/c-ares/releases/download/v1.34.9/c-ares-1.34.9.tar.gz
        SHA256 9364b70a12eb59a06830fb488d9357f90100dff0d98b23ea3593a183d43e6f2f
        BUILD "./configure --enable-shared=no --disable-tests${autoconf_host}"
              "${make}"
        INCLUDES include
        LIBRARIES src/lib/.libs/libcares.a)
endif()

# TLS and crypto.subtle (Binding/JSCrypto.cpp). no-deprecated : only the current API is built, see
# OPENSSL_NO_DEPRECATED
set(openssl_options "no-shared no-tests no-docs no-deprecated")
# What TLS with the servers of today never uses, and nidium neither : the linker keeps what the
# tables of the library name, whether it's called or not (1.2 MB, half of it the curve of SM2).
# Kept : what TLS 1.2 and 1.3 negotiate (AES, ChaCha20, the curves, RSA, DH, ML-KEM, the
# post-quantum signatures), and DES and scrypt, which the keys of PEM files are encrypted with.
string(APPEND openssl_options
    " no-quic no-dtls no-sctp no-srp no-cms no-ts no-ct no-cmp no-ocsp no-comp no-rfc3779"
    " no-sm2 no-sm3 no-sm4 no-gost no-idea no-rc2 no-rc4 no-rc5 no-bf no-cast no-seed"
    " no-camellia no-aria no-md4 no-mdc2 no-whirlpool no-rmd160 no-dsa no-ec2m no-argon2"
    " no-siv no-ocb no-legacy no-ssl-trace no-ui-console")
if(NOT APPLE AND NOT WIN32)
    string(APPEND openssl_options " -fPIC")
endif()
# Its target, where it isn't the machine that builds (the compiler is the one of NIDIUM_DEPS_ENV)
set(openssl_target "")
if(NIDIUM_IOS AND NIDIUM_RUST_TARGET MATCHES "sim$")
    set(openssl_target " iossimulator-arm64-xcrun")
elseif(NIDIUM_IOS)
    set(openssl_target " ios64-xcrun")
endif()
set(openssl_build BUILD "./Configure${openssl_target} ${openssl_options}" "${make} build_libs")
if(WIN32)
    # Its scripts need a Perl of Windows (the one of Git gives paths of its own), and nmake
    find_program(NIDIUM_WINDOWS_PERL perl PATHS C:/msys64/ucrt64/bin C:/Strawberry/perl/bin NO_DEFAULT_PATH REQUIRED)
    get_filename_component(nasm_dir "${NIDIUM_PROGRAM_nasm}" DIRECTORY)
    set(openssl_build
        BUILD "export PATH=\"$(cygpath -u '${nasm_dir}'):$PATH\""
              # (an option that starts with a slash is a path for the shell of Git)
              "'${NIDIUM_WINDOWS_PERL}' Configure VC-WIN64A ${openssl_options} CC=clang-cl -MT"
              "nmake -nologo build_libs")
endif()
nidium_dependency(openssl VERSION 4.1.1
    URL https://github.com/openssl/openssl/releases/download/openssl-4.1.1/openssl-4.1.1.tar.gz
    SHA256 cb6a1080edd2f71fd0cf785d57df479fe67998aa166151f407cb50e50db8fc62
    ${openssl_build}
    INCLUDES include
    LIBRARIES libssl${a} libcrypto${a})
if(WIN32)
    target_link_libraries(dep::openssl INTERFACE ws2_32 crypt32 advapi32 user32)
endif()

# --- Core ----------------------------------------------------------------------------

# V8 has no release and no archive : fetch.sh gets a commit with git (the branch of Chrome 159,
# as Skia, ANGLE and Dawn) and what its DEPS file names of the other repositories, build.sh
# builds it with its own build files (GN) and the compiler of the system. The debug
# configuration of nidium has a debug build of the engine : the checks of its API.
set(v8 ${CMAKE_SOURCE_DIR}/tools/v8)
if(NIDIUM_IOS AND NIDIUM_RUST_TARGET MATCHES "sim$")
    set(v8_variant ios-sim)
elseif(NIDIUM_IOS)
    set(v8_variant ios)
elseif(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(v8_variant debug)
else()
    set(v8_variant release)
endif()
nidium_dependency(v8 VERSION 15.9.128
    FETCH "'${v8}/fetch.sh' ac27cdef9f6b34eb0df0842974001cc4fcca4dbc"
    FETCH_WATCH ${v8}/fetch.sh
    PATCHES ${patches}/v8_sha256.patch
    VARIANT ${v8_variant}
    BUILD "'${v8}/build.sh' ${v8_variant}"
    WATCH ${v8}/build.sh ${v8}/cc.sh
    # The second one has v8-gn.h : what the library was built with, for its headers
    INCLUDES include out/${v8_variant}/gen/include
    LIBRARIES out/${v8_variant}/obj/${lib}v8_monolith${a})
target_compile_definitions(dep::v8 INTERFACE V8_GN_HEADER)
if(APPLE)
    # The time zones of abseil, which comes with V8
    target_link_libraries(dep::v8 INTERFACE "-framework CoreFoundation")
    if(NIDIUM_IOS)
        # From iOS 17.4 V8 calls the write protection of the code of BrowserEngineCore (a framework of
        # the SDK). Without JIT it makes no code, but it links them
        target_link_libraries(dep::v8 INTERFACE "-framework BrowserEngineCore")
    endif()
elseif(WIN32)
    target_link_libraries(dep::v8 INTERFACE advapi32 dbghelp shlwapi user32 winmm)
else()
    target_link_libraries(dep::v8 INTERFACE -lpthread -ldl -latomic)
endif()

cmake_options(leveldb_options OFF
    LEVELDB_BUILD_TESTS LEVELDB_BUILD_BENCHMARKS LEVELDB_INSTALL
    HAVE_SNAPPY HAVE_CRC32C HAVE_TCMALLOC BUILD_SHARED_LIBS)
if(WIN32)
    # It's built with -Werror, and the headers of Microsoft call strdup() deprecated
    string(APPEND leveldb_options " -DCMAKE_CXX_FLAGS=-Wno-deprecated-declarations")
endif()
nidium_dependency(leveldb VERSION 1.23
    URL https://github.com/google/leveldb/archive/99b3c03b3284f5886f9ef9a4ef703d57373e61be.tar.gz
    SHA256 bc87b9bbc5674c91246a89813355e78401759761342cc049e1c3d56350a8a9d1
    BUILD_DIR out
    BUILD "${cmake_configure} -DCMAKE_POLICY_VERSION_MINIMUM=3.5 ${leveldb_options} .."
          "${cmake_build} --target leveldb"
    INCLUDES include
    LIBRARIES out/${lib}leveldb${a})

# ctypes (Binding/JSCTypes.cpp) : macOS and Linux have it
if(WIN32)
    nidium_dependency(libffi VERSION 3.8.3
        URL https://github.com/libffi/libffi/releases/download/v3.8.3/libffi-3.8.3.tar.gz
        SHA256 ec4eced49619165c5a18a66b00a0a501250e74eb1b0e7b6547c8beabf95a98e2
        BUILD_DIR out
        BUILD "${cmake_configure} -DFFI_SRC='${NIDIUM_DEPS_DIR}/libffi' -DFFI_VERSION=3.8.3 '${CMAKE_SOURCE_DIR}/cmake/ffi'"
              "${cmake_build}"
        WATCH ${CMAKE_SOURCE_DIR}/cmake/ffi
        INCLUDES out/include
        LIBRARIES out/ffi.lib)
    target_compile_definitions(dep::libffi INTERFACE FFI_STATIC_BUILD)
endif()

# The parser of HTTP : its release branch has the generated sources, which are
# compiled in libnidiumcore
nidium_dependency(llhttp VERSION 9.5.0
    URL https://github.com/nodejs/llhttp/archive/ef74aca5c673d6f682214a63ec9f5d23aff977f4.tar.gz
    SHA256 00f3865dca2eefc444a0ba8fa030bc91a0b314e1de79b0463429261f41252822
    INCLUDES include
    FILES src/api.c src/http.c src/llhttp.c)

# What HTTP responses are compressed with, besides gzip : only the decoder, also
# compiled in libnidiumcore
nidium_dependency(brotli VERSION 1.2.1
    URL https://github.com/google/brotli/archive/db24a98aed38a16de78cc05ca15cdd8dc2a0d92d.tar.gz
    SHA256 113b9685dfc14dd2f3360d077283266eec2fbdfb0fe3e5600f11be151da0d68e
    INCLUDES c/include
    FILES c/dec/decode.c)

# The streams of Node.js, as it gives them to the other platforms : JS, embedded
# (src/Binding/node/stream.js)
nidium_dependency(readable-stream VERSION 4.8.0
    URL https://registry.npmjs.org/readable-stream/-/readable-stream-4.8.0.tgz
    SHA256 318f45395a1e1f4dab40782dbbd81ec07029b5d5c9afbbf9620c6129e95a67df
    FILES lib/stream.js)

# The parser of URLs (the one of Node, https://github.com/ada-url/ada) : the
# two files of its releases, also compiled in libnidiumcore
nidium_dependency(ada VERSION 4.1.1
    URL https://github.com/ada-url/ada/releases/download/v4.1.1/singleheader.zip
    SHA256 d87de673260243306f2a20d3a761de7cca8119b9491ac6b4ccdb3c88d731ef5c
    INCLUDES .
    FILES ada.cpp)

# Also compiled in libnidiumcore
nidium_dependency(jsoncpp VERSION 1.9.8
    URL https://github.com/open-source-parsers/jsoncpp/archive/8519b8381f3c741ad1421f88237b1deda0b11412.tar.gz
    SHA256 d9008556c83a4be2827e126643e5037a09dede2f6c312bd6a8da7a7d3b1d0298
    BUILD "'${Python3_EXECUTABLE}' amalgamate.py"
    INCLUDES dist
    FILES dist/jsoncpp.cpp)

if(NIDIUM_UNIT_TESTS)
    # googletest and the tests share the code of the standard containers (a std::vector<int> of a
    # test is the one googletest uses), and the address sanitizer changes it : both are built with it.
    set(gtest_out out)
    set(gtest_variant "")
    set(gtest_flags "")
    if(NIDIUM_SANITIZE MATCHES "address")
        set(gtest_out out-asan)
        set(gtest_variant VARIANT asan)
        set(gtest_flags " -DCMAKE_CXX_FLAGS=-fsanitize=address")
    endif()
    nidium_dependency(gtest VERSION 1.17.0
        URL https://github.com/google/googletest/releases/download/v1.17.0/googletest-1.17.0.tar.gz
        SHA256 65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
        ${gtest_variant}
        BUILD_DIR ${gtest_out}
        BUILD "${cmake_configure}${gtest_flags} -DBUILD_GMOCK=OFF -DINSTALL_GTEST=OFF .."
              "${cmake_build}"
        INCLUDES googletest/include
        LIBRARIES ${gtest_out}/lib/${lib}gtest_main${a} ${gtest_out}/lib/${lib}gtest${a})
endif()

if(NOT NIDIUM_FRONTEND)
    return()
endif()

# --- Frontend ------------------------------------------------------------------------

nidium_dependency(rapidxml VERSION 1.13
    URL https://downloads.sourceforge.net/project/rapidxml/rapidxml/rapidxml%201.13/rapidxml-1.13.zip
    SHA256 c3f0b886374981bb20fabcf323d755db4be6dba42064599481da64a85f5b3571
    INCLUDES .)

# The text shaper used by Skia (skparagraph), at the commit Skia m159 uses. Only its
# sources : cmake/skia compiles them in libskia.a
nidium_dependency(harfbuzz VERSION 13.1.0
    URL https://github.com/harfbuzz/harfbuzz/archive/9cb1fee51069b206effb4736e443b038d230789d.tar.gz
    SHA256 3452a7e5d7297d8526ae4bcc59c9913b9141cc3bc45204d250016e5ba528e612)

# The allocator of the Vulkan backend of Skia (Linux), at the commit Skia m159 uses : a header,
# cmake/skia compiles it in libskia.a
set(skia_vulkan)
if(NOT APPLE AND NOT WIN32)
    nidium_dependency(vulkanmemoryallocator VERSION eb744ea7
        URL https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator/archive/eb744ea7a2b17040121b4bbb4d6f9e8a77e3cae7.tar.gz
        SHA256 882fcdc62506062c8f7b1e05194ac9d71b7df52ddf10d51d6bd31ce1eb8717a2)
    set(skia_vulkan vulkanmemoryallocator)
endif()

# WebGPU : Dawn, at the head of its branch for the release of Chrome that Skia and ANGLE
# are the ones of (chromium/8154, Chrome 159). Fetched with git (tools/dawn/fetch.sh) :
# it has no archive, and its third party sources are other repositories. Built with its
# own CMake files as one static library (Tint, the WGSL compiler, and abseil are in it),
# with the Metal backend only : no SPIR-V, no other shading language, no tool.
# Its abseil gets a namespace of its own (absl::dawn_absl) : V8 has abseil too, another
# build of the same names, and the linker would keep one function of each for both
# (the baseline compiler of V8 then crashed in a hash table of the other).
#
# On Windows it's what Graphite draws with (NIDIUM_DAWN) : Direct3D 11 and 12, with the compiler of shaders of the
# system (d3dcompiler_47.dll : FXC).
if(NIDIUM_FRONTEND AND (NIDIUM_WEBGPU OR NIDIUM_DAWN))
    if(NOT APPLE AND NOT WIN32)
        message(FATAL_ERROR "NIDIUM_WEBGPU is for macOS, iOS and Windows")
    endif()
    cmake_options(dawn_off OFF
        DAWN_ENABLE_NULL DAWN_ENABLE_VULKAN DAWN_ENABLE_DESKTOP_GL DAWN_ENABLE_OPENGLES
        DAWN_ENABLE_WEBGPU_ON_WEBGPU DAWN_ENABLE_SPIRV_VALIDATION DAWN_BUILD_SAMPLES
        DAWN_BUILD_TESTS DAWN_BUILD_PROTOBUF DAWN_USE_GLFW DAWN_ENABLE_INSTALL DAWN_ENABLE_PIC
        DAWN_FETCH_DEPENDENCIES
        TINT_BUILD_TESTS TINT_BUILD_CMD_TOOLS TINT_BUILD_SPV_READER TINT_BUILD_SPV_WRITER
        TINT_BUILD_GLSL_WRITER TINT_BUILD_GLSL_VALIDATOR TINT_BUILD_HLSL_WRITER
        TINT_BUILD_IR_BINARY BUILD_SHARED_LIBS)
    if(WIN32)
        # (its C++ module isn't used, and only some versions of CMake can build it with clang-cl)
        cmake_options(dawn_windows_off OFF DAWN_USE_BUILT_DXC DAWN_USE_WINDOWS_UI TINT_BUILD_MSL_WRITER
            DAWN_SUPPORTS_CXX_MODULES)
        string(APPEND dawn_off "${dawn_windows_off}")
        # The last value given is the one that counts. Without DAWN_FORCE_SYSTEM_COMPONENT_LOAD it looks for a d3dcompiler_47.dll next to the executable
        cmake_options(dawn_on ON DAWN_ENABLE_D3D11 DAWN_ENABLE_D3D12 TINT_BUILD_WGSL_READER TINT_BUILD_HLSL_WRITER
            DAWN_FORCE_SYSTEM_COMPONENT_LOAD ABSL_MSVC_STATIC_RUNTIME)
    else()
        cmake_options(dawn_on ON DAWN_ENABLE_METAL TINT_BUILD_WGSL_READER TINT_BUILD_MSL_WRITER)
    endif()
    set(dawn ${CMAKE_SOURCE_DIR}/tools/dawn)
    set(dawn_patches "")
    set(dawn_fetch "'${dawn}/fetch.sh'")
    if(NIDIUM_IOS)
        set(dawn_link "-framework Metal" "-framework IOSurface" "-framework QuartzCore" "-framework UIKit")
        # Dawn gives no vendor to a GPU of iOS (0, no name, and none of what it does for Apple's GPUs): every one
        # is Apple's. Only on iOS, so that the desktop doesn't fetch and build Dawn again for nothing
        set(dawn_patches PATCHES ${patches}/dawn_ios_vendor.patch)
    elseif(WIN32)
        set(dawn_link dxguid onecore)
        # The shell of Git gives git.exe "/webgpu.idl" as a path of Windows otherwise
        set(dawn_fetch "MSYS_NO_PATHCONV=1 ${dawn_fetch}")
    else()
        set(dawn_link "-framework Metal" "-framework IOSurface" "-framework QuartzCore"
            "-framework Cocoa" "-framework IOKit")
    endif()
    nidium_dependency(dawn VERSION chromium/8154
        FETCH "${dawn_fetch} 0628d9c29036aa59b0a6a27b9586ae8bf5340719"
        FETCH_WATCH ${dawn}/fetch.sh
        ${dawn_patches}
        BUILD_DIR out
        BUILD "perl -pi -e 's/^(#define ABSL_OPTION_USE_INLINE_NAMESPACE) 0/$1 1/' ../third_party/abseil-cpp/absl/base/options.h"
              "perl -pi -e 's/^(#define ABSL_OPTION_INLINE_NAMESPACE_NAME) head/$1 dawn_absl/' ../third_party/abseil-cpp/absl/base/options.h"
              "${cmake_configure_cl} ${dawn_off} ${dawn_on} -DDAWN_BUILD_MONOLITHIC_LIBRARY=STATIC .."
              "${cmake_build} --target webgpu_dawn"
        INCLUDES include out/gen/include
        LIBRARIES out/src/dawn/native/${lib}webgpu_dawn${a}
        FILES src/dawn/dawn.json third_party/gpuweb/webgpu.idl
        LINK ${dawn_link})
endif()

# Skia and ANGLE : the same branch of Chrome (m159 is chromium/8154), from their mirrors
# on GitHub because the archives of googlesource.com aren't stable.
set(skia_url https://github.com/google/skia/archive/0cd6a16081498b2188f2ddb680e7d17f2e951fe5.tar.gz)
set(skia_sha256 7b00ec4c7dfd46a070572df7a5b397a569641bceb36c7c009d1a800e8ee79480)
# With the address sanitizer the headers of Skia add a member to its arrays
# (SK_SANITIZE_ADDRESS) : nidium needs a Skia built with it too, kept next to the
# normal one.
set(skia_out out/Static)
set(skia_variant "")
set(skia_flags "")
if(NIDIUM_SANITIZE MATCHES "address")
    set(skia_out out/Static-asan)
    set(skia_variant VARIANT asan)
    foreach(lang C CXX OBJC OBJCXX)
        string(APPEND skia_flags " -DCMAKE_${lang}_FLAGS=-fsanitize=address")
    endforeach()
endif()
# Another library too : it has Graphite besides, and the public headers change with it
if(NIDIUM_GRAPHITE)
    string(APPEND skia_out -graphite)
    if(NIDIUM_SANITIZE MATCHES "address")
        set(skia_variant VARIANT asan-graphite)
    else()
        set(skia_variant VARIANT graphite)
    endif()
    string(APPEND skia_flags " -DSKIA_GRAPHITE=ON")
endif()
# And another one, with the backend of Graphite for Dawn, whose headers it's built with
set(skia_dawn "")
if(NIDIUM_DAWN)
    string(APPEND skia_out -dawn)
    string(REGEX REPLACE "graphite$" "graphite-dawn" skia_variant "${skia_variant}")
    string(APPEND skia_flags " -DSKIA_DAWN=ON -DDAWN_SRC='${NIDIUM_DEPS_DIR}/dawn'")
    set(skia_dawn dawn)
endif()
set(skia_images "")
if(NIDIUM_IOS)
    # What AppKit brings on macOS : fonts, images
    set(skia_link "-framework Metal" "-framework Foundation" "-framework CoreText" "-framework CoreGraphics"
        "-framework ImageIO" "-framework CoreFoundation" "-framework MobileCoreServices")
elseif(APPLE)
    set(skia_link "-framework Metal" "-framework Foundation")
else()
    # The libraries Skia decodes and encodes images with on Linux and Windows (CoreGraphics does it on macOS).
    # Not the ones of the system : their names differ from a distribution to the other
    # (libjpeg.so.8 for Debian and Ubuntu, libjpeg.so.62 for the others), and an executable
    # linked with one doesn't start where the other is.
    set(image_options "-DCMAKE_POSITION_INDEPENDENT_CODE=ON -DBUILD_SHARED_LIBS=OFF")
    set(png_library out/libpng16.a)
    set(jpeg_library out/libjpeg.a)
    set(libm -lm)
    if(WIN32)
        set(png_library out/libpng16_static.lib)
        set(jpeg_library out/jpeg-static.lib)
        set(libm "")
    endif()
    nidium_dependency(libpng VERSION 1.6.59
        URL https://github.com/pnggroup/libpng/archive/cd952f49f95bb27154ae77dbb103032d95f6e580.tar.gz
        SHA256 ef1bccad2b2a58eb3c09e06ffe3b72b8604abda8b5011e4c4bb5391989040f26
        DEPENDS zlib
        BUILD_DIR out
        BUILD "${cmake_configure_cl} ${image_options} -DPNG_SHARED=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF -DZLIB_INCLUDE_DIR='${NIDIUM_DEPS_DIR}/zlib' -DZLIB_LIBRARY='${NIDIUM_DEPS_DIR}/zlib/${zlib_library}' .."
              "${cmake_build} --target png_static"
        INCLUDES . out
        LIBRARIES ${png_library}
        LINK dep::zlib ${libm})
    nidium_dependency(libjpeg-turbo VERSION 3.2.2
        URL https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.2.2/libjpeg-turbo-3.2.2.tar.gz
        SHA256 6d47c2b56790451c118a7a5d6a905c7a0f0ca51ba7adeaf5321f576d95ed385a
        BUILD_DIR out
        BUILD "${cmake_configure_cl} ${image_options} -DENABLE_SHARED=OFF -DWITH_TURBOJPEG=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF .."
              "${cmake_build} --target jpeg-static"
        INCLUDES src out
        LIBRARIES ${jpeg_library})
    cmake_options(webp_options OFF
        WEBP_BUILD_ANIM_UTILS WEBP_BUILD_CWEBP WEBP_BUILD_DWEBP WEBP_BUILD_GIF2WEBP WEBP_BUILD_IMG2WEBP
        WEBP_BUILD_VWEBP WEBP_BUILD_WEBPINFO WEBP_BUILD_WEBPMUX WEBP_BUILD_EXTRAS)
    nidium_dependency(libwebp VERSION 1.6.0
        URL https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.6.0.tar.gz
        SHA256 e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564
        BUILD_DIR out
        BUILD "${cmake_configure_cl} ${image_options} ${webp_options} .."
              "${cmake_build}"
        INCLUDES src
        LIBRARIES out/libwebpmux${a} out/libwebpdemux${a} out/libwebp${a} out/libsharpyuv${a}
        LINK ${libm})
    set(skia_images libpng libjpeg-turbo libwebp)

    # What cmake/skia builds it with on Linux besides : FreeType and fontconfig for the
    # fonts, GLX for OpenGL, and the ICU of the system, which it loads (dlopen)
    if(WIN32)
        # DirectWrite
        set(skia_link dep::libpng dep::libjpeg-turbo dep::libwebp dwrite usp10 ole32 user32 gdi32)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SKIA_SYSTEM REQUIRED IMPORTED_TARGET freetype2 fontconfig gl)
        set(skia_link dep::libpng dep::libjpeg-turbo dep::libwebp PkgConfig::SKIA_SYSTEM ${CMAKE_DL_LIBS})
    endif()
endif()
# cmake/skia replaces GN : no depot_tools, no third party sources.
# The bidi files of ICU are the ones that come with V8 (fetched above ; not a
# dependency of the build, which would build Skia again for each variant of V8)
string(CONCAT skia_text " -DHARFBUZZ_SRC='${NIDIUM_DEPS_DIR}/harfbuzz'"
    " -DICU_SRC='${NIDIUM_DEPS_DIR}/v8/third_party/icu/source'")
if(skia_vulkan)
    string(APPEND skia_text " -DVMA_SRC='${NIDIUM_DEPS_DIR}/vulkanmemoryallocator'")
endif()
if(skia_images)
    string(APPEND skia_text " -DIMAGES_SRC='${NIDIUM_DEPS_DIR}'")
endif()
nidium_dependency(skia VERSION m159
    URL ${skia_url}
    SHA256 ${skia_sha256}
    PATCHES ${patches}/skia_tokenizer.patch ${patches}/skia_emoji.patch ${patches}/skia_word_breaking.patch
            ${patches}/skia_graphite_dependencies.patch ${patches}/skia_lost_device.patch
            ${patches}/skia_font_faces.patch ${patches}/skia_line_height.patch
    ${skia_variant}
    BUILD_DIR ${skia_out}
    BUILD "${cmake_configure}${skia_flags} -DSKIA_SRC='${NIDIUM_DEPS_DIR}/skia'${skia_text} '${CMAKE_SOURCE_DIR}/cmake/skia'"
          "${cmake_build}"
    DEPENDS harfbuzz ${skia_vulkan} ${skia_images} ${skia_dawn}
    WATCH ${CMAKE_SOURCE_DIR}/cmake/skia
    LIBRARIES ${skia_out}/${lib}skia${a}
    LINK ${skia_link})
# The first directory has the SkUserConfig.h of nidium, which replaces the one of Skia
target_include_directories(dep::skia INTERFACE
    ${CMAKE_SOURCE_DIR}/cmake/skia/config ${NIDIUM_DEPS_DIR}/skia)

# The shader translator, and the GLES implementation (EGL_Xxx() and GL_Xxx() functions, with a
# WebGL mode) : on Metal on macOS, on the OpenGL ES of the system on Linux, see cmake/angle
#
# With the address sanitizer, ANGLE is built with it too : the containers of the C++
# library are annotated by the code that fills them, and the functions of
# std::vector<> of nidium and ANGLE are the same ones once linked ("container-overflow"
# reported in EGL_Initialize() otherwise).
set(angle_out out/Release)
set(angle_variant)
set(angle_patches)
set(angle_flags)
if(NIDIUM_FRONTEND AND "${NIDIUM_SANITIZE}" MATCHES "address")
    set(angle_out out/Release-asan)
    set(angle_variant VARIANT asan)
    foreach(lang C CXX OBJCXX)
        string(APPEND angle_flags " -DCMAKE_${lang}_FLAGS=-fsanitize=address")
    endforeach()
endif()
if(NIDIUM_IOS)
    set(angle_metal ${angle_out}/libangle_metal.a)
    set(angle_metal_includes ${angle_out}/include)
    set(angle_link LINK "-framework Metal" "-framework IOSurface" "-framework QuartzCore"
                        "-framework UIKit")
elseif(APPLE)
    set(angle_metal ${angle_out}/libangle_metal.a)
    set(angle_metal_includes ${angle_out}/include)
    set(angle_link LINK "-framework Metal" "-framework IOSurface" "-framework QuartzCore"
                        "-framework Cocoa" "-framework IOKit")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The GLES implementation on the OpenGL ES of the system, whose EGL it loads (dlopen)
    set(angle_metal ${angle_out}/libangle_gl.a)
    set(angle_metal_includes ${angle_out}/include)
    set(angle_link LINK ${CMAKE_DL_LIBS})
    set(angle_patches PATCHES ${patches}/angle_linux_share.patch)
elseif(WIN32)
    set(angle_metal ${angle_out}/angle_d3d11.lib)
    set(angle_metal_includes ${angle_out}/include)
    set(angle_link LINK d3d9 dxguid setupapi user32 gdi32)
    # Only there, so that the others don't build ANGLE again for nothing
    set(angle_patches PATCHES ${patches}/angle_d3d_opaque_surface.patch)
else()
    set(angle_metal)
    set(angle_metal_includes)
    set(angle_link)
endif()
nidium_dependency(angle VERSION chromium/8154
    URL https://github.com/google/angle/archive/a7c669049dfa4981aa817c3132148d7e765645e2.tar.gz
    SHA256 7f361057b062512e26ab17a5b0a2f1b6d4a7003c76cbeab02fd504c28bec7090
    ${angle_patches}
    BUILD_DIR ${angle_out}
    BUILD "${cmake_configure}${angle_flags} -DANGLE_SRC='${NIDIUM_DEPS_DIR}/angle' -DZLIB_INCLUDE='${NIDIUM_DEPS_DIR}/zlib' '${CMAKE_SOURCE_DIR}/cmake/angle'"
          "${cmake_build}"
    DEPENDS zlib
    WATCH ${CMAKE_SOURCE_DIR}/cmake/angle
    ${angle_variant}
    INCLUDES include ${angle_metal_includes}
    LIBRARIES ${angle_metal} ${angle_out}/${lib}translator${a} ${angle_out}/${lib}preprocessor${a}
              ${angle_out}/${lib}angle_common${a}
    ${angle_link})

# Stylo, the style engine of Servo and Firefox, is what styles everything nidium displays from stylesheets: a part of
# the frontend, not an option. Behind the C interface of its host (tools/stylo-host, Rust) : built by cargo as a static library, with
# the crates its Cargo.lock names (--locked : these versions and checksums, or nothing), which are downloaded
# when cmake configures. Its sources are the ones of nidium : nothing is fetched but the crates.
if(NIDIUM_FRONTEND)
    # Stylo itself, at the commit tools/stylo-host/Cargo.toml names, patched : the device of Servo has no
    # safe area (env(safe-area-inset-*) was 0), the embedder gives it now (MediaData::safe_area_insets) ; and
    # a page that doesn't say it can be dark (color-scheme: normal) has the light system colors whatever the
    # system prefers, as in browsers (Stylo followed the preference). backdrop-filter also takes the effects of nidium
    # (Graphics/EffectLibrary.h), which are told to it. And a rule in a @scope whose root isn't around an element is skipped
    # at once.
    # Cargo builds the crates of this repository from here instead of their git source ([patch], given on
    # its command line : the directory of the dependencies isn't always the same)
    nidium_dependency(stylo VERSION 1660a7f
        URL https://github.com/servo/stylo/archive/1660a7f8b08e3e3f48d1546b88d18b3c4c4011c6.tar.gz
        SHA256 3694a55b79b4e2f00920197ace6436291653430d58c6f4a7a4c993d96e1c182d
        PATCHES ${patches}/stylo_safe_area.patch ${patches}/stylo_color_scheme.patch
            ${patches}/stylo_animations.patch ${patches}/stylo_effects.patch
            ${patches}/stylo_scope.patch)
    set(stylo_patch "")
    foreach(crate
            stylo:style stylo_traits:style_traits stylo_dom:stylo_dom stylo_atoms:stylo_atoms
            stylo_derive:style_derive stylo_malloc_size_of:malloc_size_of stylo_static_prefs:stylo_static_prefs
            selectors:selectors servo_arc:servo_arc to_shmem:to_shmem to_shmem_derive:to_shmem_derive)
        string(REPLACE ":" ";" crate "${crate}")
        list(GET crate 0 name)
        list(GET crate 1 dir)
        string(APPEND stylo_patch
            " --config 'patch.\"https://github.com/servo/stylo\".${name}.path=\"${NIDIUM_DEPS_DIR}/stylo/${dir}\"'")
    endforeach()

    set(stylo_host ${CMAKE_SOURCE_DIR}/tools/stylo-host)
    set(stylo_cargo "--release --locked --manifest-path '${stylo_host}/Cargo.toml'")
    set(stylo_library target/release/libnidium_stylo.a)
    if(NIDIUM_IOS)
        string(APPEND stylo_cargo " --target ${NIDIUM_RUST_TARGET}")
        set(stylo_library target/${NIDIUM_RUST_TARGET}/release/libnidium_stylo.a)
    endif()
    set(stylo_private)
    set(stylo_env "")
    if(WIN32)
        # What isn't the C interface isn't made local : COFF has no partial link. To see with the native modules
        set(stylo_library target/release/nidium_stylo.lib)
        # The linker by its name : the shell of Git has a "link" that isn't one. And the C library in the
        # executable, as the rest
        set(stylo_env "CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER=lld-link CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_RUSTFLAGS='-C target-feature=+crt-static' ")
    elseif(NOT APPLE)
        # Another Rust library has the standard library of Rust too (a native module made with
        # nidium_cargo_library()), and the linkers of Linux refuse a symbol that is there twice (the one of
        # macOS keeps the first) : what isn't the C interface is made local to this library
        set(stylo_library target/release/libnidium_stylo_c.a)
        set(stylo_private
            "ld -r --whole-archive target/release/libnidium_stylo.a -o target/release/nidium_stylo.o"
            "objcopy --wildcard --keep-global-symbol='nstylo_*' target/release/nidium_stylo.o"
            "rm -f ${stylo_library}"
            "ar rcs ${stylo_library} target/release/nidium_stylo.o"
            "rm target/release/nidium_stylo.o")
    endif()
    nidium_dependency(stylo-host VERSION 1660a7f
        FETCH "mkdir -p target"
        BUILD "cargo fetch --locked --manifest-path '${stylo_host}/Cargo.toml'${stylo_patch}"
              "${stylo_env}cargo rustc ${stylo_cargo}${stylo_patch} --lib --crate-type staticlib --target-dir target"
              ${stylo_private}
        # One unit for the whole library : what the C interface doesn't reach isn't kept. The executable exports
        # its symbols (-rdynamic, for the native modules), so its linker would keep everything : 13.7 MB of the
        # executable without this, 7 with.
        ENV CARGO_PROFILE_RELEASE_LTO=fat ${rust_ios_env}
        DEPENDS stylo
        WATCH ${stylo_host}/src ${stylo_host}/Cargo.toml ${stylo_host}/Cargo.lock
        LIBRARIES ${stylo_library})
    if(WIN32)
        # What the standard library of Rust calls
        target_link_libraries(dep::stylo-host INTERFACE kernel32 ntdll userenv ws2_32 dbghelp bcrypt advapi32)
    elseif(NOT APPLE)
        target_link_libraries(dep::stylo-host INTERFACE ${CMAKE_DL_LIBS} -lpthread -lm)
    endif()
endif()

# cmake/yoga : upstream builds with -Werror
nidium_dependency(yoga VERSION d2023f77
    URL https://github.com/facebook/yoga/archive/d2023f775376c1e8bf7895983a0f2d34052d22c1.tar.gz
    SHA256 877cb6235d68c0e491a78ae1b97733777a2b8a6ff4bf4ee77742e468b7600fdc
    PATCHES ${patches}/yoga_flex_items.patch ${patches}/yoga_rounding.patch
            ${patches}/yoga_rounding_edges.patch ${patches}/yoga_calc.patch
            ${patches}/yoga_inside.patch
    BUILD_DIR out
    BUILD "${cmake_configure} -DYOGA_SRC='${NIDIUM_DEPS_DIR}/yoga' '${CMAKE_SOURCE_DIR}/cmake/yoga'"
          "${cmake_build}"
    WATCH ${CMAKE_SOURCE_DIR}/cmake/yoga
    INCLUDES .
    LIBRARIES out/${lib}yogacore${a})

cmake_options(libzip_options OFF
    BUILD_SHARED_LIBS BUILD_TOOLS BUILD_REGRESS BUILD_OSSFUZZ BUILD_EXAMPLES BUILD_DOC
    ENABLE_BZIP2 ENABLE_LZMA ENABLE_ZSTD
    ENABLE_COMMONCRYPTO ENABLE_GNUTLS ENABLE_MBEDTLS ENABLE_OPENSSL ENABLE_WINDOWS_CRYPTO)
set(zlib ${NIDIUM_DEPS_DIR}/zlib)
set(zip_library out/lib/libzip.a)
if(WIN32)
    set(zip_library out/lib/zip.lib)
endif()
nidium_dependency(libzip VERSION 1.12.1
    URL https://libzip.org/download/libzip-1.12.1.tar.gz
        https://github.com/nih-at/libzip/releases/download/v1.12.1/libzip-1.12.1.tar.gz
    SHA256 3b66fe92cbc768d8d4d16e1427bfb7399e15d9c2795c2fc482e7b30a6332a422
    DEPENDS zlib
    BUILD_DIR out
    BUILD "${cmake_configure_cl} ${libzip_options} -DZLIB_INCLUDE_DIR='${zlib}' -DZLIB_LIBRARY='${zlib}/${zlib_library}' .."
          "${cmake_build} --target zip"
    INCLUDES lib out
    LIBRARIES ${zip_library}
    LINK dep::zlib)

# Window, events and OpenGL context only. Not on iOS, where the window is the one of UIKit (Interface/ios)
if(NOT NIDIUM_IOS)
cmake_options(sdl_options OFF
    SDL_SHARED SDL_TEST_LIBRARY SDL_TESTS SDL_EXAMPLES SDL_INSTALL
    SDL_AUDIO SDL_CAMERA SDL_JOYSTICK SDL_HAPTIC SDL_HIDAPI SDL_SENSOR SDL_GPU)
set(sdl_library out/libSDL3.a)
set(sdl_patches "")
if(WIN32)
    set(sdl_library out/SDL3-static.lib)
    # Only there : the others don't build SDL again for nothing
    set(sdl_patches PATCHES ${patches}/sdl_windows_no_title.patch)
endif()
nidium_dependency(SDL3 VERSION 3.4.22
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
    SHA256 60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    ${sdl_patches}
    BUILD_DIR out
    BUILD "${cmake_configure_cl} -DSDL_STATIC=ON ${sdl_options} .."
          "${cmake_build}"
    INCLUDES include
    LIBRARIES ${sdl_library})
if(APPLE)
    foreach(framework Carbon ForceFeedback UniformTypeIdentifiers Metal QuartzCore IOKit Cocoa)
        target_link_libraries(dep::SDL3 INTERFACE "-framework ${framework}")
    endforeach()
    target_link_libraries(dep::SDL3 INTERFACE -liconv)
elseif(WIN32)
    target_link_libraries(dep::SDL3 INTERFACE
        user32 gdi32 imm32 ole32 oleaut32 shell32 setupapi version uuid winmm advapi32 cfgmgr32)
endif()
endif()

if(NOT NIDIUM_AUDIO)
    return()
endif()

# --- Audio & video -------------------------------------------------------------------

# What plays the sound, see src/AV/AudioOutput.h. Only the one that is chosen is fetched
if(NIDIUM_AUDIO_BACKEND STREQUAL "audiounit")
    # iOS : the AudioUnit of the system and the session of the application (AV/AudioUnit.mm), nothing to fetch
    add_library(nidium-audiounit INTERFACE)
    target_link_libraries(nidium-audiounit INTERFACE
        "-framework AudioToolbox" "-framework AVFoundation" "-framework CoreAudio")
    add_library(dep::audio-output ALIAS nidium-audiounit)
elseif(NIDIUM_AUDIO_BACKEND STREQUAL "cubeb")
    # The audio output of Firefox. It has no release : a commit of its master branch (December 2026).
    # The resampler of speex comes with it.
    #
    # On macOS its backend is the one in Rust (NIDIUM_CUBEB_RUST), a repository of its own that cubeb
    # has as a submodule : it's fetched at the commit cubeb names, copied where cubeb expects it and
    # built by cargo, which downloads the crates its Cargo.lock names (one of them, coreaudio-sys,
    # generates its bindings with bindgen : it needs the libclang of Xcode). Without private APIs of
    # CoreAudio. The backend in C++, which cubeb says it will remove, is built too : cubeb falls back
    # on it if the first one can't start, and it's the only one with -DNIDIUM_CUBEB_RUST=OFF.
    #
    # On Linux : PulseAudio, ALSA, JACK or sndio, the ones whose headers are there, loaded when it
    # starts (LAZY_LOAD_LIBS). Its PulseAudio backend in Rust isn't built yet (never tried) :
    # https://github.com/mozilla/cubeb-pulse-rs at e5e0b0ba8b02f1d017ee2f3e2ec47c33da865131, the same way.
    cmake_options(cubeb_off OFF BUILD_SHARED_LIBS BUILD_TESTS BUILD_TOOLS USE_SANITIZERS)
    cmake_options(cubeb_on ON BUNDLE_SPEEX LAZY_LOAD_LIBS)
    set(cubeb_steps "")
    set(cubeb_depends "")
    # The two builds are kept next to each other
    set(cubeb_out out)
    set(cubeb_libraries "")
    if(NIDIUM_CUBEB_RUST AND APPLE)
        nidium_dependency(cubeb-coreaudio-rs VERSION 840f69c
            URL https://github.com/mozilla/cubeb-coreaudio-rs/archive/840f69c1b3f95accd582555e10abcef8ee67514b.tar.gz
            SHA256 e80092c428a7d0bd4dc010f879d9e1d7352b7b92c72c3af95cf4fbe598098283)
        set(cubeb_rust ../src/cubeb-coreaudio-rs)
        # --locked : the versions and the checksums of Cargo.lock, or nothing
        list(APPEND cubeb_steps
            "rm -rf ${cubeb_rust} && cp -R '${NIDIUM_DEPS_DIR}/cubeb-coreaudio-rs' ${cubeb_rust}"
            "cargo fetch --locked --manifest-path ${cubeb_rust}/Cargo.toml")
        string(APPEND cubeb_on " -DBUILD_RUST_LIBS=ON -DNO_PRIVATE_APIS_IN_COREAUDIO=ON")
        set(cubeb_depends DEPENDS cubeb-coreaudio-rs VARIANT rust)
        set(cubeb_out out-rust)
        list(APPEND cubeb_libraries src/cubeb-coreaudio-rs/target/release/libcubeb_coreaudio.a)
    else()
        string(APPEND cubeb_off " -DBUILD_RUST_LIBS=OFF")
    endif()
    # Its PulseAudio backend ended the process when the server told a negative latency
    set(cubeb_patches ${patches}/cubeb_pulse_latency.patch)
    nidium_dependency(cubeb VERSION a68c257
        URL https://github.com/mozilla/cubeb/archive/a68c2574424a06f2058936b3e9aaca0c6cc655d3.tar.gz
        SHA256 9fd956fccebeb1b89aa3f446ee4dc2e39a9da8d8649435745375892d142ae4f7
        PATCHES ${cubeb_patches}
        BUILD_DIR ${cubeb_out}
        BUILD ${cubeb_steps}
              "${cmake_configure}${cubeb_off}${cubeb_on} .."
              "${cmake_build} --target cubeb"
        ${cubeb_depends}
        INCLUDES include ${cubeb_out}/exports
        LIBRARIES ${cubeb_out}/${lib}cubeb${a} ${cubeb_libraries})
    if(APPLE)
        foreach(framework AudioUnit AudioToolbox CoreAudio CoreServices CoreFoundation)
            target_link_libraries(dep::cubeb INTERFACE "-framework ${framework}")
        endforeach()
    elseif(WIN32)
        # WASAPI
        target_link_libraries(dep::cubeb INTERFACE avrt ksuser ole32 oleaut32 user32 winmm)
    else()
        target_link_libraries(dep::cubeb INTERFACE ${CMAKE_DL_LIBS} -lpthread)
    endif()
    add_library(dep::audio-output ALIAS dep::cubeb)
else()
    # Its last release is from 2021
    set(portaudio_options
        "--disable-shared --enable-static --without-jack --without-asihpi --without-winapi")
    if(APPLE)
        string(APPEND portaudio_options " --disable-mac-universal")
    endif()
    nidium_dependency(portaudio VERSION 19.7.0
        URL https://files.portaudio.com/archives/pa_stable_v190700_20210406.tgz
        SHA256 47efbf42c77c19a05d22e627d42873e991ec0c1357219c0d74ce6a2948cb2def
        BUILD "sed -i.bak 's/ -Werror//' configure"
              "./configure ${portaudio_options}"
              "make -j1 lib/libportaudio.la"
        INCLUDES include
        LIBRARIES lib/.libs/libportaudio.a)
    if(APPLE)
        foreach(framework CoreAudio CoreAudioKit AudioToolbox AudioUnit)
            target_link_libraries(dep::portaudio INTERFACE "-framework ${framework}")
        endforeach()
    else()
        target_link_libraries(dep::portaudio INTERFACE -lasound)
    endif()
    add_library(dep::audio-output ALIAS dep::portaudio)
endif()

# What the microphones remove (echo, noise) and level, see src/AV/InputProcessing.h : the audio
# processing of WebRTC, from the release of PulseAudio's project, built by cmake/webrtc-audio-processing
# rather than by its Meson, with the few files of abseil it uses (abseil's release that its Meson
# asks for : its namespace, absl::lts_20240722, isn't the absl:: of the one V8 has).
nidium_dependency(abseil VERSION 20240722.0
    URL https://github.com/abseil/abseil-cpp/releases/download/20240722.0/abseil-cpp-20240722.0.tar.gz
    SHA256 f50e5ac311a81382da7fa75b97310e4b9006474f9560ac46f54a9967f07d4ae3
    INCLUDES .)
nidium_dependency(webrtc-audio-processing VERSION 2.1
    # (not an archive GitLab makes when it's asked : its checksum changes)
    URL https://freedesktop.org/software/pulseaudio/webrtc-audio-processing/webrtc-audio-processing-2.1.tar.xz
    SHA256 ae9302824b2038d394f10213cab05312c564a038434269f11dbf68f511f9f9fe
    # The fields of the vectors of Microsoft's compiler, that clang doesn't have
    PATCHES ${patches}/webrtc_clang_windows.patch
    BUILD_DIR out
    BUILD "${cmake_configure} -DWEBRTC_AP_SRC='${NIDIUM_DEPS_DIR}/webrtc-audio-processing' -DABSL_DIR='${NIDIUM_DEPS_DIR}/abseil' '${CMAKE_SOURCE_DIR}/cmake/webrtc-audio-processing'"
          "${cmake_build}"
    DEPENDS abseil
    WATCH ${CMAKE_SOURCE_DIR}/cmake/webrtc-audio-processing
    INCLUDES webrtc
    LIBRARIES out/${lib}webrtc-audio-processing${a})
target_link_libraries(dep::webrtc-audio-processing INTERFACE dep::abseil)
if(WIN32)
    target_compile_definitions(dep::webrtc-audio-processing INTERFACE WEBRTC_WIN)
    target_link_libraries(dep::webrtc-audio-processing INTERFACE winmm)
else()
    target_compile_definitions(dep::webrtc-audio-processing INTERFACE WEBRTC_POSIX
        $<IF:$<BOOL:${APPLE}>,WEBRTC_MAC,WEBRTC_LINUX>)
endif()

# Installed in out/ : the root of its sources can't be an include directory, its
# VERSION file would be included as <version> by the C++ library.
# Only what nidium plays is built (--disable-everything, then the lists) : the files of the web. FFmpeg has
# hundreds of decoders and demuxers, all referred to by its tables, which the linker therefore keeps :
# 15 MB of the executable with all of them. No encoder, no muxer, no device, no filter, and one protocol,
# "file" : a Video opens a file of the disk by its path, the rest is read by nidium (AVStreamReader). What a decoder needs of the rest (bitstream filters...) is selected
# by configure. A format that doesn't open ("Invalid data found when processing input") is a line to add here :
# `ffprobe` names its demuxer and its decoders.
set(ffmpeg_decoders
    # video. av1 has no decoder of its own, only the hardware one (macOS, Windows)
    h264 hevc vp8 vp9 av1 theora
    # audio
    aac aac_latm mp3float mp3 vorbis opus flac alac ac3 eac3
    pcm_alaw pcm_mulaw pcm_f32be pcm_f32le pcm_f64be pcm_f64le
    pcm_s16be pcm_s16be_planar pcm_s16le pcm_s16le_planar pcm_s24be pcm_s24le pcm_s24le_planar
    pcm_s32be pcm_s32le pcm_s32le_planar pcm_s8 pcm_s8_planar pcm_u8)
set(ffmpeg_parsers h264 hevc vp8 vp9 av1 vp3 aac aac_latm mpegaudio vorbis opus flac ac3)
set(ffmpeg_demuxers mov matroska ogg mp3 wav flac aac aiff)
list(JOIN ffmpeg_decoders "," ffmpeg_decoders)
list(JOIN ffmpeg_parsers "," ffmpeg_parsers)
list(JOIN ffmpeg_demuxers "," ffmpeg_demuxers)
string(JOIN " " ffmpeg_options
    "--prefix='${NIDIUM_DEPS_DIR}/ffmpeg/out'"
    "--disable-shared --disable-programs --disable-doc --disable-avdevice --disable-avfilter"
    "--disable-vaapi --disable-vdpau --disable-lzma --disable-bzlib --disable-network"
    "--disable-everything"
    "--enable-decoder=${ffmpeg_decoders}"
    "--enable-parser=${ffmpeg_parsers}"
    "--enable-demuxer=${ffmpeg_demuxers}"
    "--enable-protocol=file")
if(NIDIUM_IOS)
    # The compiler of NIDIUM_DEPS_ENV, for the target ; what FFmpeg builds for itself with the one of the machine
    string(APPEND ffmpeg_options " --enable-cross-compile --target-os=darwin --arch=aarch64"
        " --cc='${ios_toolchain}/cc' --cxx='${ios_toolchain}/c++' --host-cc=/usr/bin/cc")
endif()
if(APPLE)
    # The decoders of VideoToolbox are "hwaccels" of the decoders above
    string(APPEND ffmpeg_options " --disable-autodetect --enable-videotoolbox --enable-audiotoolbox"
        " --enable-hwaccel=h264_videotoolbox,hevc_videotoolbox,vp9_videotoolbox,av1_videotoolbox")
elseif(WIN32)
    # The decoders of the GPU, through Direct3D 11. The C library is the one of everything else (-MT)
    string(APPEND ffmpeg_options " --disable-autodetect --enable-d3d11va"
        " --enable-hwaccel=h264_d3d11va2,hevc_d3d11va2,vp9_d3d11va2,av1_d3d11va2"
        # Never used, but its Makefile only builds the files of the ones above with them
        " --enable-hwaccel=h264_d3d11va,hevc_d3d11va,vp9_d3d11va,av1_d3d11va"
        " --toolchain=msvc --target-os=win64 --arch=x86_64 --cc=clang-cl --cxx=clang-cl --ld=lld-link"
        " --extra-cflags=-MT")
else()
    # Nothing of the system it would find by itself (libdrm, xlib, ALSA...)
    string(APPEND ffmpeg_options " --disable-autodetect")
endif()
# Its configure defaults to gcc and reads no CC of the environment: it would build with another compiler than
# the rest of the dependencies (the clang of Xcode answers to gcc on macOS, nothing does on a Linux without one).
# Windows names its own in ffmpeg_options above, and replaces this command below.
set(ffmpeg_build BUILD "./configure --cc=\"$CC\" --cxx=\"$CXX\" ${ffmpeg_options}" "${make}" "make install")
if(WIN32)
    # Only FFmpeg needs a make there, and Git comes without one : it's built, nothing is to be installed
    nidium_dependency(gnu-make VERSION 4.4.1
        URL https://ftp.gnu.org/gnu/make/make-4.4.1.tar.gz
        SHA256 dd16fb1d67bfab79a72f5e8390735c49e3e8e70b4945a15ab1f81ddb78658fb3
        # (its linker is the link of Visual Studio, not the one of the shell)
        BUILD "export PATH=\"$(dirname \"$(command -v cl)\"):$PATH\""
              "cmd //c 'build_w32.bat --without-guile'"
        FILES WinRel/gnumake.exe)
    set(ffmpeg_make "'${NIDIUM_DEPS_DIR}/gnu-make/WinRel/gnumake.exe'")
    set(ffmpeg_build
        BUILD "export PATH=\"$(cygpath -u '${nasm_dir}'):$PATH\""
              "./configure ${ffmpeg_options}"
              "${ffmpeg_make} -j${NIDIUM_JOBS}"
              # (not its install : a command that is too long for this make)
              "mkdir -p out/lib"
              "for l in avcodec avformat avutil swresample swscale; do mkdir -p out/include/lib$l; cp lib$l/*.h out/include/lib$l/; cp lib$l/$l.lib out/lib/; done"
        DEPENDS gnu-make)
endif()
nidium_dependency(ffmpeg VERSION 9.1
    URL https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz
    SHA256 1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
    ${ffmpeg_build}
    INCLUDES out/include
    LIBRARIES out/lib/${lib}swresample${a} out/lib/${lib}swscale${a} out/lib/${lib}avformat${a}
              out/lib/${lib}avcodec${a} out/lib/${lib}avutil${a})
if(APPLE)
    foreach(framework CoreVideo CoreMedia VideoToolbox AudioToolbox Security)
        target_link_libraries(dep::ffmpeg INTERFACE "-framework ${framework}")
    endforeach()
endif()
if(WIN32)
    target_link_libraries(dep::ffmpeg INTERFACE bcrypt ole32 user32)
endif()
