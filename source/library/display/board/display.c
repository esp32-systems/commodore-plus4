// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      display.c
//      Purpose :   The display on the board : MIPI DSI to the LT8912B, HDMI 1280 x 720 60Hz
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The P4's DSI unit (two lanes) feeds the LT8912B bridge, which makes HDMI ; the
//      bridge is set up over the board's I2C bus by Espressif's driver (esp_lcd_lt8912b).
//      The DSI PHY is powered by the P4's LDO channel 3, at 2.5V.
//
//      The frame buffer is in PSRAM. The display reads it by DMA all the time ; the CPU
//      writes it through the cache, so what is written must be flushed to be seen.
//
//      Lines from DSPLineBuffer() are in internal RAM, and DSPLineOutput() copies them to
//      the frame buffer with the async memcpy DMA, so the CPU doesn't wait for PSRAM : one
//      copy for each line it is shown on, all from the same buffer. The buffer goes back
//      to a queue when the last copy finishes (they finish in the order they were given). Because the DMA writes PSRAM
//      behind the cache, DSPFrameBuffer() waits for the copies, and drops what the cache
//      holds of the frame buffer, before anything is drawn straight into it.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "board_private.h"
#include "esp_lcd_lt8912b.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_ldo_regulator.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_async_memcpy.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#define DSI_LANES           (2)
#define DSI_LANE_MBPS       (1500)
#define DSI_LDO_CHANNEL     (3)
#define DSI_LDO_MV          (2500)
#define BRIDGE_I2C_HZ       (400000)

#define BANDS               (6)                                                     // Bands : one filling, the rest copying
#define BAND_LINES          (6)                                                     // Display lines a band

static uint8_t *frameBuffer = NULL;
static QueueHandle_t freeBands = NULL;                                              // Bands not in use
static async_memcpy_handle_t copier = NULL;
static volatile int copying = 0;                                                    // Copies not finished
static volatile bool cacheStale = false;                                            // The DMA has written the frame buffer

static uint8_t *band = NULL;                                                        // The band being filled, or NULL
static int bandTop,bandFilled;                                                      // Its first display line, lines filled
static bool bandChanged;                                                            // A line in it is not as it was
static uint32_t checksum[DSP_HEIGHT];                                               // Of the line shown at each place
static bool checksumValid[DSP_HEIGHT];

/**
 * @brief      A band's copy has finished (in an interrupt) : the band is free again.
 */
static bool IRAM_ATTR _BandCopied(async_memcpy_handle_t handle,async_memcpy_event_t *event,void *done) {
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(freeBands,&done,&woken);
    __atomic_sub_fetch(&copying,1,__ATOMIC_SEQ_CST);
    return woken == pdTRUE;
}
/**
 * @brief      An I2C interface to one of the bridge's three register sets.
 */
static esp_lcd_panel_io_handle_t _BridgeIO(int address) {
    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_io_i2c_config_t config = LT8912B_IO_CFG(BRIDGE_I2C_HZ,address);
    if (esp_lcd_new_panel_io_i2c((i2c_master_bus_handle_t)_BoardI2CBus(),&config,&io) != ESP_OK) ERROR("LT8912B I2C");
    return io;
}

/**
 * @brief      Start the display : the PHY's power, the DSI bus, the bridge, a black frame
 *             buffer, and the line copier.
 */
