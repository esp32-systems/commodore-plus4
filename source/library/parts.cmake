# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      parts.cmake
#       Purpose :   The library's parts, and where their files are, for both builds
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       Each part is a directory of the library :
#
#           include/    its interface : on the include path of everything
#           src/        sources built for the board and the PC
#           board/      sources built only for the board (ESP-IDF)
#           pc/         sources built only for the PC (SDL3)
#
#       Any of them can be missing. Sources are .c, .s and .S files at any depth.
#
#       Every source file in the library must have a name of its own, even in different
#       parts : PlatformIO's ESP-IDF builder names object files by the file name alone.
#
#       library_sources(<variable> <target>) sets <variable> to the sources for <target>
#       ("board" or "pc"), and LIBRARY_INCLUDES to the include directories.
#
# *******************************************************************************************

set(LIBRARY_DIR ${CMAKE_CURRENT_LIST_DIR})
set(LIBRARY_PARTS system display input sound storage cpu7501 ted c264 drive tape ui)

function(library_sources variable target)
    set(rescan CONFIGURE_DEPENDS)                                                   # (Not allowed when ESP-IDF reads
    if (CMAKE_SCRIPT_MODE_FILE)                                                     # this as a script, for the
        set(rescan "")                                                              # requirements.)
    endif()
    set(sources "")
    set(includes ${LIBRARY_DIR}/include)
    foreach(part ${LIBRARY_PARTS})
        foreach(dir src ${target})
            file(GLOB_RECURSE found ${rescan} ${LIBRARY_DIR}/${part}/${dir}/*.c ${LIBRARY_DIR}/${part}/${dir}/*.[sS])
            list(APPEND sources ${found})
        endforeach()
        list(APPEND includes ${LIBRARY_DIR}/${part}/include)
    endforeach()
    set(${variable} ${sources} PARENT_SCOPE)
    set(LIBRARY_INCLUDES ${includes} PARENT_SCOPE)
endfunction()
