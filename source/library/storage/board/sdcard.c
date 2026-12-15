// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sdcard.c
//      Purpose :   Storage on the board : the microSD card, mounted at /sd
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The card is on the P4's SDMMC slot 0, four bits wide, at 20MHz. GPIO45 low powers
//      it, and the P4's LDO channel 4 powers its I/O. ESP-IDF mounts it (FAT) for the C
//      library at /sd. Mounting is tried three times, as cards can be slow to start.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "storage_private.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
#include "esp_vfs_fat.h"
#include "sd_pwr_ctrl_by_on_chip_ldo.h"
#include "esp_log.h"

#define MOUNT_POINT     "/sd"
#define CARD_KHZ        (20000)
#define POWER_GPIO      (45)
#define IO_LDO_CHANNEL  (4)
#define CLK_GPIO        (43)
#define CMD_GPIO        (44)
#define D0_GPIO         (39)
#define D1_GPIO         (40)
#define D2_GPIO         (41)
#define D3_GPIO         (42)
#define OPEN_FILES      (8)
#define ATTEMPTS        (3)

/**
 * @brief      Where the top of the card is, for the C library.
 *
 * @return     Its path
 */
const char *_STGRoot(void) {
    return MOUNT_POINT;
}

/**
 * @brief      Power the card and mount it.
 *
 * @return     true if it is mounted.
 */
bool _STGMount(void) {
    // A low on the GPIO is power on. Then give the card time to wake.
    gpio_config_t io = { .pin_bit_mask = 1ULL << POWER_GPIO,.mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);
    gpio_set_level(POWER_GPIO,0);
    vTaskDelay(pdMS_TO_TICKS(100));

    // The controller, and the power for its pins.
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.max_freq_khz = CARD_KHZ;
    sd_pwr_ctrl_handle_t ldo = NULL;
    sd_pwr_ctrl_ldo_config_t ldoConfig = { .ldo_chan_id = IO_LDO_CHANNEL };
    esp_log_level_set("ldo",ESP_LOG_ERROR);                                         // (It warns that it starts at 0V.)
    esp_err_t result = sd_pwr_ctrl_new_on_chip_ldo(&ldoConfig,&ldo);
    esp_log_level_set("ldo",ESP_LOG_INFO);
    if (result != ESP_OK) { ERROR("SD card power");return false; }
    host.pwr_ctrl_handle = ldo;

    // The slot's pins, all four data lines.
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    slot.clk = CLK_GPIO;slot.cmd = CMD_GPIO;
    slot.d0 = D0_GPIO;slot.d1 = D1_GPIO;slot.d2 = D2_GPIO;slot.d3 = D3_GPIO;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    // Never format a card that won't mount : it may just be one that FAT isn't on.
    esp_vfs_fat_sdmmc_mount_config_t mountConfig = {
        .format_if_mount_failed = false,.max_files = OPEN_FILES,.allocation_unit_size = 16 * 1024
    };
    sdmmc_card_t *card = NULL;
    // Try a few times.
    for (int attempt = 0;attempt < ATTEMPTS;attempt++) {
        if (esp_vfs_fat_sdmmc_mount(MOUNT_POINT,&host,&slot,&mountConfig,&card) == ESP_OK) {
            LOG("SD card %s, %u MB",card->cid.name,
                (unsigned)((uint64_t)card->csd.capacity * card->csd.sector_size / (1024 * 1024)));
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return false;
}
