# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The C++ unit tests of libnidiumcore, built with -DNIDIUM_UNIT_TESTS=ON

add_executable(libnidiumcore-unittests
    unittest.cpp
    args.cpp
    db.cpp
    events.cpp
    file.cpp
    filesystem.cpp
    hash.cpp
    messages.cpp
    http.cpp
    httpcache.cpp
    httpstream.cpp
    nfs.cpp
    nfsstream.cpp
    path.cpp
    sharedmessages.cpp
    streaminterface.cpp
    system.cpp
    taskmanager.cpp
    utils.cpp

    nidiumjs.cpp
    jshttpserver.cpp
    jssocket.cpp
    jsutils.cpp)
target_link_libraries(libnidiumcore-unittests PRIVATE nidiumcore-server dep::gtest)
nidium_windows_executable(libnidiumcore-unittests)
