#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_timer.h"
#include "esp_afe_sr_models.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "model_path.h"
#include "audio.h"

static const esp_afe_sr_iface_t *afe;
static esp_afe_sr_data_t *front;
static const esp_mn_iface_t *mn;
static model_iface_data_t *net;
static int frame_samples;
static int feed_samples;
static atomic_bool failed;

// Leave diagnostics visible instead of rebooting in a loop.
static void halt(const char *why)
{
    atomic_store(&failed, true);
    ESP_LOGE("speech", "HALT %s; check hardware/config and reset", why);
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}

static void feed_task(void *buffer)
{
    int16_t *pcm = buffer;
    while (!atomic_load(&failed)) {
        if (audio_read(pcm, feed_samples) != ESP_OK ||
            afe->feed(front, pcm) <= 0) halt("audio/feed");
    }
    vTaskDelete(NULL);
}

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void recognize(void)
{
    session_t session = {0};
    while (!atomic_load(&failed)) {
        afe_fetch_result_t *r = afe->fetch(front);
        if (!r || r->ret_value == ESP_FAIL || !r->data ||
            r->data_size != frame_samples * (int)sizeof(int16_t)) {
            halt("AFE fetch or frame length");
        }
        if (!session.listening) {
            if (r->wakeup_state == WAKENET_DETECTED) {
                mn->clean(net);
                session_wake(&session, now_ms());
                puts("WAKE");
            }
            continue;
        }
        esp_mn_state_t state = ESP_MN_STATE_TIMEOUT;
        if (session_active(&session, now_ms())) state = mn->detect(net, r->data);
        if (state == ESP_MN_STATE_DETECTING) continue;
        int id = 0;
        if (state == ESP_MN_STATE_DETECTED) {
            esp_mn_results_t *result = mn->get_results(net);
            if (result && result->num > 0) id = result->command_id[0];
        }
        int64_t at = now_ms();
        bool expired = state == ESP_MN_STATE_TIMEOUT || !session_active(&session, at);
        const command_t *cmd = session_finish(&session, id, at);
        if (atomic_load(&failed)) return;
        if (cmd) printf("CMD %d %s\n", cmd->id, cmd->code);
        else puts(expired ? "TIMEOUT" : "REJECT");
        mn->clean(net);
    }
}

static void init_models(void)
{
    // The model partition stays mapped for the lifetime of both engines.
    srmodel_list_t *models = esp_srmodel_init("model");
    if (!models) halt("model partition");
    char *wake = esp_srmodel_filter(models, "wn9_hilexin", NULL);
    char *chinese = esp_srmodel_filter(models, "mn6_cn", NULL);
    if (!wake || !chinese) halt("expected wn9_hilexin and mn6_cn");

    afe_config_t *cfg = afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (!cfg) halt("AFE config");
    cfg->aec_init = false;
    cfg->se_init = false;
    cfg->wakenet_init = true;
    cfg->wakenet_model_name = wake;
    cfg->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
    afe = esp_afe_handle_from_config(cfg);
    if (!afe) halt("AFE handle");
    front = afe->create_from_config(cfg);
    afe_config_free(cfg);
    if (!front || afe->get_feed_channel_num(front) != 1) halt("single mic AFE");
    feed_samples = afe->get_feed_chunksize(front);
    frame_samples = afe->get_fetch_chunksize(front);

    mn = esp_mn_handle_from_name(chinese);
    if (!mn) halt("MultiNet handle");
    net = mn->create(chinese, WINDOW_MS);
    if (!net || feed_samples <= 0 || frame_samples <= 0 ||
        frame_samples != mn->get_samp_chunksize(net)) halt("MultiNet frame mismatch");
    if (esp_mn_commands_alloc(mn, net) != ESP_OK) halt("command allocation");
    if (esp_mn_commands_clear() != ESP_OK) halt("command clear");
    for (int i = 1; i <= COMMAND_COUNT; i++) {
        const command_t *c = command_by_id(i);
        if (esp_mn_commands_add(c->id, c->pinyin) != ESP_OK) {
            ESP_LOGE("speech", "invalid phrase: %s", c->pinyin);
            halt("command add");
        }
    }
    if (esp_mn_commands_update() != NULL) halt("command validation");
    ESP_LOGI("speech", "wake=%s command=%s feed=%d fetch=%d", wake, chinese,
             feed_samples, frame_samples);
}

void app_main(void)
{
    if (!pins_allowed(CONFIG_CAR_BCLK, CONFIG_CAR_WS, CONFIG_CAR_SD))
        halt("configure AI Car microphone pins");
    if (!esp_psram_is_initialized()) halt("PSRAM");
    init_models();
    int16_t *pcm = calloc(feed_samples, sizeof(*pcm));
    if (!pcm || audio_start() != ESP_OK) halt("audio init");
    if (xTaskCreate(feed_task, "mic_feed", 4096, pcm, 5, NULL) != pdPASS)
        halt("feed task");
    puts("SPEECH_READY");
    recognize();
}
