#include <stdio.h>
#include <string.h>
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
#include "decode_window.h"

static const esp_afe_sr_iface_t *afe;
static esp_afe_sr_data_t *front;
static const esp_mn_iface_t *mn;
static model_iface_data_t *net;
// Keep the wake phrase outside the five action IDs.
enum { WAKE_ID = COMMAND_COUNT + 1 };
#define WAKE_PINYIN "xiao che xiao che"
// Trial setting for this phrase only. Keep the five action thresholds unchanged.
#define WAKE_THRESHOLD 0.11f
static int frame_samples;
static int feed_samples;
static atomic_bool failed;

// Count audio samples, not elapsed UART or task time. No audio is retained.
static unsigned segment;
static uint64_t voice_samples;

static unsigned voice_ms(void)
{
    return (unsigned)(voice_samples * 1000 / SAMPLE_HZ);
}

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

static void detect_frame(session_t *session, voice_gate_t *gate, int16_t *frame)
{
    esp_mn_state_t state = mn->detect(net, frame);
    if (state == ESP_MN_STATE_DETECTING) return;

    // Snapshot candidates before clean() invalidates the decoder's result.
    int ids[ESP_MN_RESULT_MAX_NUM], count = 0;
    float scores[ESP_MN_RESULT_MAX_NUM];
    if (state == ESP_MN_STATE_DETECTED) {
        esp_mn_results_t *result = mn->get_results(net);
        if (result) {
            while (count < result->num && count < ESP_MN_RESULT_MAX_NUM) {
                ids[count] = result->command_id[count];
                scores[count] = result->prob[count];
                count++;
            }
        }
    }
    mn->clean(net);
    if (atomic_load(&failed)) return;
    int64_t at = now_ms();
    // Decoder timeouts reset the model, not the independent idle timer.
    if (state != ESP_MN_STATE_DETECTED) {
        printf("MN_TIMEOUT seg=%u ms=%u active=%d\n", segment, voice_ms(), gate->speaking);
        return;
    }
    int id = count ? ids[0] : 0;
    voice_kind_t kind = VOICE_OTHER;
    if (!session->listening && id != WAKE_ID)
        kind = VOICE_ASLEEP_COMMAND;
    else if (session->listening && command_by_id(id))
        kind = id == 5 ? VOICE_STOP : VOICE_MOVE;
    voice_result_t result = voice_result(gate, at, kind);
    if (result == VOICE_IGNORE) {
        printf("BLOCK ASLEEP %d\n", id);
    } else if (result == VOICE_EARLY) {
        printf("BLOCK EARLY_MOTION %d\n", id);
    } else if (result == VOICE_BLOCK) {
        printf("BLOCK NO_NEW_SPEECH %d\n", id);
    } else if (id == WAKE_ID) {
        session_wake(session, at);
        puts("WAKE");
    } else if (session->listening) {
        const command_t *cmd = session_accept(session, id, at);
        if (cmd) printf("CMD %d %s\n", cmd->id, cmd->code);
        else puts(session->listening ? "REJECT" : "TIMEOUT");
    }
    printf("DIAG seg=%u ms=%u active=%d gate=%d n=%d",
           segment, voice_ms(), gate->speaking, result == VOICE_ALLOW, count);
    for (int i = 0; i < count; i++) printf(" %d:%.5f", ids[i], scores[i]);
    putchar('\n');
}

// AFE chunks (including the prefix) can straddle MultiNet frames.
static void feed_decoder(session_t *session, voice_gate_t *gate, int16_t *frame,
                         int *used, const int16_t *src, int remaining)
{
    while (remaining > 0) {
        int n = frame_samples - *used;
        if (n > remaining) n = remaining;
        memcpy(frame + *used, src, n * sizeof(*src));
        src += n;
        remaining -= n;
        *used += n;
        if (*used == frame_samples) {
            detect_frame(session, gate, frame);
            *used = 0;
        }
    }
}

