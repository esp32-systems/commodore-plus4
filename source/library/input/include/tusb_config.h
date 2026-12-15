// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tusb_config.h
//      Purpose :   TinyUSB's settings : a host on the P4's high speed port
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The board's USB-A sockets are on a hub on the P4's high speed port (TinyUSB's port
//      1). Keyboards and gamepads are low or full speed, and are reached through the hub's
//      transaction translator. Only HID devices are wanted.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#define CFG_TUSB_MCU                OPT_MCU_ESP32P4
#define CFG_TUSB_OS                 OPT_OS_FREERTOS
#define CFG_TUSB_OS_INC_PATH        freertos/
#define CFG_TUSB_DEBUG              0

#define BOARD_TUH_RHPORT            1
#define CFG_TUSB_RHPORT1_MODE       (OPT_MODE_HOST | OPT_MODE_HIGH_SPEED)
#define CFG_TUH_ENABLED             1
#define CFG_TUH_MAX_SPEED           OPT_MODE_HIGH_SPEED

#define CFG_TUH_MEM_SECTION
#define CFG_TUH_MEM_ALIGN           __attribute__((aligned(64)))                    // A cache line, for DMA

#define CFG_TUH_ENUMERATION_BUFSIZE 1024                                            // Big report descriptors
#define CFG_TUH_HUB                 2                                               // The board's, and one more
#define CFG_TUH_DEVICE_MAX          (4 * CFG_TUH_HUB + 1)
#define CFG_TUH_HID                 (3 * CFG_TUH_DEVICE_MAX)                        // Several interfaces a device
#define CFG_TUH_HID_EPIN_BUFSIZE    64
#define CFG_TUH_HID_EPOUT_BUFSIZE   64
#define CFG_TUH_MSC                 0
#define CFG_TUH_CDC                 0
#define CFG_TUH_VENDOR              0
