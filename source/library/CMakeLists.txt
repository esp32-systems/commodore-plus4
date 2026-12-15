# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      CMakeLists.txt
#       Purpose :   The library, for the board : one ESP-IDF component, "library"
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       The parts are listed in parts.cmake. An application's component has
#       "REQUIRES library" and includes platform.h.
#
#       TinyUSB is the USB host : the board's USB-A sockets are behind a high speed hub,
#       and keyboards and gamepads are low or full speed devices beyond it. It is fetched
#       once (download.cmake) at a known commit, and only its host side is built.
#
# *******************************************************************************************

include(${CMAKE_CURRENT_LIST_DIR}/parts.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/download.cmake)

library_sources(SOURCES board)

fetch_repository(TINYUSB tinyusb https://github.com/hathach/tinyusb.git 32aa284d645c0ec6645e3f3f4d79d47fbe5e1e45)
foreach(file tusb.c common/tusb_fifo.c host/usbh.c host/hub.c class/hid/hid_host.c
             portable/synopsys/dwc2/hcd_dwc2.c portable/synopsys/dwc2/dwc2_common.c)
    list(APPEND SOURCES ${TINYUSB}/src/${file})
endforeach()

idf_component_register(
    SRCS ${SOURCES}
    INCLUDE_DIRS ${LIBRARY_INCLUDES} ${TINYUSB}/src
    LDFRAGMENTS linker.lf
    REQUIRES esp_timer esp_hw_support esp_mm heap vfs
             esp_driver_usb_serial_jtag esp_driver_i2c esp_driver_gpio esp_driver_i2s
             esp_lcd usb fatfs sdmmc esp_driver_sdmmc
)

target_compile_definitions(${COMPONENT_LIB} PUBLIC PLATFORM_BOARD)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wno-unused-function)
#
#       ESP-IDF turns jump tables off. The CPU's switch on its opcodes needs one : without it
#       each is found by a dozen compares and branches.
#
set_source_files_properties(${LIBRARY_DIR}/c264/src/c264_memory.c PROPERTIES COMPILE_OPTIONS -fjump-tables)