static void recognize(void)
{
    session_t session = {0};
    voice_gate_t gate = {0};
    decode_window_t window = {0};
    int16_t *frame = calloc(frame_samples, sizeof(*frame));
    if (!frame) halt("MultiNet frame allocation");
    int used = 0;
    puts("SPEECH_READY");
    while (!atomic_load(&failed)) {
        afe_fetch_result_t *r = afe->fetch(front);
        if (!r || r->ret_value == ESP_FAIL || !r->data ||
            r->data_size <= 0 || r->data_size % sizeof(int16_t))
            halt("AFE fetch or frame length");

        // The listening deadline must still run when no audio is decoded.
        int64_t now = now_ms();
        if (session.listening && !session_active(&session, now)) {
            session.listening = false;
            gate.pending = false;
            used = 0;
            mn->clean(net);
            puts("TIMEOUT");
        }
        bool speech = r->vad_state == VAD_SPEECH;
        decode_step_t step = decode_step(&window, speech, now);
        if (step == DECODE_IDLE) continue;
        bool onset = speech && !gate.speaking;
        if (!speech && gate.speaking)
            printf("VAD_END seg=%u ms=%u\n", segment, voice_ms());
        if (step == DECODE_CLOSE || onset) {
            if (gate.pending)
                printf("NO_MATCH seg=%u ms=%u stop_only=%d\n", segment, voice_ms(), gate.stop_only);
        }
        if (step == DECODE_CLOSE) {
            gate = (voice_gate_t){0};
            used = 0;
            mn->clean(net);
            continue;
        }
        if (onset) {
            segment++;
            voice_samples = 0;
        }
        int samples = r->data_size / sizeof(int16_t);
        if (speech) voice_samples += samples;
        voice_update(&gate, speech, now);
        if (step == DECODE_START) {
            // Restore the onset that AFE observed before declaring speech.
            int bytes = r->vad_cache_size;
            if (bytes < 0 || bytes % sizeof(int16_t) || (bytes && !r->vad_cache))
                halt("AFE VAD prefix");
            printf("MN_START seg=%u prefix_bytes=%d\n", segment, bytes);
            if (bytes)
                feed_decoder(&session, &gate, frame, &used, r->vad_cache, bytes / sizeof(int16_t));
        }
        feed_decoder(&session, &gate, frame, &used, r->data, samples);
    }
    free(frame);
}

static void init_models(void)
{
    // The model partition stays mapped for the lifetime of both engines.
    srmodel_list_t *models = esp_srmodel_init("model");
    if (!models) halt("model partition");
    char *chinese = esp_srmodel_filter(models, "mn6_cn", NULL);
    if (!chinese) halt("expected mn6_cn");

    afe_config_t *cfg = afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (!cfg) halt("AFE config");
    cfg->aec_init = false;
    cfg->se_init = false;
    cfg->vad_init = true;
    cfg->vad_min_speech_ms = 96;
    cfg->vad_min_noise_ms = 160;
    cfg->vad_delay_ms = 128;
    cfg->wakenet_init = false;
    cfg->wakenet_model_name = NULL;
    cfg->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
    afe = esp_afe_handle_from_config(cfg);
    if (!afe) halt("AFE handle");
    front = afe->create_from_config(cfg);
    afe_config_free(cfg);
    if (!front || afe->get_feed_channel_num(front) != 1) halt("single mic AFE");
    feed_samples = afe->get_feed_chunksize(front);

    mn = esp_mn_handle_from_name(chinese);
    if (!mn) halt("MultiNet handle");
    net = mn->create(chinese, 6000);
    if (!net || feed_samples <= 0) halt("MultiNet init");
    frame_samples = mn->get_samp_chunksize(net);
    if (frame_samples <= 0) halt("MultiNet frame size");
    if (esp_mn_commands_alloc(mn, net) != ESP_OK) halt("command allocation");
    if (esp_mn_commands_clear() != ESP_OK) halt("command clear");
    for (int i = 1; i <= COMMAND_COUNT; i++) {
        const command_t *c = command_by_id(i);
        if (esp_mn_commands_add(c->id, c->pinyin) != ESP_OK) {
            ESP_LOGE("speech", "invalid phrase: %s", c->pinyin);
            halt("command add");
        }
    }
    if (esp_mn_commands_add(WAKE_ID, WAKE_PINYIN) != ESP_OK) halt("wake phrase");
    esp_mn_phrase_t *wake = esp_mn_commands_get_from_string(WAKE_PINYIN);
    if (!wake || wake->command_id != WAKE_ID) halt("wake phrase lookup");
    wake->threshold = WAKE_THRESHOLD;
    if (esp_mn_commands_update() != NULL) halt("command validation");
    ESP_LOGI("speech", "wake phrase threshold requested=%.2f", WAKE_THRESHOLD);
    ESP_LOGI("speech", "wake=%s command=%s feed=%d frame=%d", WAKE_PINYIN, chinese,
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
    recognize();
}
