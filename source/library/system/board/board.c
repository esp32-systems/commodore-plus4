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

// Big enough for a file to be coming in while the machine draws a frame.
#define SERIAL_RECEIVE_BUFFER   (16384)
#define SERIAL_SEND_BUFFER      (8192)
#define SERIAL_PIECE            (1024)                                              // Most the driver takes at once

/**
 * @brief      ESP-IDF's entry point, in the main task on core 0 : start the USB-C port,
 *             then run the application.
 */
void app_main(void) {
    // From here on printf() goes out of the USB-C port, through the driver's buffers.
    usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    config.rx_buffer_size = SERIAL_RECEIVE_BUFFER;
    config.tx_buffer_size = SERIAL_SEND_BUFFER;
    usb_serial_jtag_driver_install(&config);
    usb_serial_jtag_vfs_use_driver();
    AppMain();
    while (true) vTaskDelay(1000);                                                  // (It shouldn't return.)
}

/**
 * @brief      The time, for anything that can be a millisecond out.
 *
 * @return     Milliseconds since it started
 */
uint32_t SYSClock(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/**
 * @brief      The time, for measuring.
 *
 * @return     Microseconds since it started
 */
uint64_t SYSMicroseconds(void) {
    return (uint64_t)esp_timer_get_time();
}

/**
 * @brief      Keep the platform going : on the board the other parts run in tasks of
 *             their own, so there is nothing to do.
 */
void SYSUpdate(void) {
}

/**
 * @brief      Should the application go on ?
 *
 * @return     true : on the board it always should
 */
bool SYSRunning(void) {
    return true;
}

/**
 * @brief      End the program : on the board there is nothing to go back to, so this only says
 *             so.
 *
 * @param[in]  code  0 for success
 */
void SYSExit(int code) {
    LOG("Exit %d (ignored on the board)",code);
}

/**
 * @brief      The application's options.
 *
 * @return     How many : none, as the board has no command line
 */
int SYSArgumentCount(void) {
    return 0;
}

/**
 * @brief      One of them.
 *
 * @param[in]  n  Which, from 0
 *
 * @return     NULL
 */
const char *SYSArgument(int n) {
    return NULL;
}

/**
 * @brief      Where it is running, for the log.
 *
 * @return     The processor's name
 */
const char *SYSPlatform(void) {
    return "ESP32-P4";
}

/**
 * @brief      Memory left, in the fast RAM on the chip. (There are 32M more outside it.)
 *
 * @return     Bytes
 */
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
        // A piece at a time. The driver takes what it has room for, and says how much that was.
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

/**
 * @brief      ESP-IDF's log goes here while the log is off, as it would be in among the link's
 *             bytes.
 *
 * @param[in]  format  What would have been printed
 * @param[in]  args    Its values
 *
 * @return     0 : nothing was
 */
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
        // What is waiting goes out before it stops.
        fflush(stdout);
        espLog = esp_log_set_vprintf(_Silent);
    }
    if (on && espLog != NULL) {
        esp_log_set_vprintf(espLog);
        espLog = NULL;
    }
}
