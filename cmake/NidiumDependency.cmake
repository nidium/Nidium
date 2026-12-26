# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The dependencies of nidium are downloaded and built while cmake configures the
# project, in NIDIUM_DEPS_DIR. This directory doesn't depend on the build directory :
# it can be shared by several of them, kept when one is removed, or cached.
#
#   nidium_dependency(<name>
#       [VERSION <version>]
#       URL <url>... SHA256 <hash>   An archive, with the other places where it can be
#                                    downloaded. The directory at its root is stripped.
#       FETCH <command>...           Or the shell commands that get the sources,
#                                    executed in the empty directory of the dependency.
#       [FETCH_WATCH <file>...]      Files of nidium used by FETCH
#       [PATCHES <file>...]          Applied with "patch -p1"
#       [BUILD <command>...]         Shell commands
#       [BUILD_DIR <dir>]            Where they are executed, relative to the sources
#       [ENV <VAR=value>...]         Added to the ones of NIDIUM_DEPS_ENV
#       [DEPENDS <name>...]          Dependencies used by BUILD
#       [WATCH <file|dir>...]        Files of nidium used by BUILD
#       [VARIANT <variant>]          Several variants of a build can be kept
#       [INCLUDES <dir>...]          What nidium uses, relative to the sources
#       [LIBRARIES <file>...]
#       [FILES <file>...]
#       [LINK <item>...])            What must be linked with the libraries
#
# The sources are in ${NIDIUM_DEPS_DIR}/<name>, and the target dep::<name> has the
# include directories and the libraries.
#
# A dependency is only fetched again when its description (or a patch) changed, and
# built again when it was fetched again, or when a command, a dependency or a watched
# file changed. Nothing is done otherwise : nothing is downloaded once the dependencies
# are built.

include_guard(GLOBAL)

set(NIDIUM_DEPS_DIR "${CMAKE_SOURCE_DIR}/build/deps" CACHE PATH
    "Where the dependencies are downloaded and built")
get_filename_component(NIDIUM_DEPS_DIR "${NIDIUM_DEPS_DIR}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")

include(ProcessorCount)
ProcessorCount(NIDIUM_JOBS)
if(NIDIUM_JOBS EQUAL 0)
    set(NIDIUM_JOBS 4)
endif()

# On Windows the shell and its tools are the ones that come with Git, which aren't in the PATH
set(NIDIUM_SH sh)
set(NIDIUM_PATCH patch)
if(CMAKE_HOST_WIN32)
    find_package(Git REQUIRED)
    get_filename_component(git_dir "${GIT_EXECUTABLE}" DIRECTORY)
    get_filename_component(git_dir "${git_dir}" DIRECTORY)
    # git is in cmd/, or in ucrt64/bin/ from the shell of Git
    if(NOT EXISTS "${git_dir}/usr/bin")
        get_filename_component(git_dir "${git_dir}" DIRECTORY)
    endif()
    # (the sh of this directory gives the PATH its tools)
    find_program(NIDIUM_WINDOWS_SH sh PATHS "${git_dir}/bin" NO_DEFAULT_PATH REQUIRED)
    find_program(NIDIUM_WINDOWS_PATCH patch PATHS "${git_dir}/usr/bin" NO_DEFAULT_PATH REQUIRED)
    set(NIDIUM_SH "${NIDIUM_WINDOWS_SH}")
    # Without --binary it writes the line ends of Windows
    set(NIDIUM_PATCH "${NIDIUM_WINDOWS_PATCH}" --binary)
endif()

function(_nidium_dep_hash_files out)
    set(hashes "")
    foreach(path ${ARGN})
        if(IS_DIRECTORY "${path}")
            file(GLOB_RECURSE files LIST_DIRECTORIES false "${path}/*")
            list(SORT files)
        elseif(EXISTS "${path}")
            set(files "${path}")
        else()
            message(FATAL_ERROR "${path} doesn't exist")
        endif()
        foreach(file ${files})
            file(SHA256 "${file}" hash)
            # Any change of the file (even of the content of the working tree it is
            # in) must be seen, so the content is used rather than the date
            list(APPEND hashes "${hash}")
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
        endforeach()
    endforeach()
    set(${out} "${hashes}" PARENT_SCOPE)
endfunction()

function(_nidium_dep_fail label log)
    set(tail "")
    if(EXISTS "${log}")
        file(STRINGS "${log}" lines)
        list(LENGTH lines count)
        if(count GREATER 40)
            math(EXPR first "${count} - 40")
            list(SUBLIST lines ${first} 40 lines)
        endif()
        list(JOIN lines "\n  " tail)
    endif()
    message(FATAL_ERROR "${label} failed, see ${log}\n  ${tail}\n")
endfunction()

