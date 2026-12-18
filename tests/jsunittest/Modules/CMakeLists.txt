# The module of hello.cpp linked into the application : cmake ... -DNIDIUM_MODULES=<this directory>,
# then Modules/Modules_linked.js imports it by its name
nidium_module(hello SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/hello.cpp)
