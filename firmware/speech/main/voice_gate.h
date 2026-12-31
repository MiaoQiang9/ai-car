#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { VOICE_TAIL_MS = 600 };

// Each VAD onset authorizes at most one result, including a wake phrase.
typedef struct {
    bool speaking;
    bool pending;
    bool stop_only;
    int64_t last_voice_ms;
} voice_gate_t;

static inline void voice_update(voice_gate_t *g, bool speech, int64_t now)
{
    if (speech) {
        if (!g->speaking) {
            g->pending = true;
            g->stop_only = false;
        }
        g->last_voice_ms = now;
    }
    g->speaking = speech;
}

typedef enum { VOICE_BLOCK, VOICE_EARLY, VOICE_ALLOW, VOICE_IGNORE } voice_result_t;
typedef enum { VOICE_OTHER, VOICE_MOVE, VOICE_STOP, VOICE_ASLEEP_COMMAND } voice_kind_t;

// An early movement candidate can preempt the rest of a spoken STOP.
// Never queue it. Keep only STOP eligible until the next VAD onset.
static inline voice_result_t voice_result(voice_gate_t *g, int64_t now, voice_kind_t kind)
{
    if (!g->pending || now - g->last_voice_ms > VOICE_TAIL_MS) {
        g->pending = false;
        return VOICE_BLOCK;
    }
    // A non-wake prediction while asleep must not consume the wake permit.
    if (kind == VOICE_ASLEEP_COMMAND) return VOICE_IGNORE;
    if (kind != VOICE_STOP && (g->stop_only || (kind == VOICE_MOVE && g->speaking))) {
        g->stop_only = true;
        return VOICE_EARLY;
    }
    g->pending = false;
    return VOICE_ALLOW;
}
