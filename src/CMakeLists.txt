# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The targets of nidium :
#
#   apenetwork            libapenetwork/ : event loop, sockets, TLS, DNS
#   nidiumcore-server     Core, IO, Net and most of Binding. It is built once for each
#   nidiumcore-frontend   product, because a few files depend on it.
#   nidiumfrontend        The graphical part : Frontend, Graphics, AV, the rest of Binding
#   nidium                The application (Interface and Frontend/app)
#   nidium-server
#
# A file has to be listed here to be built.

set(third_party ${CMAKE_SOURCE_DIR}/third-party)

if(NIDIUM_IOS)
    set(platform ios)
elseif(APPLE)
    set(platform mac)
elseif(WIN32)
    set(platform windows)
else()
    set(platform linux)
endif()

# The revision that is built, given to the applications by JSWindow.cpp
execute_process(COMMAND git rev-parse HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT revision)
    set(revision unknown)
endif()

# --- What everything is built with -----------------------------------------------------

add_library(nidium-options INTERFACE)
target_compile_definitions(nidium-options INTERFACE
    NIDIUM_VERSION_STR="${PROJECT_VERSION}"
    NIDIUM_PLATFORM="${platform}"
    $<$<CONFIG:Debug>:NIDIUM_DEBUG>
    $<$<CONFIG:Debug>:DEBUG>
    $<$<CONFIG:Debug>:_DEBUG>)
if(NIDIUM_SANITIZE)
    target_compile_options(nidium-options INTERFACE -fsanitize=${NIDIUM_SANITIZE} -fno-omit-frame-pointer)
    target_link_options(nidium-options INTERFACE -fsanitize=${NIDIUM_SANITIZE})
endif()

add_library(apenetwork-deps INTERFACE)
target_link_libraries(apenetwork-deps INTERFACE dep::openssl)
if(NOT APPLE AND NOT WIN32)
    target_link_libraries(apenetwork-deps INTERFACE dep::c-ares)
endif()
if(NIDIUM_UNIT_TESTS)
    set(APENETWORK_UNIT_TESTS ON)
    add_library(GTest::gtest_main ALIAS dep::gtest)
endif()
add_subdirectory(libapenetwork)
target_link_libraries(apenetwork PRIVATE nidium-options)

# What every executable of Windows is built with : its manifest (its strings are UTF-8, for the system
# and the C library too : a path is one string everywhere), files opened without translating the line
# ends, and as much stack as the main thread has elsewhere (V8, layout)
function(nidium_windows_executable target)
    if(WIN32)
        target_sources(${target} PRIVATE ${CMAKE_SOURCE_DIR}/resources/windows/nidium.manifest)
        target_link_options(${target} PRIVATE LINKER:/STACK:8388608 LINKER:binmode.obj)
    endif()
endfunction()

# --- libnidiumcore ---------------------------------------------------------------------

set(core_sources
    Binding/JSThread.cpp
    Binding/JSVM.cpp
    Binding/JSWeb.cpp
    Binding/JSCrypto.cpp
    Binding/JSDB.cpp
    Binding/JSDebug.cpp
    Binding/JSFile.cpp
    Binding/JSHTTP.cpp
    Binding/JSHTTPServer.cpp
    Binding/JSModuleLoader.cpp
    Binding/JSNode.cpp
    Binding/JSOS.cpp
    Binding/JSProcess.cpp
    Binding/JSSocket.cpp
    Binding/JSStream.cpp
    Binding/JSWebSocket.cpp
    Binding/JSWebSocketClient.cpp
    Binding/JSConsole.cpp
    Binding/JSEvents.cpp
    Binding/JSGlobal.cpp
    Binding/JSUtils.cpp
    Binding/NativeProfile.cpp
    Binding/NidiumJS.cpp
    Binding/LoopPlatform.cpp
    Binding/ThreadLocalContext.cpp

    Core/ChildProcess.cpp
    Core/Context.cpp
    Core/DB.cpp
    Core/FileSystem.cpp
    Core/Files.cpp
    Core/FileWatcher.cpp
    Core/Library.cpp
    Core/Messages.cpp
    Core/Path.cpp
    Core/SharedMessages.cpp
    Core/System.cpp
    Core/TaskManager.cpp
    Core/Thread.cpp
    Core/Utils.cpp

    IO/File.cpp
    IO/FileStream.cpp
    IO/NFS.cpp
    IO/NFSStream.cpp
    IO/Stream.cpp


    Net/HTTP.cpp
    Net/HTTPCache.cpp
    Net/HTTPDecoder.cpp
    Net/HTTPParser.cpp
    Net/HTTPServer.cpp
    Net/HTTPStream.cpp
    Net/WebSocket.cpp
    Net/WebSocketClient.cpp

    # Dependencies that have no library
    ${NIDIUM_DEPS_DIR}/ada/ada.cpp
    ${NIDIUM_DEPS_DIR}/brotli/c/common/constants.c
    ${NIDIUM_DEPS_DIR}/brotli/c/common/context.c
    ${NIDIUM_DEPS_DIR}/brotli/c/common/dictionary.c
    ${NIDIUM_DEPS_DIR}/brotli/c/common/platform.c
    ${NIDIUM_DEPS_DIR}/brotli/c/common/shared_dictionary.c
    ${NIDIUM_DEPS_DIR}/brotli/c/common/transform.c
    ${NIDIUM_DEPS_DIR}/brotli/c/dec/bit_reader.c
    ${NIDIUM_DEPS_DIR}/brotli/c/dec/decode.c
    ${NIDIUM_DEPS_DIR}/brotli/c/dec/huffman.c
    ${NIDIUM_DEPS_DIR}/brotli/c/dec/prefix.c
    ${NIDIUM_DEPS_DIR}/brotli/c/dec/state.c
    ${NIDIUM_DEPS_DIR}/brotli/c/dec/static_init.c
    ${NIDIUM_DEPS_DIR}/jsoncpp/dist/jsoncpp.cpp
    ${NIDIUM_DEPS_DIR}/llhttp/src/api.c
    ${NIDIUM_DEPS_DIR}/llhttp/src/http.c
    ${NIDIUM_DEPS_DIR}/llhttp/src/llhttp.c)

