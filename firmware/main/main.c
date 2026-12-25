#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include "sdkconfig.h"
#include "esp_flash.h"
#include "esp_psram.h"
#include "esp_log.h"
#include "audio.h"

void app_main(void)
{
    uint32_t flash = 0;
    ESP_ERROR_CHECK(esp_flash_get_physical_size(NULL, &flash));
    printf("BOARD flash_bytes=%" PRIu32, flash);
#ifdef CONFIG_SPIRAM
    printf(" psram_bytes=%zu\n", esp_psram_get_size());
#else
    puts(" psram=disabled");
#endif
    puts("AI_CAR_READY");

#ifdef CONFIG_CAR_AUDIO
    esp_err_t err = audio_start();
    if (err != ESP_OK) {
        ESP_LOGE("probe", "AUDIO_INIT_FAILED %s", esp_err_to_name(err));
        return;
    }
    int16_t block[160];
    levels_t levels = {0};
    while (true) {
        err = audio_read(block, 160);
        if (err != ESP_OK) {
            ESP_LOGE("probe", "AUDIO_READ_FAILED %s", esp_err_to_name(err));
            return;
        }
        for (int i = 0; i < 160; i++) levels_add(&levels, block[i]);
        if (levels.samples >= SAMPLE_HZ) {
            uint32_t rms = (uint32_t)sqrt((double)levels.sum_squares / levels.samples);
            printf("AUDIO rms=%" PRIu32 " peak=%" PRIu32 " clipped=%" PRIu32 "\n",
                   rms, levels.peak, levels.clipped);
            levels = (levels_t){0};
        }
    }
#endif
}
