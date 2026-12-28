# The module "box2d" : Box2D (https://github.com/erincatto/box2d, MIT), the 2D physics engine, for JavaScript.
#
#   cmake --preset release -DNIDIUM_MODULES=$PWD/examples/box2d
#   cmake --build --preset release

include(FetchContent)

# A commit and its hash : what is built is always the same
FetchContent_Declare(box2d
    URL https://github.com/erincatto/box2d/archive/1b7aa84014e40caeb90cd80523d08f1473a2ebbc.tar.gz
    URL_HASH SHA256=3e7ee3bd412ad6101057c7ceecf0bb29d06a22fd301421ed9a822f32853cf9b2)

# A static library, whatever the build says of the others
set(BUILD_SHARED_LIBS OFF)
FetchContent_MakeAvailable(box2d)

# Box2D turns its assertions on in a build with debug information, which the release of nidium is : they end the
# process. The module checks what JavaScript gives instead. (They're worth having while you work on box2d.cpp)
get_target_property(definitions box2d COMPILE_DEFINITIONS)
list(FILTER definitions EXCLUDE REGEX B2_ENABLE_ASSERT)
set_target_properties(box2d PROPERTIES COMPILE_DEFINITIONS "${definitions}" INTERFACE_COMPILE_DEFINITIONS "")

# For the module as a shared library too (nidium-module-box2d-shared)
set_target_properties(box2d PROPERTIES POSITION_INDEPENDENT_CODE ON)

nidium_module(box2d
    SOURCES box2d.cpp
    LIBRARIES box2d)

target_include_directories(nidium-module-box2d PRIVATE ${box2d_SOURCE_DIR}/include)
