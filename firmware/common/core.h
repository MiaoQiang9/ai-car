#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SAMPLE_HZ = 16000, WINDOW_MS = 10000, COMMAND_COUNT = 5 };

typedef struct {
    int id;
    const char *code;
    const char *pinyin;
} command_t;

typedef struct {
    bool listening;
    int64_t deadline_ms;
} session_t;

typedef struct {
    uint64_t sum_squares;
    uint32_t peak;
    uint32_t clipped;
    uint32_t samples;
} levels_t;

const command_t *command_by_id(int id);
void session_wake(session_t *s, int64_t now_ms);
bool session_active(const session_t *s, int64_t now_ms);
const command_t *session_accept(session_t *s, int id, int64_t now_ms);
int16_t left_pcm(uint32_t slot);
void levels_add(levels_t *levels, int16_t sample);
bool pins_allowed(int bclk, int ws, int sd);
