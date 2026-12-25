#include "audio.h"
#include "sdkconfig.h"
#include "driver/i2s_std.h"
#include "esp_log.h"

static i2s_chan_handle_t rx;

esp_err_t audio_start(void)
{
#if defined(CONFIG_CAR_BCLK) && defined(CONFIG_CAR_WS) && defined(CONFIG_CAR_SD)
    const int bclk = CONFIG_CAR_BCLK, ws = CONFIG_CAR_WS, sd = CONFIG_CAR_SD;
#else
    const int bclk = -1, ws = -1, sd = -1;
#endif
    if (!pins_allowed(bclk, ws, sd)) {
        ESP_LOGE("audio", "Check AI Car GPIOs in menuconfig: BCLK=%d WS=%d SD=%d", bclk, ws, sd);
        return ESP_ERR_INVALID_ARG;
    }
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    esp_err_t err = i2s_new_channel(&channel, NULL, &rx);
    if (err != ESP_OK) return err;

    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_HZ),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                        I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED, .bclk = bclk, .ws = ws,
            .dout = I2S_GPIO_UNUSED, .din = sd,
        },
    };
    err = i2s_channel_init_std_mode(rx, &config);
    if (err == ESP_OK) err = i2s_channel_enable(rx);
    if (err != ESP_OK) {
        i2s_del_channel(rx);
        rx = NULL;
    }
    return err;
}

esp_err_t audio_read(int16_t *mono, size_t samples)
{
    static uint32_t stereo[256][2];
    while (samples) {
        size_t n = samples > 256 ? 256 : samples;
        size_t bytes = n * sizeof(stereo[0]), read = 0;
        esp_err_t err = i2s_channel_read(rx, stereo, bytes, &read, 1000);
        if (err != ESP_OK) return err;
        if (read != bytes) return ESP_ERR_INVALID_SIZE;
        for (size_t i = 0; i < n; i++) *mono++ = left_pcm(stereo[i][0]);
        samples -= n;
    }
    return ESP_OK;
}
