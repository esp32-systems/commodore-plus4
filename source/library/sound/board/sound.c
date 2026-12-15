// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sound.c
//      Purpose :   Sound on the board : the ES8311 codec, fed over I2S by a task
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The ES8311 is set up over the board's I2C bus (with Espressif's esp_codec_dev), and
//      takes its samples over I2S 0, the P4 being the I2S master. It drives the 3.5mm jack
//      itself (there is no amplifier), and is mono. GPIO6 high powers it.
//
//      A task on the second core asks the source for a block of samples at a time and
//      writes it to I2S ; the write waits while the DMA buffers are full, so it keeps pace.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "board_private.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"

#define SAMPLE_RATE         (48000)
#define I2S_PORT            (0)
#define MCLK_GPIO           (13)
#define BCLK_GPIO           (12)
#define WS_GPIO             (10)
#define DOUT_GPIO           (9)
#define POWER_GPIO          (6)
#define START_VOLUME        (70)
#define BLOCK               (256)                                                   // Frames at a time : 5.3ms
#define TASK_PRIORITY       (10)

// Set by the machine on one core, and read by the task on the other.
static volatile SNDSOURCE source = NULL;
static esp_codec_dev_handle_t codec = NULL;

/**
 * @brief      The sound task : a block from the source (or silence), made mono, to the
 *             codec, for ever.
 */
static void _SoundTask(void *parameter) {
    static int16_t block[BLOCK * 2];
    while (true) {
        // (Copied, as it may change between the test and the call.)
        SNDSOURCE s = source;
        if (s != NULL) s(block,BLOCK); else memset(block,0,sizeof(block));
        for (int i = 0;i < BLOCK;i++) {
            // The jack only has one channel, so each side is the average of the two.
            int16_t mono = (int16_t)(((int)block[i * 2] + (int)block[i * 2 + 1]) / 2);
            block[i * 2] = block[i * 2 + 1] = mono;
        }
        // This waits for room, so it is what sets the pace.
        esp_codec_dev_write(codec,block,sizeof(block));
    }
}

/**
 * @brief      Start the sound : power the codec, start I2S, set the codec up, and start
 *             the task, silent.
 */
void SNDInitialise(void) {
    static bool started = false;
    if (started) return;
    started = true;

    // Power the codec, and give it time to start.
    gpio_config_t io = { .pin_bit_mask = 1ULL << POWER_GPIO,.mode = GPIO_MODE_OUTPUT };
    gpio_config(&io);
    gpio_set_level(POWER_GPIO,1);
    vTaskDelay(pdMS_TO_TICKS(10));

    // I2S : the P4 makes the clocks, and only sends.
    i2s_chan_handle_t channel = NULL;
    i2s_chan_config_t channelConfig = I2S_CHANNEL_DEFAULT_CONFIG(I2S_PORT,I2S_ROLE_MASTER);
    channelConfig.auto_clear = true;                                                // Silence if it runs out.
    if (i2s_new_channel(&channelConfig,&channel,NULL) != ESP_OK) { ERROR("I2S");return; }
    i2s_std_config_t stdConfig = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO),
        .gpio_cfg = { .mclk = MCLK_GPIO,.bclk = BCLK_GPIO,.ws = WS_GPIO,.dout = DOUT_GPIO,.din = I2S_GPIO_UNUSED },
    };
    if (i2s_channel_init_std_mode(channel,&stdConfig) != ESP_OK) { ERROR("I2S mode");return; }
    i2s_channel_enable(channel);

    // The codec is told what to do over I2C, and sent its samples over I2S.
    audio_codec_i2s_cfg_t i2sConfig = { .port = I2S_PORT,.tx_handle = channel };
    audio_codec_i2c_cfg_t i2cConfig = { .addr = ES8311_CODEC_DEFAULT_ADDR,.bus_handle = _BoardI2CBus() };
    es8311_codec_cfg_t es8311Config = {
        .ctrl_if = audio_codec_new_i2c_ctrl(&i2cConfig),
        .gpio_if = audio_codec_new_gpio(),
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = -1,                                                               // No amplifier
        .master_mode = false,.use_mclk = true,
        .hw_gain = { .pa_voltage = 3.3,.codec_dac_voltage = 3.3 },
    };
    esp_codec_dev_cfg_t deviceConfig = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
        .codec_if = es8311_codec_new(&es8311Config),
        .data_if = audio_codec_new_i2s_data(&i2sConfig),
    };
    codec = esp_codec_dev_new(&deviceConfig);
    if (codec == NULL) { ERROR("ES8311");return; }
    esp_codec_dev_sample_info_t format = { .sample_rate = SAMPLE_RATE,.channel = 2,.bits_per_sample = 16 };
    if (esp_codec_dev_open(codec,&format) != ESP_CODEC_DEV_OK) { ERROR("ES8311 open");return; }
    SNDSetVolume(START_VOLUME);

    // The second core, so a frame that is slow to draw doesn't break the sound.
    xTaskCreatePinnedToCore(_SoundTask,"sound",4096,NULL,TASK_PRIORITY,NULL,BOARD_SERVICE_CORE);
}

/**
 * @brief      Set where the samples come from.
 *
 * @param[in]  s  Called from the sound's task for each block ; NULL for silence
 */
void SNDSetSource(SNDSOURCE s) {
    source = s;
}

/**
 * @brief      How fast the samples are played.
 *
 * @return     Samples a second
 */
int SNDSampleRate(void) {
    return SAMPLE_RATE;
}

/**
 * @brief      Set the volume.
 *
 * @param[in]  volume  0 to 100. Anything outside is made the nearest.
 */
void SNDSetVolume(int volume) {
    if (codec != NULL) esp_codec_dev_set_out_vol(codec,volume < 0 ? 0 : (volume > 100 ? 100 : volume));
}
