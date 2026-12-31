#pragma once
#include "voice_gate.h"

// Keep feeding through the gate's result window. A short pause must not
// replay the AFE prefix into a still-running decoder.
typedef enum { DECODE_IDLE, DECODE_START, DECODE_FEED, DECODE_CLOSE } decode_step_t;

typedef struct {
    bool running;
    int64_t last_speech_ms;
} decode_window_t;

static inline decode_step_t decode_step(decode_window_t *w, bool speech, int64_t now)
{
    if (speech) {
        w->last_speech_ms = now;
        if (!w->running) {
            w->running = true;
            return DECODE_START;
        }
    }
    if (!w->running) return DECODE_IDLE;
    if (now - w->last_speech_ms <= VOICE_TAIL_MS) return DECODE_FEED;
    w->running = false;
    return DECODE_CLOSE;
}
