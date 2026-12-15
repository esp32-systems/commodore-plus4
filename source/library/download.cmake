# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      download.cmake
#       Purpose :   Fetch a git repository at a given commit, once, into <root>/build
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       fetch_repository(<variable> <name> <url> <commit>)
#
#       Sets <variable> to <root>/build/<name>-<commit>, fetching it there first if it isn't
#       already. It is fetched into a directory of its own and renamed when complete, so a
#       fetch that was interrupted is fetched again.
#
# *******************************************************************************************

include_guard(GLOBAL)

get_filename_component(DOWNLOAD_DIR "${CMAKE_CURRENT_LIST_DIR}/../../build" ABSOLUTE)

function(fetch_repository variable name url commit)
    set(target "${DOWNLOAD_DIR}/${name}-${commit}")
    if (NOT EXISTS "${target}")
        find_package(Git REQUIRED)
        set(partial "${target}.partial")
        file(REMOVE_RECURSE "${partial}")
        file(MAKE_DIRECTORY "${partial}")
        message(STATUS "Fetching ${name} ${commit}")
        foreach(step "init -q" "remote add origin ${url}" "fetch -q --depth 1 origin ${commit}"
                     "-c advice.detachedHead=false checkout -q FETCH_HEAD")
            separate_arguments(arguments UNIX_COMMAND "${step}")
            execute_process(COMMAND ${GIT_EXECUTABLE} ${arguments} WORKING_DIRECTORY "${partial}"
                            RESULT_VARIABLE result)
            if (NOT result EQUAL 0)
                message(FATAL_ERROR "Fetching ${name} failed : git ${step}")
            endif()
        endforeach()
        file(RENAME "${partial}" "${target}")
    endif()
    set(${variable} "${target}" PARENT_SCOPE)
endfunction()