# The modules of Node.js (Binding/JSNode.cpp) : ours, and the package of its streams, compressed in a header
file(GLOB node_modules CONFIGURE_DEPENDS Binding/node/*.js)
set(node_header ${CMAKE_CURRENT_BINARY_DIR}/node/NodeModules.h)
add_custom_command(
    OUTPUT ${node_header}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed_node.py ${CMAKE_CURRENT_SOURCE_DIR}/Binding/node
            ${NIDIUM_DEPS_DIR}/readable-stream/lib ${node_header}
    DEPENDS ${CMAKE_SOURCE_DIR}/tools/embed_node.py ${node_modules}
    COMMENT "Packaging src/Binding/node"
    VERBATIM)
add_custom_target(node-modules DEPENDS ${node_header})

# nidium_core(<target> <product define>)
function(nidium_core target product)
    add_library(${target} STATIC EXCLUDE_FROM_ALL ${core_sources})
    target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/node)
    add_dependencies(${target} node-modules)
    if(WIN32)
        # Core/System.cpp and Core/Files.cpp
        target_link_libraries(${target} PUBLIC iphlpapi psapi userenv)
    elseif(APPLE AND NOT NIDIUM_IOS)
        # The events of the files (Core/FileWatcher.cpp)
        target_link_libraries(${target} PUBLIC "-framework CoreServices")
    endif()
    target_link_libraries(${target} PUBLIC
        nidium-options apenetwork dep::v8 dep::leveldb dep::llhttp dep::jsoncpp dep::ada dep::zlib dep::brotli)
    # ctypes, on the libffi of the system. Not on iOS : nothing loads a library there, and the
    # system has no libffi
    if(NOT NIDIUM_IOS)
        target_sources(${target} PRIVATE Binding/JSCTypes.cpp)
        target_compile_definitions(${target} PUBLIC NIDIUM_CTYPES)
        if(APPLE)
            target_link_libraries(${target} PUBLIC -lffi)
        elseif(WIN32)
            target_link_libraries(${target} PUBLIC dep::libffi)
        else()
            # Loaded when it's used : its library has another number from one distribution to the next
            target_compile_definitions(${target} PRIVATE NIDIUM_FFI_RUNTIME)
            target_link_libraries(${target} PUBLIC ${CMAKE_DL_LIBS})
        endif()
    endif()

    target_compile_definitions(${target} PUBLIC
        ${product}
        __STDC_LIMIT_MACROS)
    if(APPLE)
        target_compile_definitions(${target} PRIVATE DSO_EXTENSION=".dylib")
    elseif(WIN32)
        target_compile_definitions(${target} PRIVATE DSO_EXTENSION=".dll")
        target_compile_options(${target} PUBLIC -ffunction-sections -fdata-sections)
        # (what a build with symbols doesn't do by default)
        target_link_options(${target} PUBLIC LINKER:/OPT:REF)
    else()
        target_compile_definitions(${target} PRIVATE DSO_EXTENSION=".so")
        target_compile_options(${target} PUBLIC -ffunction-sections -fdata-sections)
        target_link_options(${target} PUBLIC -Wl,--gc-sections)
    endif()

    # What uses V8 is built like it : no RTTI. The defines its public headers depend
    # on are in a header its build generates (V8_GN_HEADER, on dep::v8)
    set(cxx "$<COMPILE_LANGUAGE:CXX,OBJCXX>")
    target_compile_options(${target} PUBLIC
        "$<${cxx}:-fno-rtti>"
        "$<${cxx}:-Wno-invalid-offsetof>"
        "$<${cxx}:-Wno-mismatched-tags>"
        "$<${cxx}:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/Macros.h>")
endfunction()

# For nidium-server and the tools : no "window" global
nidium_core(nidiumcore-server NIDIUM_PRODUCT_SERVER)
target_compile_definitions(nidiumcore-server PRIVATE NIDIUM_DISABLE_WINDOW_GLOBAL)

# --- Server ----------------------------------------------------------------------------

# An executable exports what the native modules use of it, and only that (cmake/exports) :
# the rest of what it's made of can then be removed when nothing refers to it, which the
# linkers are asked to do (Linux : --gc-sections, with the options of nidium_core()).
function(nidium_executable_exports target)
    set(exports ${CMAKE_SOURCE_DIR}/cmake/exports)
    if(APPLE)
        target_link_options(${target} PRIVATE
            -Wl,-dead_strip -Wl,-exported_symbols_list,${exports}/macos.txt)
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${exports}/macos.txt)
        if(NIDIUM_SANITIZE MATCHES "address")
            # The options nidium has for the sanitizer (NidiumJS.cpp), which its library looks for
            target_link_options(${target} PRIVATE -Wl,-exported_symbol,___asan_default_options)
        endif()
    elseif(NOT WIN32) # TODO: the native modules of Windows need an import library
        target_link_options(${target} PRIVATE -Wl,--dynamic-list=${exports}/linux.txt)
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${exports}/linux.txt)
        # An executable that runs on another distribution than the one it was built on : the
        # C++ library is in it (the one of the system can be older than the compiler's), and
        # it only asks for the shared libraries it calls (pkg-config names more).
        target_link_options(${target} PRIVATE -static-libstdc++ -static-libgcc -Wl,--as-needed)
    endif()
endfunction()

# A native module, for tests/jsunittest/Modules/Modules_libHello.js : only built when it's asked
# for (--target hello-module), next to its test. It's linked with nothing : what it uses of nidium
# and of V8 is in the executable that imports it, which is what the test tells
# (a symbol cmake/exports forgot is a module that doesn't load).
# Not on iOS, where nothing loads a library that isn't in the application
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.27 AND NOT NIDIUM_IOS)
    set(hello_dir ${CMAKE_SOURCE_DIR}/tests/jsunittest/Modules)
    add_library(hello-module MODULE EXCLUDE_FROM_ALL ${hello_dir}/hello.cpp)
    # Compiled as the core of a product is, whichever is built : both executables load it
    if(NIDIUM_SERVER)
        target_link_libraries(hello-module PRIVATE $<COMPILE_ONLY:nidiumcore-server>)
    else()
        target_link_libraries(hello-module PRIVATE $<COMPILE_ONLY:nidiumcore-frontend>)
    endif()
    set_target_properties(hello-module PROPERTIES
        OUTPUT_NAME hello PREFIX lib LIBRARY_OUTPUT_DIRECTORY ${hello_dir})
    if(APPLE)
        set_target_properties(hello-module PROPERTIES SUFFIX .dylib)
        target_link_options(hello-module PRIVATE -undefined dynamic_lookup)
    endif()
endif()

if(NIDIUM_SERVER)
    add_executable(nidium-server
        Server/app/main.cpp
        Server/Context.cpp
        Server/REPL.cpp
        Server/Server.cpp
        ${third_party}/linenoise/linenoise.c
        ${third_party}/setproctitle/setproctitle.c)
    target_include_directories(nidium-server PRIVATE ${third_party}/linenoise)
    target_compile_definitions(nidium-server PRIVATE LINENOISE_INTERRUPTIBLE)
    if(NIDIUM_SERVER_NO_FORK)
        target_compile_definitions(nidium-server PRIVATE NIDIUM_NO_FORK)
    endif()
    target_link_libraries(nidium-server PRIVATE nidiumcore-server)
    nidium_executable_exports(nidium-server)
endif()

# --- Frontend --------------------------------------------------------------------------

if(NOT NIDIUM_FRONTEND)
    return()
endif()

nidium_core(nidiumcore-frontend NIDIUM_PRODUCT_FRONTEND)
# Some of its files use the headers of the frontend.
target_link_libraries(nidiumcore-frontend PUBLIC dep::skia dep::rapidxml)
if(NIDIUM_GRAPHITE)
    # The public headers of Skia read it too (SkUserConfig.h)
    target_compile_definitions(nidiumcore-frontend PUBLIC NIDIUM_GRAPHITE)
    if(NIDIUM_DAWN)
        target_compile_definitions(nidiumcore-frontend PUBLIC NIDIUM_DAWN)
    endif()
endif()

if(NIDIUM_EMBED)
    # src/Embed in a NFS image, included by IO/NFSStream.cpp as an array. Made by a script :
    # nothing is built for the machine that builds (a build for iOS can't run what it makes)
    file(GLOB_RECURSE embed_files CONFIGURE_DEPENDS Embed/*)
    set(embed_header ${CMAKE_CURRENT_BINARY_DIR}/nidium_embed_bin.h)
    add_custom_command(
        OUTPUT ${embed_header}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/dir2nvfs.py
                --c-array embed_bin ${CMAKE_CURRENT_SOURCE_DIR}/Embed ${embed_header}
        DEPENDS ${CMAKE_SOURCE_DIR}/tools/dir2nvfs.py ${embed_files}
        COMMENT "Packaging src/Embed"
        VERBATIM)
    target_sources(nidiumcore-frontend PRIVATE ${embed_header})
    target_compile_definitions(nidiumcore-frontend PUBLIC
        NIDIUM_PACKAGE_EMBED NIDIUM_EMBED_FILE="${embed_header}")
endif()

add_library(nidiumfrontend STATIC EXCLUDE_FROM_ALL
    Binding/JSCanvas.cpp
    Binding/JSCanvas2DContext.cpp
    Binding/JSDocument.cpp
    Binding/JSImage.cpp
    Binding/JSParagraph.cpp
    Binding/JSAnimation.cpp
    Binding/JSBackgroundEffect.cpp
    Binding/JSBoxStyle.cpp
    Binding/JSDisplay.cpp
    Binding/JSNML.cpp
    Binding/JSWindow.cpp

    Frontend/App.cpp
    Frontend/Assets.cpp
    Frontend/Context.cpp
    Frontend/InputHandler.cpp
    Frontend/NML.cpp

    Graphics/Animation.cpp
    Graphics/BackgroundEffect.cpp
    Graphics/BoxContext.cpp
    Graphics/BoxLayers.cpp
    Graphics/ComputedDisplayStyle.cpp
    Graphics/DisplayRows.cpp
    Graphics/DisplayScroll.cpp
    Graphics/DisplayTree.cpp
    Graphics/Canvas3DContext.cpp
    Graphics/CanvasContext.cpp
    Graphics/Capture.cpp
    Graphics/CanvasEvents.cpp
    Graphics/CanvasHandler.cpp
    Graphics/CanvasRecord.cpp
    Graphics/ScrollBounce.cpp
    Graphics/CanvasSurface.cpp
    $<IF:$<BOOL:${NIDIUM_GRAPHITE}>,Graphics/GraphiteContext.cpp,Graphics/SkiaGPU.cpp>
    $<$<BOOL:${NIDIUM_GRAPHITE}>:Graphics/GraphitePipelines.cpp>
    Graphics/FontFaces.cpp
    Graphics/Gradient.cpp
    Graphics/Image.cpp
    Graphics/Paragraph.cpp
    Graphics/ParseColor.cpp
    Graphics/SkiaContext.cpp
    Graphics/SurfaceCache.cpp

    IO/SystemStream.cpp)
set_source_files_properties(Binding/JSWindow.cpp PROPERTIES
    COMPILE_DEFINITIONS NIDIUM_BUILD="${revision}")
target_include_directories(nidiumfrontend PUBLIC Interface libapenetwork AV)
target_compile_definitions(nidiumfrontend PUBLIC GL_GLEXT_PROTOTYPES)
target_link_libraries(nidiumfrontend PUBLIC
    nidiumcore-frontend
    dep::skia dep::yoga dep::angle dep::libzip dep::rapidxml)
if(NOT NIDIUM_IOS)
    # The window and the events (Interface/sdl), and the surface of Vulkan
    target_link_libraries(nidiumfrontend PUBLIC dep::SDL3)
endif()

if(NIDIUM_WEBGL)
    target_compile_definitions(nidiumfrontend PRIVATE NIDIUM_WEBGL_ENABLED)

    # Without it, WebGL uses a context of the OpenGL of the system
    if(NIDIUM_WEBGL_ANGLE)
        if(NOT APPLE AND NOT WIN32 AND NOT NIDIUM_VULKAN)
            message(FATAL_ERROR "NIDIUM_WEBGL_ANGLE : on Linux, what ANGLE draws is shared with Vulkan (NIDIUM_VULKAN)")
        endif()
        if(NOT WIN32) # (which has it whether there is WebGL or not)
            target_sources(nidiumfrontend PRIVATE Graphics/ANGLEContext.cpp)
        endif()
        if(APPLE)
            target_sources(nidiumfrontend PRIVATE Graphics/SharedImage.cpp)
        endif()
        target_compile_definitions(nidiumfrontend PUBLIC NIDIUM_WEBGL_ANGLE)

        # The binding is generated from the IDL of WebGL (tools/webgl/idl) and the functions ANGLE
        # has : see tools/webgl/generate.py, and Binding/JSWebGL.cpp for what is written by hand
        set(webgl_gen ${CMAKE_CURRENT_BINARY_DIR}/gen)
        set(webgl_tool ${CMAKE_SOURCE_DIR}/tools/webgl)
        set(webgl_outputs ${webgl_gen}/Binding/JSWebGLGenerated.cpp ${webgl_gen}/Binding/JSWebGLMethods.inc
                          ${webgl_gen}/Binding/JSWebGLConstants.h ${webgl_gen}/Binding/JSWebGLEntryPoints.h)
        add_custom_command(
            OUTPUT ${webgl_outputs}
            COMMAND ${Python3_EXECUTABLE} -B ${webgl_tool}/generate.py ${webgl_tool}/idl ${NIDIUM_DEPS_DIR}/angle
                    ${webgl_gen}/Binding
            DEPENDS ${webgl_tool}/generate.py ${webgl_tool}/rules.py ${CMAKE_SOURCE_DIR}/tools/webidl/idl.py
                    ${webgl_tool}/idl/webgl.idl ${webgl_tool}/idl/webgl2.idl ${webgl_tool}/idl/extensions.idl
            COMMENT "Generating the WebGL bindings"
            VERBATIM)
        # Everything that includes Binding/JSWebGL.h needs what is generated
        add_custom_target(nidium-webgl-bindings DEPENDS ${webgl_outputs})
        add_dependencies(nidiumfrontend nidium-webgl-bindings)
        target_sources(nidiumfrontend PRIVATE Binding/JSWebGL.cpp Binding/JSWebGL2.cpp
                                              ${webgl_gen}/Binding/JSWebGLGenerated.cpp)
        target_include_directories(nidiumfrontend PRIVATE ${webgl_gen})
    else()
        # On the OpenGL of the system : the binding of 2016, written by hand
        target_sources(nidiumfrontend PRIVATE Binding/JSWebGLLegacy.cpp)
    endif()
endif()
# WebGPU : Dawn
if(NIDIUM_WEBGPU)
    # The bindings are generated from the IDL of the specification and the description Dawn has
    # of its API : see tools/webgpu/generate.py, and Binding/JSWebGPU.cpp for what isn't
    set(webgpu_gen ${CMAKE_CURRENT_BINARY_DIR}/gen)
    set(webgpu_tool ${CMAKE_SOURCE_DIR}/tools/webgpu)
    set(webgpu_inputs ${NIDIUM_DEPS_DIR}/dawn/third_party/gpuweb/webgpu.idl
                      ${NIDIUM_DEPS_DIR}/dawn/src/dawn/dawn.json)
    add_custom_command(
        OUTPUT ${webgpu_gen}/Binding/JSWebGPUGenerated.cpp ${webgpu_gen}/Binding/JSWebGPUGenerated.h
        COMMAND ${Python3_EXECUTABLE} -B ${webgpu_tool}/generate.py ${webgpu_inputs} ${webgpu_gen}/Binding
        DEPENDS ${webgpu_tool}/generate.py ${CMAKE_SOURCE_DIR}/tools/webidl/idl.py ${webgpu_tool}/rules.py ${webgpu_inputs}
        COMMENT "Generating the WebGPU bindings"
        VERBATIM)

    target_sources(nidiumfrontend PRIVATE Binding/JSWebGPU.cpp Binding/JSWebGPUCanvas.cpp
                                          Graphics/GPUSwapChain.cpp
                                          ${webgpu_gen}/Binding/JSWebGPUGenerated.cpp)

    # What ANGLE draws is given to Skia the same way
    if(WIN32)
        target_sources(nidiumfrontend PRIVATE Graphics/D3D11Interop.cpp)
    elseif(NOT (NIDIUM_WEBGL AND NIDIUM_WEBGL_ANGLE))
        target_sources(nidiumfrontend PRIVATE Graphics/SharedImage.cpp)
    endif()
    target_include_directories(nidiumfrontend PRIVATE ${webgpu_gen})
    target_link_libraries(nidiumfrontend PUBLIC dep::dawn)
    target_compile_definitions(nidiumfrontend PUBLIC NIDIUM_WEBGPU)
endif()
if(NIDIUM_DAWN)
    target_sources(nidiumfrontend PRIVATE Graphics/DawnDevice.cpp Graphics/ShaderCache.cpp)
    target_link_libraries(nidiumfrontend PUBLIC dep::dawn)
endif()
# Stylo : its host is a part of the executable (Binding/StyloLibrary.h)
target_link_libraries(nidiumfrontend PUBLIC dep::stylo-host)
# The window drawn with the OpenGL of the system : its contexts, and the programs that
# draw the canvases that have one (a shader, deformed vertices). Not with Metal nor Direct3D,
# which have no OpenGL at all : NIDIUM_NO_OPENGL (Vulkan has no OpenGL context either, but still builds them)
if(NOT NIDIUM_METAL AND NOT WIN32)
    target_sources(nidiumfrontend PRIVATE
        Graphics/GLContext.cpp
        Graphics/GLState.cpp)
endif()
# Skia draws with Metal, in a layer of Metal : no OpenGL context at all
if(NIDIUM_METAL)
    if(NOT APPLE)
        message(FATAL_ERROR "NIDIUM_METAL is for macOS")
    endif()
    if(NIDIUM_WEBGL AND NOT NIDIUM_WEBGL_ANGLE)
        message(FATAL_ERROR "NIDIUM_METAL : WebGL needs NIDIUM_WEBGL_ANGLE, there is no OpenGL context")
    endif()
    target_sources(nidiumfrontend PRIVATE Graphics/MetalContext.mm Graphics/ShaderLayer.cpp)
    # NIDIUM_WINDOW_RENDERER : the window isn't drawn with OpenGL (Graphics/WindowRenderer.h)
    target_compile_definitions(nidiumfrontend PUBLIC NIDIUM_METAL NIDIUM_NO_OPENGL NIDIUM_WINDOW_RENDERER)
    # The shader of a 2D canvas is run by ANGLE, whether there is WebGL or not
    if(NOT (NIDIUM_WEBGL AND NIDIUM_WEBGL_ANGLE))
        target_sources(nidiumfrontend PRIVATE Graphics/ANGLEContext.cpp Graphics/SharedImage.cpp)
    endif()
endif()
# Windows : Graphite on Dawn, in a texture of Direct3D 11 that is copied to the window, and ANGLE on the same device
if(WIN32)
    if(NIDIUM_WEBGL AND NOT NIDIUM_WEBGL_ANGLE)
        message(FATAL_ERROR "Windows : WebGL needs NIDIUM_WEBGL_ANGLE, there is no OpenGL context")
    endif()
    target_sources(nidiumfrontend PRIVATE
        Graphics/ANGLEContext.cpp
        Graphics/D3D11Context.cpp
        Graphics/ShaderLayer.cpp
        Graphics/SharedImageD3D11.cpp)
    target_compile_definitions(nidiumfrontend PUBLIC NIDIUM_NO_OPENGL NIDIUM_WINDOW_RENDERER)
    target_link_libraries(nidiumfrontend PUBLIC d3d11 dxgi dxguid)
endif()
# Skia draws with Vulkan, in an image that is copied to the window : no OpenGL context either
if(NIDIUM_VULKAN)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "NIDIUM_VULKAN is for Linux")
    endif()
    if(NIDIUM_WEBGL AND NOT NIDIUM_WEBGL_ANGLE)
        message(FATAL_ERROR "NIDIUM_VULKAN : WebGL needs NIDIUM_WEBGL_ANGLE, there is no OpenGL context (or -DNIDIUM_WEBGL=OFF)")
    endif()
    target_sources(nidiumfrontend PRIVATE Graphics/VulkanContext.cpp)
    target_compile_definitions(nidiumfrontend PUBLIC NIDIUM_VULKAN NIDIUM_WINDOW_RENDERER)
    # The headers of Vulkan that Skia was built with (the executable has files that include VulkanContext.h)
    target_compile_definitions(nidiumfrontend PUBLIC SK_USE_INTERNAL_VULKAN_HEADERS)
    target_include_directories(nidiumfrontend PUBLIC ${NIDIUM_DEPS_DIR}/skia/include/third_party/vulkan)
endif()
if(NIDIUM_GL_DEBUG)
    target_compile_definitions(nidiumfrontend PRIVATE NIDIUM_ENABLE_GL_ERROR)
endif()
if(NIDIUM_AUDIO)
    target_sources(nidiumfrontend PRIVATE
        AV/Audio.cpp
        AV/AudioInput.cpp
        AV/AudioNode.cpp
        AV/AudioNodeDelay.cpp
        AV/AudioNodeAnalyser.cpp
        AV/AudioNodeGain.cpp
        AV/AV.cpp
        AV/InputProcessing.cpp
        AV/Video.cpp

        Binding/JSAudio.cpp
        Binding/JSAudioContext.cpp
        Binding/JSAudioInput.cpp
        Binding/JSAudioNode.cpp
        Binding/JSAV.cpp
        Binding/JSVideo.cpp

        Graphics/VideoFrameImage.cpp)
    # The files of the library that plays the sound, and listens
    if(NIDIUM_AUDIO_BACKEND STREQUAL "audiounit")
        target_sources(nidiumfrontend PRIVATE AV/AudioUnit.mm)
    elseif(NIDIUM_AUDIO_BACKEND STREQUAL "cubeb")
        target_sources(nidiumfrontend PRIVATE AV/AudioInputCubeb.cpp AV/AudioOutputCubeb.cpp)
    else()
        target_sources(nidiumfrontend PRIVATE AV/AudioInputPortAudio.cpp AV/AudioOutputPortAudio.cpp)
    endif()
    if(APPLE)
        target_sources(nidiumfrontend PRIVATE AV/AudioPermission.mm)
        target_link_libraries(nidiumfrontend PUBLIC "-framework AVFoundation" "-framework Foundation")
    endif()
    target_compile_definitions(nidiumfrontend PRIVATE NIDIUM_AUDIO_ENABLED)
    target_link_libraries(nidiumfrontend PUBLIC
        dep::audio-output dep::ffmpeg dep::webrtc-audio-processing)
endif()

if(NIDIUM_IOS)
    # The application of iOS : a scene of UIKit and its view (Interface/ios), no SDL. A bundle, flat as
    # iOS has them, signed without identity (what the simulator runs : a device needs a team and a profile)
    set(NIDIUM_IOS_BUNDLE_ID "org.nidium.app" CACHE STRING "iOS : the identifier of the application")
    set(app_sources
        Interface/UIInterface.cpp
        Interface/TouchScroll.cpp
        Interface/ios/NidiumTextInput.mm
        Interface/ios/NidiumView.mm
        Interface/ios/UIKitUIInterface.mm
        Interface/ios/System.mm
        Frontend/app/ios/main.mm
        # (as in the executable of the other systems, below)
        Graphics/SkXMLParser.cpp)
    add_executable(nidium MACOSX_BUNDLE ${app_sources})
    target_include_directories(nidium PRIVATE Interface/ios)

    # An application of its own (-DNIDIUM_APP=<dir> : the directory of its NML, or what Vite built) : its files
    # are in the bundle and run at launch, the <identifier> and the <title> of its NML are the ones of the
    # bundle, its native modules (<dir>/native/*/CMakeLists.txt) are linked, its icon.png (1024 x 1024) is the
    # icon, its PrivacyInfo.xcprivacy replaces nidium's. Without it, the application runs the NML it's given
    # as argument (a development build : NIDIUM_IOS_BUNDLE_ID)
    set(NIDIUM_APP "" CACHE PATH "iOS : the directory of the application the bundle is made of (its NML and its files)")
    set(NIDIUM_APP_NML "index.nml" CACHE STRING "iOS : the NML of NIDIUM_APP that runs at launch")
    set(ios_name nidium)
    set(ios_bundle_id ${NIDIUM_IOS_BUNDLE_ID})
    set(ios_application "")
    set(ios_privacy ${CMAKE_SOURCE_DIR}/resources/ios/PrivacyInfo.xcprivacy)
    if(NIDIUM_APP)
        get_filename_component(app_dir ${NIDIUM_APP} ABSOLUTE)
        set(app_nml ${app_dir}/${NIDIUM_APP_NML})
        if(NOT EXISTS ${app_nml})
            message(FATAL_ERROR "NIDIUM_APP : ${app_nml} isn't there")
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${app_nml})
        file(READ ${app_nml} nml)
        if(NOT nml MATCHES "<identifier>[ \t\r\n]*([^< \t\r\n]+)[ \t\r\n]*</identifier>")
            message(FATAL_ERROR "NIDIUM_APP : ${app_nml} has no <identifier>, which is the identifier of its bundle")
        endif()
        set(ios_bundle_id ${CMAKE_MATCH_1})
        if(NOT ios_bundle_id MATCHES "^[A-Za-z0-9.-]+$")
            message(FATAL_ERROR "NIDIUM_APP : <identifier>${ios_bundle_id}</identifier> isn't one of a bundle (letters, digits, dots and dashes)")
        endif()
        if(nml MATCHES "<title>([^<]+)</title>")
            string(STRIP "${CMAKE_MATCH_1}" ios_name)
            string(REPLACE "&" "&amp;" ios_name "${ios_name}")
        endif()
        set(ios_application "app/${NIDIUM_APP_NML}")
        if(EXISTS ${app_dir}/PrivacyInfo.xcprivacy)
            set(ios_privacy ${app_dir}/PrivacyInfo.xcprivacy)
        endif()
        # Its native modules, linked as the ones of NIDIUM_MODULES
        file(GLOB app_natives LIST_DIRECTORIES true ${app_dir}/native/*)
        foreach(module ${app_natives})
            if(EXISTS ${module}/CMakeLists.txt)
                if(CMAKE_VERSION VERSION_LESS 3.27)
                    message(FATAL_ERROR "The native modules of NIDIUM_APP need CMake 3.27 or later")
                endif()
                list(APPEND NIDIUM_MODULES ${module})
            endif()
        endforeach()
        message(STATUS "iOS application : ${ios_name} (${ios_bundle_id}), from ${app_dir}")
    endif()

    # The variables of Info.plist
    set(EXECUTABLE_NAME nidium)
    if(NIDIUM_RUST_TARGET MATCHES "sim$")
        set(ios_platform iPhoneSimulator)
    else()
        set(ios_platform iPhoneOS)
    endif()
    configure_file(${CMAKE_SOURCE_DIR}/resources/ios/Info.plist Info.plist)
    set_target_properties(nidium PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/Info.plist)

    target_link_libraries(nidium PRIVATE nidiumfrontend
        "-framework UIKit" "-framework QuartzCore" "-framework Metal" "-framework IOSurface" "-framework CoreHaptics"
        "-framework CoreVideo" "-framework Foundation")
    # The native modules of the application (NIDIUM_MODULES) : on iOS, the only way to have native code
    nidium_link_modules(nidium)
    # Nothing loads a library there : what nothing refers to goes, and nothing is exported but main
    # (the symbols of everything were 7.4 MB of the stripped executable, which strip can't remove)
    target_link_options(nidium PRIVATE -Wl,-dead_strip -Wl,-exported_symbol,_main)

    # (The certificates of servers are checked by the system : libapenetwork's ape_ssl.c, SecTrust)

    # What the bundle has besides the executable, before the signature : the privacy manifest (the reasons of
    # the APIs Apple asks them for), and the application with its icon
    set(bundle $<TARGET_BUNDLE_DIR:nidium>)
    add_custom_command(TARGET nidium POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy ${ios_privacy} ${bundle}/PrivacyInfo.xcprivacy
        VERBATIM)
    if(NIDIUM_APP)
        add_custom_command(TARGET nidium POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E rm -rf ${bundle}/app
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${app_dir} ${bundle}/app
            # Built into the executable, not files of the application
            COMMAND ${CMAKE_COMMAND} -E rm -rf ${bundle}/app/native ${bundle}/app/PrivacyInfo.xcprivacy
            COMMENT "The application ${ios_name} in nidium.app"
            VERBATIM)
        if(EXISTS ${app_dir}/icon.png)
            # Its icon : an asset catalog compiled as Xcode does (actool), what it adds to Info.plist merged in
            set(catalog ${CMAKE_CURRENT_BINARY_DIR}/Assets.xcassets)
            file(WRITE ${catalog}/Contents.json "{ \"info\" : { \"author\" : \"nidium\", \"version\" : 1 } }\n")
            file(WRITE ${catalog}/AppIcon.appiconset/Contents.json "{
  \"images\" : [ { \"filename\" : \"icon.png\", \"idiom\" : \"universal\", \"platform\" : \"ios\", \"size\" : \"1024x1024\" } ],
  \"info\" : { \"author\" : \"nidium\", \"version\" : 1 }
}
")
            if(ios_platform STREQUAL "iPhoneSimulator")
                set(actool_platform iphonesimulator)
            else()
                set(actool_platform iphoneos)
            endif()
            add_custom_command(TARGET nidium POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy ${app_dir}/icon.png ${catalog}/AppIcon.appiconset/icon.png
                COMMAND xcrun actool ${catalog} --compile ${bundle} --platform ${actool_platform}
                        --minimum-deployment-target ${CMAKE_OSX_DEPLOYMENT_TARGET} --app-icon AppIcon
                        --target-device iphone --target-device ipad
                        --output-partial-info-plist ${CMAKE_CURRENT_BINARY_DIR}/icon.plist --compress-pngs
                COMMAND /usr/libexec/PlistBuddy -c "Merge ${CMAKE_CURRENT_BINARY_DIR}/icon.plist" ${bundle}/Info.plist
                COMMAND ${CMAKE_COMMAND} -E rm -f ${bundle}/app/icon.png
                COMMENT "The icon of ${ios_name}"
                VERBATIM)
        endif()
    endif()

    # A device runs what a team signed, with a provisioning profile that lists it (Xcode makes them : the
    # wildcard one of the team does, for a development identifier). Without a profile, signed without
    # identity : what the simulator runs
    set(NIDIUM_IOS_PROFILE "" CACHE FILEPATH "iOS : the provisioning profile (.mobileprovision) a device build is signed with")
    set(NIDIUM_IOS_TEAM "" CACHE STRING "iOS : the identifier of the team of the profile")
    set(NIDIUM_IOS_SIGN_IDENTITY "Apple Development" CACHE STRING "iOS : the certificate a device build is signed with")
    if(NIDIUM_IOS_PROFILE)
        if(NOT NIDIUM_IOS_TEAM)
            message(FATAL_ERROR "iOS : NIDIUM_IOS_PROFILE needs NIDIUM_IOS_TEAM")
        endif()
        # What the profile allows : a debugger can attach to a development build, not to one signed for
        # the App Store (an identity "Apple Distribution", which refuses get-task-allow)
        if(NIDIUM_IOS_SIGN_IDENTITY MATCHES "Distribution")
            set(ios_debuggable false)
        else()
            set(ios_debuggable true)
        endif()
        set(ios_entitlements ${CMAKE_CURRENT_BINARY_DIR}/nidium.entitlements)
        file(WRITE ${ios_entitlements} "<?xml version=\"1.0\" encoding=\"UTF-8\"?>
<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">
<plist version=\"1.0\"><dict>
<key>application-identifier</key><string>${NIDIUM_IOS_TEAM}.${ios_bundle_id}</string>
<key>com.apple.developer.team-identifier</key><string>${NIDIUM_IOS_TEAM}</string>
<key>get-task-allow</key><${ios_debuggable}/>
</dict></plist>
")
        add_custom_command(TARGET nidium POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy ${NIDIUM_IOS_PROFILE} $<TARGET_BUNDLE_DIR:nidium>/embedded.mobileprovision
            COMMAND codesign --force --sign ${NIDIUM_IOS_SIGN_IDENTITY} --entitlements ${ios_entitlements}
                    --timestamp=none $<TARGET_BUNDLE_DIR:nidium>
            COMMENT "Signing nidium.app (${NIDIUM_IOS_SIGN_IDENTITY}, team ${NIDIUM_IOS_TEAM})"
            VERBATIM)
    else()
        add_custom_command(TARGET nidium POST_BUILD
            COMMAND codesign --force --sign - --timestamp=none $<TARGET_BUNDLE_DIR:nidium>
            COMMENT "Signing nidium.app (no identity)"
            VERBATIM)
    endif()
    return()
endif()

# The application : the window and the integration with the system. The window and its
# events are made by SDL on macOS and Linux (Interface/sdl)
set(app_sources Interface/UIInterface.cpp Interface/TouchScroll.cpp Interface/sdl/SDLUIInterface.cpp)
if(APPLE)
    list(APPEND app_sources
        Frontend/app/osx/AppDelegate.mm
        Frontend/app/osx/main.mm
        Interface/osx/CocoaUIInterface.mm
        Interface/osx/DragNSView.mm
        Interface/osx/System.mm
        Interface/osx/UIConsole.mm)
    set(resources ${CMAKE_SOURCE_DIR}/resources/osx)
    set(app_resources ${resources}/nidium.icns)
    set(app_localized ${resources}/en.lproj/InfoPlist.strings)
    # The command line tool (nidium help) : the executable hands its commands to it
    set(app_cli ${resources}/cli/nidium.zsh)
    set_source_files_properties(${app_resources} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_source_files_properties(${app_localized} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/en.lproj)
    set_source_files_properties(${app_cli} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/cli)

    add_executable(nidium MACOSX_BUNDLE ${app_sources} ${app_resources} ${app_localized} ${app_cli})
    target_include_directories(nidium PRIVATE Interface/osx)

    # The variables of Xcode used by Info.plist
    set(EXECUTABLE_NAME nidium)
    # Whether src/Embed is in the executable : "nidium build" only copies a bundle that has it
    if(NIDIUM_EMBED)
        set(NIDIUM_EMBEDDED_PLIST "<true/>")
    else()
        set(NIDIUM_EMBEDDED_PLIST "<false/>")
    endif()
    set(MACOSX_DEPLOYMENT_TARGET ${CMAKE_OSX_DEPLOYMENT_TARGET})
    configure_file(${resources}/Info.plist Info.plist)
    set_target_properties(nidium PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/Info.plist)

    target_link_libraries(nidium PRIVATE nidiumfrontend)
    # Metal has no OpenGL at all
    if(NOT NIDIUM_METAL)
        target_link_libraries(nidium PRIVATE "-framework OpenGL")
    endif()

    # The rest of the bundle : the interface (a directory once compiled) and the
    # signature, which must be done last
    add_custom_command(
        OUTPUT nidium.app.stamp
        COMMAND ${CMAKE_SOURCE_DIR}/tools/osx_bundle.sh
                $<TARGET_BUNDLE_DIR:nidium> ${resources} ${CMAKE_OSX_DEPLOYMENT_TARGET}
        COMMAND ${CMAKE_COMMAND} -E touch nidium.app.stamp
        DEPENDS nidium ${CMAKE_SOURCE_DIR}/tools/osx_bundle.sh
                ${resources}/en.lproj/MainMenu.xib ${resources}/Info.plist ${app_cli}
        COMMENT "Finishing nidium.app"
        VERBATIM)
    add_custom_target(nidium-app ALL DEPENDS nidium.app.stamp)
elseif(WIN32)
    list(APPEND app_sources
        Frontend/app/windows/main.cpp
        Interface/windows/System.cpp
        Interface/windows/WindowsUIInterface.cpp)
    add_executable(nidium ${app_sources})
    target_link_libraries(nidium PRIVATE nidiumfrontend dcomp dwmapi ole32 shell32 user32 uuid)
    # No terminal of its own (its main() uses the one it's started from)
    target_link_options(nidium PRIVATE LINKER:/SUBSYSTEM:WINDOWS LINKER:/ENTRY:mainCRTStartup)
    nidium_windows_executable(nidium)
    # Its icon (the one of the window too) and its version
    enable_language(RC)
    configure_file(${CMAKE_SOURCE_DIR}/resources/windows/nidium.rc.in ${CMAKE_CURRENT_BINARY_DIR}/nidium.rc)
    target_sources(nidium PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/nidium.rc)
    set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/nidium.rc PROPERTIES
        OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/resources/windows/nidium.ico)
else()
    list(APPEND app_sources
        Frontend/app/linux/main.cpp
        Interface/linux/System.cpp
        Interface/linux/X11UIInterface.cpp)
    add_executable(nidium ${app_sources})
    target_include_directories(nidium PRIVATE Interface/linux)

    find_package(PkgConfig REQUIRED)
    # libnotify isn't there : it's loaded when a notification is sent (Interface/linux/System.cpp)
    pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk+-3.0 fontconfig freetype2 gl)
    target_compile_definitions(nidium PRIVATE NIDIUM_USE_GTK)
    target_link_libraries(nidium PRIVATE nidiumfrontend PkgConfig::GTK -lrt -ldl)
endif()

# The XML parser of Skia's SVG (SkXMLParser on rapidxml) : in the executable, not in libnidiumfrontend.
# Only libskia (SkDOM) refers to it, and ld on Linux reads an archive once, in order : an object of
# the library before libskia that nothing before needed wasn't taken (no Linux executable linked
# from 2026-12-20, the SVG, to the fix the same day). ld64 scans the archives again.
target_sources(nidium PRIVATE Graphics/SkXMLParser.cpp)

set_source_files_properties(Frontend/app/osx/AppDelegate.mm PROPERTIES
    COMPILE_DEFINITIONS NIDIUM_BUILD="${revision}")
if(NOT NIDIUM_UI_CONSOLE)
    target_compile_definitions(nidium PRIVATE NIDIUM_DISABLE_UI_CONSOLE)
endif()
nidium_executable_exports(nidium)
# The native modules of the application (NIDIUM_MODULES)
nidium_link_modules(nidium)
