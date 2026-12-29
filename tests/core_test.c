#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "core.h"

int main(void)
{
    const char *codes[] = {"FORWARD","BACKWARD","LEFT","RIGHT","STOP"};
    const char *words[] = {"qian jin","hou tui","zuo zhuan","you zhuan","ting zhi"};
    session_t s = {0};
    assert(COMMAND_COUNT == 5);
    for (int i = 1; i <= 5; i++) {
        assert(!session_accept(&s, i, 0));
        session_wake(&s, 100);
        const command_t *c = session_accept(&s, i, 100 + WINDOW_MS - 1);
        assert(c && c->id == i && !strcmp(c->code, codes[i-1]));
        assert(!strcmp(c->pinyin, words[i-1]));
        assert(session_active(&s, 100 + WINDOW_MS));
        s = (session_t){0};
    }
    for (int i = -2; i <= 7; i++) {
        if (i >= 1 && i <= 5) continue;
        session_wake(&s, 0);
        assert(!session_accept(&s, i, 12));
        assert(session_active(&s, 13));
        assert(!session_active(&s, WINDOW_MS));
    }
    session_wake(&s, 50);
    assert(!session_accept(&s, 1, 50 + WINDOW_MS));
    session_wake(&s, 9000);
    assert(session_accept(&s, 5, 9010)->id == 5);
    assert(WINDOW_MS == 10000);
    assert(session_accept(&s, 1, 18000)->id == 1);
    assert(session_accept(&s, 3, 27000)->id == 3);
    assert(session_accept(&s, 4, 36000)->id == 4);
    assert(session_accept(&s, 2, 45000)->id == 2);
    assert(session_accept(&s, 5, 54000)->id == 5);
    assert(!session_accept(&s, 0, 63999));
    assert(!session_accept(&s, 1, 64000));
    assert(!s.listening);
    assert(left_pcm(0x12345600u) == 0x1234);
    assert(left_pcm(0x80000000u) == -32768);
    assert(left_pcm(0xffffff00u) == -1);
    assert(left_pcm(0x7fffff00u) == 32767);
    assert(left_pcm(0xffffu) == 0);
    levels_t lv = {0};
    for (int i = 0; i < SAMPLE_HZ; i++) levels_add(&lv, INT16_MIN);
    assert(lv.clipped == SAMPLE_HZ && lv.samples == SAMPLE_HZ);
    assert(lv.peak == 32768 && lv.sum_squares == 17179869184000ULL);
    levels_t zero = {0};
    levels_add(&zero, 0);
    assert(!zero.clipped && !zero.peak && !zero.sum_squares);
    assert(pins_allowed(4, 5, 6));
    assert(!pins_allowed(-1, 5, 6));
    assert(!pins_allowed(4, 4, 6));
    assert(!pins_allowed(4, 6, 6));
    assert(!pins_allowed(6, 4, 6));
    assert(!pins_allowed(14, 15, 32));
    assert(!pins_allowed(19, 5, 6));
    assert(!pins_allowed(4, 5, 35));
    puts("PASS commands, wake window, PCM, levels, pins");
}
