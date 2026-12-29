#pragma once
#include <stdbool.h>
#include <stdint.h>

// Each VAD onset authorizes at most one result, including a wake phrase.
typedef struct {
    bool speaking;
    bool pending;
    int64_t last_voice_ms;
} voice_gate_t;

static inline void voice_update(voice_gate_t *g, bool speech, int64_t now)
{
    if (speech) {
        if (!g->speaking) g->pending = true;
        g->last_voice_ms = now;
    }
    g->speaking = speech;
}

static inline bool voice_take(voice_gate_t *g, int64_t now)
{
    // Allow for decoder latency after the last speech frame.
    bool valid = g->pending && now - g->last_voice_ms <= 600;
    g->pending = false;
    return valid;
}
