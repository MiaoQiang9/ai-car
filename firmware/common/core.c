#include "core.h"

static const command_t commands[COMMAND_COUNT] = {
    {1, "FORWARD",  "qian jin"},
    {2, "BACKWARD", "hou tui"},
    {3, "LEFT",     "zuo zhuan"},
    {4, "RIGHT",    "you zhuan"},
    {5, "STOP",     "ting zhi"},
};

const command_t *command_by_id(int id)
{
    if (id < 1 || id > COMMAND_COUNT) return NULL;
    return &commands[id - 1];
}

void session_wake(session_t *s, int64_t now_ms)
{
    s->listening = true;
    s->deadline_ms = now_ms + WINDOW_MS;
}

bool session_active(const session_t *s, int64_t now_ms)
{
    return s->listening && now_ms < s->deadline_ms;
}

// Only accepted commands renew the listening window, never a motor timer.
const command_t *session_accept(session_t *s, int id, int64_t now_ms)
{
    if (!session_active(s, now_ms)) {
        s->listening = false;
        return NULL;
    }
    const command_t *cmd = command_by_id(id);
    if (cmd) session_wake(s, now_ms);
    return cmd;
}

int16_t left_pcm(uint32_t slot)
{
    // MSB-aligned signed 24-bit sample in a 32-bit Philips I2S slot.
    int32_t value = (int32_t)(slot >> 16);
    return (int16_t)(value >= 32768 ? value - 65536 : value);
}

void levels_add(levels_t *levels, int16_t sample)
{
    int32_t v = sample;
    uint32_t amplitude = (uint32_t)(v < 0 ? -v : v);
    levels->sum_squares += (uint64_t)amplitude * amplitude;
    if (amplitude > levels->peak) levels->peak = amplitude;
    if (v == INT16_MIN || v == INT16_MAX) levels->clipped++;
    levels->samples++;
}

static bool candidate(int pin)
{
    // Conservative S3 N16R8 allow-list. Also check the actual board schematic.
    return (pin >= 1 && pin <= 18 && pin != 3) || pin == 21 ||
           (pin >= 38 && pin <= 42) || pin == 47 || pin == 48;
}

bool pins_allowed(int bclk, int ws, int sd)
{
    return candidate(bclk) && candidate(ws) && candidate(sd) &&
           bclk != ws && ws != sd && bclk != sd;
}
