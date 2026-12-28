# Native modules linked into the application (src/Binding/NativeModule.h, docs/guide/native/native-modules.md)
#
#   cmake --preset ios -DNIDIUM_MODULES="/path/to/a/module;/path/to/another"
#
# Each directory of NIDIUM_MODULES has a CMakeLists.txt that calls nidium_module() : its module is built
# for the target of the build (macOS, Linux, iOS, the simulator) and linked whole into the executable of
# the frontend (the iOS application on iOS), where it registers itself by its name before main().

set(NIDIUM_MODULES "" CACHE STRING "Directories of native modules linked into the application (a CMakeLists.txt that calls nidium_module())")

if(NIDIUM_MODULES)
    # $<COMPILE_ONLY> (the headers and options of the core, without its objects)
    if(CMAKE_VERSION VERSION_LESS 3.27)
        message(FATAL_ERROR "NIDIUM_MODULES needs CMake 3.27 or later")
    endif()
    if(NOT NIDIUM_FRONTEND)
        message(WARNING "NIDIUM_MODULES : modules are only linked into the frontend (and the application of iOS), not into nidium-server")
    endif()
endif()

# nidium_module(<name> SOURCES <files...> [LIBRARIES <libraries...>])
#
# The module <name> (what JavaScript imports : import x from "<name>", the name NIDIUM_JS_MODULE() gives),
# compiled with the headers and the definitions of nidium. LIBRARIES are what it calls : static libraries,
# frameworks ("-framework Security"), targets (a nidium_cargo_library()).
function(nidium_module name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;LIBRARIES")

    if(NOT arg_SOURCES)
        message(FATAL_ERROR "nidium_module(${name}) : no SOURCES")
    endif()

    add_library(nidium-module-${name} STATIC ${arg_SOURCES})
    # The headers, the definitions and the options of the core of the frontend, not its objects : they're in the executable
    target_link_libraries(nidium-module-${name} PRIVATE $<COMPILE_ONLY:nidiumcore-frontend>)
    # NIDIUM_JS_MODULE() checks that it gives the module this name
    target_compile_definitions(nidium-module-${name} PRIVATE NIDIUM_LINKED_MODULE NIDIUM_MODULE_NAME="${name}")
    target_link_libraries(nidium-module-${name} INTERFACE ${arg_LIBRARIES})

    set_property(GLOBAL APPEND PROPERTY NIDIUM_LINKED_MODULES nidium-module-${name})

    # The same module as a shared library, imported by its path : only built when it's asked for
    # (--target nidium-module-<name>-shared), next to its CMakeLists.txt. What it uses of nidium and of V8
    # is in the executable that imports it. Not on iOS nor on Windows, where nidium doesn't load them
    if(NIDIUM_IOS OR WIN32)
        return()
    endif()

    set(shared nidium-module-${name}-shared)
    add_library(${shared} MODULE EXCLUDE_FROM_ALL ${arg_SOURCES})
    target_link_libraries(${shared} PRIVATE $<COMPILE_ONLY:nidiumcore-frontend> ${arg_LIBRARIES})
    set_target_properties(${shared} PROPERTIES
        OUTPUT_NAME ${name} PREFIX lib LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    # Small : for size, without what nothing calls nor the names of the local symbols, nor the map of the debug information
    target_compile_options(${shared} PRIVATE $<$<NOT:$<CONFIG:Debug>>:-Os>)
    if(APPLE)
        set_target_properties(${shared} PROPERTIES SUFFIX .dylib)
        target_link_options(${shared} PRIVATE -undefined dynamic_lookup
            $<$<NOT:$<CONFIG:Debug>>:-Wl,-dead_strip> $<$<NOT:$<CONFIG:Debug>>:-Wl,-x>
            $<$<NOT:$<CONFIG:Debug>>:-Wl,-S>)
    else()
        target_link_options(${shared} PRIVATE $<$<NOT:$<CONFIG:Debug>>:-Wl,--gc-sections> $<$<NOT:$<CONFIG:Debug>>:-s>)
    endif()
endfunction()

# nidium_cargo_library(<name> MANIFEST <Cargo.toml> LIB <name of the lib of the crate> [FEATURES <features>])
#
# A crate of Rust as a static library of the target of the build (aarch64-apple-ios and the simulator with
# the toolchain the dependencies of iOS are built with), whatever its crate-type says (a cdylib for ctypes
# on the desktop builds the same way). <name> is a target to give to the LIBRARIES of nidium_module().
# Built by cargo at each build (it does nothing when nothing changed).
function(nidium_cargo_library name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "MANIFEST;LIB" "FEATURES")

    if(NOT APPLE)
        # The standard library of Rust would be there twice (the style engine of nidium has one), which the
        # linkers of Linux refuse : what Stylo's build does (objcopy --keep-global-symbol) isn't done here yet
        message(FATAL_ERROR "nidium_cargo_library(${name}) : a library of Rust can't be linked into nidium on Linux yet")
    endif()

    # cargo runs in the directory of the build
    get_filename_component(manifest ${arg_MANIFEST} ABSOLUTE BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
    get_filename_component(crate ${manifest} DIRECTORY)
    set(target_dir ${CMAKE_BINARY_DIR}/cargo/${name})
    set(cargo_args rustc --release --lib --crate-type staticlib --manifest-path ${manifest} --target-dir ${target_dir})
    set(env ${NIDIUM_DEPS_ENV})

    # What the crate locked, as it is (the build doesn't write it)
    if(EXISTS ${crate}/Cargo.lock)
        list(APPEND cargo_args --locked)
    endif()

    if(arg_FEATURES)
        list(JOIN arg_FEATURES "," features)
        list(APPEND cargo_args --features ${features})
    endif()

    if(NIDIUM_IOS)
        list(APPEND cargo_args --target ${NIDIUM_RUST_TARGET})
        set(library ${target_dir}/${NIDIUM_RUST_TARGET}/release/lib${arg_LIB}.a)
        # The cargo and the rustc of rustup that have the standard library of iOS, the compiler of the C of
        # the crates for the target, and the version of iOS (see cmake/Dependencies.cmake)
        list(APPEND env ${rust_ios_env} "PATH=${NIDIUM_DEPS_PATH}:$ENV{PATH}")
    else()
        set(library ${target_dir}/release/lib${arg_LIB}.a)
        list(APPEND env MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET})
    endif()

    add_custom_target(${name}-cargo
        COMMAND ${CMAKE_COMMAND} -E env ${env} cargo ${cargo_args}
        BYPRODUCTS ${library}
        COMMENT "cargo : ${arg_LIB}"
        USES_TERMINAL
        VERBATIM)

    add_library(${name} INTERFACE)
    target_link_libraries(${name} INTERFACE ${library})
    add_dependencies(${name} ${name}-cargo)
endfunction()

# The modules of NIDIUM_MODULES, built here (after the core of the frontend), then linked into <target>
function(nidium_link_modules target)
    set(index 0)

    foreach(directory ${NIDIUM_MODULES})
        if(NOT EXISTS ${directory}/CMakeLists.txt)
            message(FATAL_ERROR "NIDIUM_MODULES : ${directory} has no CMakeLists.txt")
        endif()

        add_subdirectory(${directory} ${CMAKE_BINARY_DIR}/modules/${index})
        math(EXPR index "${index} + 1")
    endforeach()

    get_property(modules GLOBAL PROPERTY NIDIUM_LINKED_MODULES)

    foreach(module ${modules})
        # Whole : nothing calls a module, its registration (before main()) would be left out of the executable
        target_link_libraries(${target} PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,${module}>")
    endforeach()

    if(modules)
        message(STATUS "Native modules linked into ${target} : ${modules}")
    endif()
endfunction()
