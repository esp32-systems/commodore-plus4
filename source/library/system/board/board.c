// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      board.c
//      Purpose :   The system on the board : start-up, time, and the USB-C serial link
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The USB-C port is the P4's USB Serial/JTAG unit. Its driver is installed with
//      buffers, and the C library's standard streams use it, so the log (printf) and the
//      serial link share it, and bytes can be read from it without waiting.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdarg.h>
#include "platform.h"
#include "system_private.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"

#define SERIAL_RECEIVE_BUFFER   (16384)
#define SERIAL_SEND_BUFFER      (8192)
#define SERIAL_PIECE            (1024)                                              // Most the driver takes at once

/**
 * @brief      ESP-IDF's entry point, in the main task on core 0 : start the USB-C port,
 *             then run the application.
 */
void app_main(void) {
    usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    config.rx_buffer_size = SERIAL_RECEIVE_BUFFER;
    config.tx_buffer_size = SERIAL_SEND_BUFFER;
    usb_serial_jtag_driver_install(&config);
    usb_serial_jtag_vfs_use_driver();
    AppMain();
    while (true) vTaskDelay(1000);                                                  // (It shouldn't return.)
}

uint32_t SYSClock(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

uint64_t SYSMicroseconds(void) {
    return (uint64_t)esp_timer_get_time();
}

/**
 * @brief      Keep the platform going : on the board the other parts run in tasks of
 *             their own, so there is nothing to do.
 */
void SYSUpdate(void) {
}

bool SYSRunning(void) {
    return true;
}

void SYSExit(int code) {
    LOG("Exit %d (ignored on the board)",code);
}

int SYSArgumentCount(void) {
    return 0;
}

const char *SYSArgument(int n) {
    return NULL;
}

const char *SYSPlatform(void) {
    return "ESP32-P4";
}

uint32_t SYSFreeMemory(void) {
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
}

/**
 * @brief      Send bytes on the serial link, waiting for room, but not more than a second
 *             in all, in case nothing is reading them.
 *
 * @param[in]  data   The bytes
 * @param[in]  count  How many
 */
void SYSSerialWrite(const uint8_t *data,int count) {
    fflush(stdout);                                                                 // After what has been logged.
    uint32_t start = SYSClock();
    while (count > 0 && SYSClock() - start < 1000) {
        int sent = usb_serial_jtag_write_bytes(data,(count > SERIAL_PIECE) ? SERIAL_PIECE : count,pdMS_TO_TICKS(20));
        if (sent > 0) { data += sent;count -= sent; }
    }
}

/**
 * @return     The next byte received on the serial link, or -1.
 */
int SYSSerialRead(void) {
    uint8_t byte;
    return (usb_serial_jtag_read_bytes(&byte,1,0) == 1) ? byte : -1;
}

static vprintf_like_t espLog = NULL;                                                // ESP-IDF's logger, while it is off.

static int _Silent(const char *format,va_list args) {
    return 0;
}

/**
 * @brief      The log is going on or off : ESP-IDF's own log follows it.
 *
 * @param[in]  on    true for on
 */
void _SYSLoggingChanged(bool on) {
    if (!on && espLog == NULL) {
        fflush(stdout);
        espLog = esp_log_set_vprintf(_Silent);
    }
    if (on && espLog != NULL) {
        esp_log_set_vprintf(espLog);
        espLog = NULL;
    }
}
