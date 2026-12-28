# The module "box3d" : Box3D (https://github.com/erincatto/box3d, MIT), the 3D physics engine, for JavaScript.
#
#   cmake --preset release -DNIDIUM_MODULES=$PWD/examples/box3d
#   cmake --build --preset release

include(FetchContent)

# A commit and its hash : what is built is always the same
FetchContent_Declare(box3d
    URL https://github.com/erincatto/box3d/archive/804557eb957ae77454c33f09b34a23bd4ffb0708.tar.gz
    URL_HASH SHA256=a0ac585dff1993171d797515c83278a6a61ea1cdc2b7ad883af031f3b68df6e2)

# A static library, whatever the build says of the others
set(BUILD_SHARED_LIBS OFF)
FetchContent_MakeAvailable(box3d)

# Box3D turns its assertions on in a build with debug information, which the release of nidium is : they end the
# process. The module checks what JavaScript gives instead. (They're worth having while you work on box3d.cpp)
get_target_property(definitions box3d COMPILE_DEFINITIONS)
list(FILTER definitions EXCLUDE REGEX B3_ENABLE_ASSERT)
set_target_properties(box3d PROPERTIES COMPILE_DEFINITIONS "${definitions}" INTERFACE_COMPILE_DEFINITIONS "")

# For the module as a shared library too (nidium-module-box3d-shared)
set_target_properties(box3d PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Smaller, and as fast (5000 boxes that never sleep, on an Apple Silicon Mac : 3.2 ms a step as with -O2 ; -Oz takes 5.0)
if(APPLE)
    target_compile_options(box3d PRIVATE $<$<NOT:$<CONFIG:Debug>>:-Os> $<$<NOT:$<CONFIG:Debug>>:-flto>)
endif()

nidium_module(box3d
    SOURCES box3d.cpp
    LIBRARIES box3d)

target_include_directories(nidium-module-box3d PRIVATE ${box3d_SOURCE_DIR}/include)
