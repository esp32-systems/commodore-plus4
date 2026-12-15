# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      CMakeLists.txt
#       Purpose :   An application for the PC, with SDL3
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       app.make gives SOURCEDIR (source/), APPDIR (the application) and APPNAME. The
#       library's parts (src/ and pc/ of each) are a static library ; the application is
#       every .c file in its directory (not build/), at any depth.
#
# *******************************************************************************************

cmake_minimum_required(VERSION 3.16)
project(${APPNAME} C)

if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_C_STANDARD 11)

include(${SOURCEDIR}/library/parts.cmake)
library_sources(LIBRARY_SOURCES pc)

find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3)

add_compile_definitions(PLATFORM_PC APPNAME="${APPNAME}")
add_compile_options(-Wall -Werror -Wno-unused-function)

add_library(library STATIC ${LIBRARY_SOURCES})
target_include_directories(library PUBLIC ${LIBRARY_INCLUDES})
target_link_libraries(library PUBLIC SDL3::SDL3)
if (WIN32)
    target_link_libraries(library PUBLIC ws2_32)
endif()

file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS ${APPDIR}/*.c)
list(FILTER APP_SOURCES EXCLUDE REGEX "/build/")
add_executable(${APPNAME} ${APP_SOURCES})
target_include_directories(${APPNAME} PRIVATE ${APPDIR})
target_link_libraries(${APPNAME} PRIVATE library m)
