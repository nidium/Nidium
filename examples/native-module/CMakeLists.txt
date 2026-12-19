# A native module of nidium : what an application copies to start one (docs/guide/native/native-modules.md).
#
#   As a directory of an application built for iOS : <application>/native/greeter/ (NIDIUM_APP)
#   Linked into any build of the frontend :           cmake --preset release -DNIDIUM_MODULES=$PWD
#
# The module "greeter" : C++ that JavaScript calls, which calls a function of C and one of Rust.

# The crate of Rust, as a static library of the target of the build (macOS, iOS, the simulator). Not on
# Linux : nidium can't link a second library of Rust there yet
if(APPLE)
    nidium_cargo_library(greeter-rust
        MANIFEST rust/Cargo.toml   # from this directory
        LIB greeter)               # the name of the [lib] of the crate
    set(greeter_libraries greeter-rust)
endif()

nidium_module(greeter
    SOURCES greeter.cpp shout.c
    LIBRARIES ${greeter_libraries})

if(APPLE)
    target_compile_definitions(nidium-module-greeter PRIVATE GREETER_RUST)
endif()