# Execute shell commands in a directory, the output goes in a log
function(_nidium_dep_run label dir script log)
    set(content "set -e\n")
    # Directories before the ones of the PATH (NIDIUM_DEPS_PATH : the Rust of iOS)
    foreach(path ${NIDIUM_DEPS_PATH})
        string(APPEND content "export PATH='${path}':\"$PATH\"\n")
    endforeach()
    foreach(var ${NIDIUM_DEPS_ENV} ${DEP_ENV})
        string(REGEX MATCH "^([^=]+)=(.*)$" _ "${var}")
        string(APPEND content "export ${CMAKE_MATCH_1}='${CMAKE_MATCH_2}'\n")
    endforeach()
    string(APPEND content "cd '${dir}'\n")
    foreach(command ${ARGN})
        string(APPEND content "${command}\n")
    endforeach()
    if(CMAKE_HOST_WIN32)
        # With the line ends of the shell
        file(CONFIGURE OUTPUT "${script}" CONTENT "${content}" @ONLY NEWLINE_STYLE UNIX)
    else()
        file(WRITE "${script}" "${content}")
    endif()
    file(MAKE_DIRECTORY "${dir}")
    execute_process(COMMAND ${NIDIUM_SH} "${script}"
        RESULT_VARIABLE result OUTPUT_FILE "${log}" ERROR_FILE "${log}")
    if(NOT result EQUAL 0)
        _nidium_dep_fail("${label}" "${log}")
    endif()
endfunction()

function(_nidium_dep_download label name archive_var)
    list(GET DEP_URL 0 url)
    get_filename_component(file "${url}" NAME)
    set(archive "${NIDIUM_DEPS_DIR}/.download/${name}-${file}")
    set(${archive_var} "${archive}" PARENT_SCOPE)

    if(EXISTS "${archive}")
        file(SHA256 "${archive}" hash)
        if(hash STREQUAL DEP_SHA256)
            return()
        endif()
    endif()

    set(errors "")
    foreach(url ${DEP_URL})
        message(STATUS "${label}: downloading ${url}")
        file(DOWNLOAD "${url}" "${archive}.part" STATUS status TLS_VERIFY ON INACTIVITY_TIMEOUT 120)
        list(GET status 0 code)
        if(code EQUAL 0)
            file(SHA256 "${archive}.part" hash)
            if(hash STREQUAL DEP_SHA256)
                file(RENAME "${archive}.part" "${archive}")
                return()
            endif()
            string(APPEND errors "\n  ${url}: the SHA-256 is ${hash}, not ${DEP_SHA256}")
        else()
            list(GET status 1 error)
            string(APPEND errors "\n  ${url}: ${error}")
        endif()
        file(REMOVE "${archive}.part")
    endforeach()
    message(FATAL_ERROR "${label}: download failed${errors}\n")
endfunction()

function(_nidium_dep_fetch label name dir)
    set(log "${NIDIUM_DEPS_DIR}/.log/${name}-fetch.log")
    file(REMOVE_RECURSE "${dir}" "${dir}.tmp")

    if(DEP_URL)
        _nidium_dep_download("${label}" ${name} archive)
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${dir}.tmp")
        file(GLOB content "${dir}.tmp/*")
        list(LENGTH content count)
        if(count EQUAL 1 AND IS_DIRECTORY "${content}")
            file(RENAME "${content}" "${dir}")
            file(REMOVE_RECURSE "${dir}.tmp")
        else()
            file(RENAME "${dir}.tmp" "${dir}")
        endif()
        # They have the dates of the archive : what was built with others (another patch) has to be built again.
        # Only the headers, the scripts of autoconf compare the dates of the rest
        file(GLOB_RECURSE headers "${dir}/*.h" "${dir}/*.hpp")
        if(headers)
            file(TOUCH ${headers})
        endif()
    else()
        message(STATUS "${label}: fetching")
        _nidium_dep_run("${label}: fetch" "${dir}"
            "${NIDIUM_DEPS_DIR}/.stamp/${name}-fetch.sh" "${log}" ${DEP_FETCH})
    endif()

    foreach(patch ${DEP_PATCHES})
        execute_process(COMMAND ${NIDIUM_PATCH} -p1 -N -i "${patch}" WORKING_DIRECTORY "${dir}"
            RESULT_VARIABLE result OUTPUT_FILE "${log}" ERROR_FILE "${log}")
        if(NOT result EQUAL 0)
            _nidium_dep_fail("${label}: ${patch}" "${log}")
        endif()
    endforeach()
endfunction()

