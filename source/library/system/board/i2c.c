// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      i2c.c
//      Purpose :   The board's I2C bus, shared by the HDMI bridge and the sound codec
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "board_private.h"
#include "driver/i2c_master.h"

// The codec and the HDMI bridge are both on this bus.
#define I2C_PORT        (1)
#define I2C_SDA_GPIO    (7)
#define I2C_SCL_GPIO    (8)

/**
 * @return     The bus, made the first time.
 */
void *_BoardI2CBus(void) {
    static i2c_master_bus_handle_t bus = NULL;
    if (bus == NULL) {
        i2c_master_bus_config_t config = {
            .clk_source = I2C_CLK_SRC_DEFAULT,.i2c_port = I2C_PORT,
            .sda_io_num = I2C_SDA_GPIO,.scl_io_num = I2C_SCL_GPIO,
            .flags.enable_internal_pullup = true,
        };
        if (i2c_new_master_bus(&config,&bus) != ESP_OK) ERROR("I2C bus");
    }
    return bus;
}