void DSPInitialise(void) {
    if (frameBuffer != NULL) return;

    esp_ldo_channel_handle_t ldo = NULL;
    esp_ldo_channel_config_t ldoConfig = { .chan_id = DSI_LDO_CHANNEL,.voltage_mv = DSI_LDO_MV };
    if (esp_ldo_acquire_channel(&ldoConfig,&ldo) != ESP_OK) ERROR("DSI power");

    esp_lcd_dsi_bus_handle_t bus = NULL;
    esp_lcd_dsi_bus_config_t busConfig = {
        .bus_id = 0,.num_data_lanes = DSI_LANES,.phy_clk_src = 0,.lane_bit_rate_mbps = DSI_LANE_MBPS
    };
    if (esp_lcd_new_dsi_bus(&busConfig,&bus) != ESP_OK) ERROR("DSI bus");

    esp_lcd_panel_lt8912b_io_t io = {
        .main = _BridgeIO(LT8912B_IO_I2C_MAIN_ADDRESS),
        .cec_dsi = _BridgeIO(LT8912B_IO_I2C_CEC_ADDRESS),
        .avi = _BridgeIO(LT8912B_IO_I2C_AVI_ADDRESS),
    };
    esp_lcd_dpi_panel_config_t dpiConfig = LT8912B_1280x720_PANEL_60HZ_DPI_CONFIG();
    lt8912b_vendor_config_t vendorConfig = {
        .video_timing = ESP_LCD_LT8912B_VIDEO_TIMING_1280x720_60Hz(),
        .mipi_config = { .dsi_bus = bus,.dpi_config = &dpiConfig,.lane_num = DSI_LANES },
    };
    esp_lcd_panel_dev_config_t panelConfig = {
        .bits_per_pixel = 24,.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .reset_gpio_num = -1,.vendor_config = &vendorConfig,
    };
    esp_lcd_panel_handle_t panel = NULL;
    if (esp_lcd_new_panel_lt8912b(&io,&panelConfig,&panel) != ESP_OK) ERROR("LT8912B");
    if (esp_lcd_panel_reset(panel) != ESP_OK) ERROR("LT8912B reset");
    if (esp_lcd_panel_init(panel) != ESP_OK) ERROR("LT8912B start");

    void *buffer = NULL;
    if (esp_lcd_dpi_panel_get_frame_buffer(panel,1,&buffer) != ESP_OK) ERROR("Frame buffer");
    frameBuffer = buffer;
    memset(frameBuffer,0,DSP_STRIDE * DSP_HEIGHT);
    DSPFlush(0,DSP_HEIGHT);

    async_memcpy_config_t copyConfig = ASYNC_MEMCPY_DEFAULT_CONFIG();
    copyConfig.backlog = BANDS;
    copyConfig.dma_burst_size = 64;
    if (esp_async_memcpy_install_gdma_axi(&copyConfig,&copier) != ESP_OK) ERROR("Band DMA");
    freeBands = xQueueCreate(BANDS,sizeof(uint8_t *));
    for (int i = 0;i < BANDS;i++) {
        uint8_t *b = heap_caps_aligned_alloc(64,BAND_LINES * DSP_STRIDE,MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
        if (b == NULL) ERROR("Bands");
        xQueueSend(freeBands,&b,0);
    }
}

/**
 * @return     The frame buffer, once the lines on their way are in it. What is drawn in
 *             it could be under any band, so every band is copied again after.
 */
uint8_t *DSPFrameBuffer(void) {
    DSPLineEnd();
    memset(checksumValid,0,sizeof(checksumValid));
    while (__atomic_load_n(&copying,__ATOMIC_SEQ_CST) != 0) taskYIELD();
    if (cacheStale) {
        cacheStale = false;
        esp_cache_msync(frameBuffer,DSP_STRIDE * DSP_HEIGHT,ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    }
    return frameBuffer;
}

/**
 * @brief      Write lines from the cache to PSRAM, so the display sees them.
 *
 * @param[in]  y      The first line
 * @param[in]  lines  How many
 */
void DSPFlush(int y,int lines) {
    if (y < 0) { lines += y;y = 0; }
    if (y + lines > DSP_HEIGHT) lines = DSP_HEIGHT - y;
    if (lines <= 0 || frameBuffer == NULL) return;
    esp_cache_msync(frameBuffer + y * DSP_STRIDE,lines * DSP_STRIDE,
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
}

/**
 * @brief      Copy the band being filled to the frame buffer, if it has changed, and
 *             start a new one.
 */
static void _SendBand(void) {
    if (band == NULL || bandFilled == 0) return;
    if (!bandChanged) {                                                             // The same : give it straight back.
        xQueueSend(freeBands,&band,0);
    } else {
        esp_cache_msync(band,bandFilled * DSP_STRIDE,ESP_CACHE_MSYNC_FLAG_DIR_C2M); // (Whole lines : aligned.)
        cacheStale = true;
        __atomic_add_fetch(&copying,1,__ATOMIC_SEQ_CST);
        while (esp_async_memcpy(copier,frameBuffer + bandTop * DSP_STRIDE,band,bandFilled * DSP_STRIDE,
                                                                        _BandCopied,band) != ESP_OK) {
            taskYIELD();                                                            // (Backlog full : can't be, but wait.)
        }
    }
    band = NULL;
}

/**
 * @return     Where to draw the next line, in internal RAM : the next line of the band
 *             being filled (one with room for DSP_MAX_REPEAT lines), waiting for a band to
 *             be free if a new one is needed.
 */
uint8_t *DSPLineBuffer(void) {
    if (band != NULL && bandFilled + DSP_MAX_REPEAT > BAND_LINES) _SendBand();
    if (band == NULL) {
        xQueueReceive(freeBands,&band,portMAX_DELAY);
        bandFilled = 0;bandChanged = false;
    }
    return band + bandFilled * DSP_STRIDE;
}

/**
 * @brief      A line has been drawn (in DSPLineBuffer()'s line) : it is shown on one or
 *             more display lines. Lines are given from the top of the display down.
 *
 * @param      line    From DSPLineBuffer()
 * @param[in]  y       The first display line
 * @param[in]  repeat  How many (1 to DSP_MAX_REPEAT)
 */
void DSPLineOutput(uint8_t *line,int y,int repeat) {
    if (repeat > DSP_MAX_REPEAT) repeat = DSP_MAX_REPEAT;
    if (y < 0 || repeat < 1 || y + repeat > DSP_HEIGHT) return;                     // Off the display : not used.
    if (bandFilled > 0 && y != bandTop + bandFilled) {                              // Not the next : the band so far
        uint8_t *was = line;                                                        // goes, and this line starts another.
        _SendBand();                                                                // (Its copy doesn't read this line,
        line = DSPLineBuffer();                                                     // which is after the lines filled.)
        memmove(line,was,DSP_STRIDE);                                               // (It may be the same band again.)
    }
    if (bandFilled == 0) bandTop = y;
    uint32_t sum = 2166136261u;                                                     // FNV-1a, a word at a time.
    const uint32_t *word = (const uint32_t *)line;
    for (int i = 0;i < DSP_STRIDE / 4;i++) sum = (sum ^ word[i]) * 16777619u;
    for (int r = 0;r < repeat;r++) {
        if (r > 0) memcpy(line + r * DSP_STRIDE,line,DSP_STRIDE);
        if (!checksumValid[y + r] || checksum[y + r] != sum) {
            checksum[y + r] = sum;checksumValid[y + r] = true;
            bandChanged = true;
        }
    }
    bandFilled += repeat;
}

/**
 * @brief      The lines for now are done (the end of a frame) : copy the band being
 *             filled, if it has changed.
 */
void DSPLineEnd(void) {
    if (band != NULL && bandFilled == 0) {                                          // Taken, but nothing in it.
        xQueueSend(freeBands,&band,0);
        band = NULL;
    }
    _SendBand();
}