function(nidium_dependency name)
    cmake_parse_arguments(PARSE_ARGV 1 DEP "" "VERSION;SHA256;BUILD_DIR;VARIANT"
        "URL;FETCH;FETCH_WATCH;PATCHES;BUILD;ENV;DEPENDS;WATCH;INCLUDES;LIBRARIES;FILES;LINK")
    if(DEP_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "nidium_dependency(${name}): unknown arguments ${DEP_UNPARSED_ARGUMENTS}")
    endif()
    if((DEP_URL AND NOT DEP_SHA256) OR (NOT DEP_URL AND NOT DEP_FETCH))
        message(FATAL_ERROR "nidium_dependency(${name}): URL and SHA256, or FETCH, are needed")
    endif()

    set(label "${name}")
    if(DEP_VERSION)
        string(APPEND label " ${DEP_VERSION}")
    endif()
    set(dir "${NIDIUM_DEPS_DIR}/${name}")
    set(stamp "${NIDIUM_DEPS_DIR}/.stamp/${name}")
    set(build "${name}")
    if(DEP_VARIANT)
        string(APPEND build "-${DEP_VARIANT}")
    endif()

    # Only one cmake at a time in the directory
    file(MAKE_DIRECTORY "${NIDIUM_DEPS_DIR}/.stamp" "${NIDIUM_DEPS_DIR}/.log" "${NIDIUM_DEPS_DIR}/.download")
    file(LOCK "${NIDIUM_DEPS_DIR}" DIRECTORY GUARD FUNCTION TIMEOUT 0 RESULT_VARIABLE locked)
    if(NOT locked EQUAL 0)
        message(STATUS "Waiting for the cmake that is using ${NIDIUM_DEPS_DIR}")
        file(LOCK "${NIDIUM_DEPS_DIR}" DIRECTORY GUARD FUNCTION)
    endif()

    # Fetch
    _nidium_dep_hash_files(hashes ${DEP_PATCHES} ${DEP_FETCH_WATCH})
    string(SHA256 fetch_key "${DEP_URL}|${DEP_SHA256}|${DEP_FETCH}|${hashes}")
    set(current "")
    if(EXISTS "${stamp}.fetch" AND IS_DIRECTORY "${dir}")
        file(READ "${stamp}.fetch" current)
    endif()
    if(NOT current STREQUAL fetch_key)
        file(REMOVE "${stamp}.fetch")
        # What was built goes with the sources : every variant is built again, also when
        # the sources come back as they were (a fetch that was interrupted, another checkout)
        file(GLOB built "${stamp}.build" "${stamp}-*.build")
        if(built)
            file(REMOVE ${built})
        endif()
        _nidium_dep_fetch("${label}" ${name} "${dir}")
        file(WRITE "${stamp}.fetch" "${fetch_key}")
    endif()

    # Build
    set(keys "")
    foreach(dependency ${DEP_DEPENDS})
        get_property(key GLOBAL PROPERTY NIDIUM_DEP_KEY_${dependency})
        if(NOT key)
            message(FATAL_ERROR "nidium_dependency(${name}): ${dependency} must be defined before")
        endif()
        list(APPEND keys "${key}")
    endforeach()
    _nidium_dep_hash_files(hashes ${DEP_WATCH})
    string(SHA256 build_key
        "${fetch_key}|${DEP_BUILD}|${DEP_BUILD_DIR}|${NIDIUM_DEPS_ENV}|${DEP_ENV}|${keys}|${hashes}")
    if(NIDIUM_DEPS_PATH)
        # Only where there is one : the builds of the other platforms keep their keys
        string(SHA256 build_key "${build_key}|${NIDIUM_DEPS_PATH}")
    endif()
    set_property(GLOBAL PROPERTY NIDIUM_DEP_KEY_${name} "${build_key}")

    set(outputs "")
    foreach(output ${DEP_INCLUDES} ${DEP_LIBRARIES} ${DEP_FILES})
        list(APPEND outputs "${dir}/${output}")
    endforeach()

    set(current "")
    if(EXISTS "${NIDIUM_DEPS_DIR}/.stamp/${build}.build")
        file(READ "${NIDIUM_DEPS_DIR}/.stamp/${build}.build" current)
    endif()
    if(NOT current STREQUAL build_key)
        file(REMOVE "${NIDIUM_DEPS_DIR}/.stamp/${build}.build")
        if(DEP_BUILD)
            set(log "${NIDIUM_DEPS_DIR}/.log/${build}.log")
            message(STATUS "${label}: building (${log})")
            _nidium_dep_run("${label}: build" "${dir}/${DEP_BUILD_DIR}"
                "${NIDIUM_DEPS_DIR}/.stamp/${build}.sh" "${log}" ${DEP_BUILD})
        endif()
        foreach(output ${outputs})
            if(NOT EXISTS "${output}")
                message(FATAL_ERROR "${label}: ${output} is missing")
            endif()
        endforeach()
        file(WRITE "${NIDIUM_DEPS_DIR}/.stamp/${build}.build" "${build_key}")
    endif()

    add_library(dep::${name} INTERFACE IMPORTED GLOBAL)
    foreach(include ${DEP_INCLUDES})
        target_include_directories(dep::${name} INTERFACE "${dir}/${include}")
    endforeach()
    foreach(library ${DEP_LIBRARIES})
        target_link_libraries(dep::${name} INTERFACE "${dir}/${library}")
    endforeach()
    target_link_libraries(dep::${name} INTERFACE ${DEP_LINK})
endfunction()
