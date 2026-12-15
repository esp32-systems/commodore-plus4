// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      usb.c
//      Purpose :   USB on the board : the hub, the PHY, and TinyUSB's host task
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      TinyUSB runs in a task of its own on the second core. Its HID callbacks (hid.c) are
//      called there, and write the keyboard and gamepad state directly.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "board_private.h"
#include "input_private.h"
#include "tusb.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_private/usb_phy.h"

#define HUB_RESET_GPIO      (21)                                                    // The hub's reset, low to reset
#define USB_TASK_PRIORITY   (5)

#define SETTLE_LEAST        (2000)                                                  // INPDevicesSettled() : at least this
#define SETTLE_QUIET        (2000)                                                  // long after starting, and this long
#define SETTLE_MOST         (8000)                                                  // with no changes, but no longer
                                                                                    // than this.
static bool started = false;
static uint32_t startTime;
static volatile uint32_t lastChange;                                                // When a device last came or went

/**
 * @brief      TinyUSB's task : starts the host, then handles its events for ever.
 */
static void _USBTask(void *parameter) {
    const tusb_rhport_init_t init = { .role = TUSB_ROLE_HOST,.speed = TUSB_SPEED_AUTO };
    tusb_init(BOARD_TUH_RHPORT,&init);
    while (true) tuh_task();
}

/**
 * @brief      Start the keyboard and gamepads : reset the hub, start the high speed
 *             port's PHY as a host, and start TinyUSB.
 */
void INPInitialise(void) {
    if (started) return;
    started = true;
    startTime = lastChange = SYSClock();

    // Hold the hub in reset for a moment, then give it time to start.
    gpio_config_t io = { .pin_bit_mask = 1ULL << HUB_RESET_GPIO,.mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);
    gpio_set_level(HUB_RESET_GPIO,0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(HUB_RESET_GPIO,1);
    vTaskDelay(pdMS_TO_TICKS(200));

    // The port's own electronics, as a host.
    usb_phy_handle_t phy;
    usb_phy_config_t phyConfig = {
        .controller = USB_PHY_CTRL_OTG,.target = USB_PHY_TARGET_UTMI,
        .otg_mode = USB_OTG_MODE_HOST,.otg_speed = USB_PHY_SPEED_UNDEFINED,
    };
    if (usb_new_phy(&phyConfig,&phy) != ESP_OK) { ERROR("USB PHY");return; }
    _INPHIDInitialise();
    xTaskCreatePinnedToCore(_USBTask,"usb",4096,NULL,USB_TASK_PRIORITY,NULL,BOARD_SERVICE_CORE);
}

/**
 * @return     true once the devices plugged in at start have been found : see SETTLE_xxx.
 */
bool INPDevicesSettled(void) {
    if (!started) return true;
    uint32_t now = SYSClock();
    if (now - startTime >= SETTLE_MOST) return true;
    return now - startTime >= SETTLE_LEAST && now - lastChange >= SETTLE_QUIET;
}

/**
 * @brief      TinyUSB has found a device, of any kind.
 *
 * @param[in]  address  Its number on the bus
 */
void tuh_mount_cb(uint8_t address) {
    LOG("USB device %d plugged in",address);
    lastChange = SYSClock();
}

/**
 * @brief      A device has gone.
 *
 * @param[in]  address  Its number on the bus
 */
void tuh_umount_cb(uint8_t address) {
    LOG("USB device %d unplugged",address);
    lastChange = SYSClock();
}
