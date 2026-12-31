#include "../firmware/speech/main/decode_window.h"

int main(void)
{
    decode_window_t w = {0};
    if (decode_step(&w, false, 0) != DECODE_IDLE) return 1;
    if (decode_step(&w, false, 5999) != DECODE_IDLE) return 2;
    if (decode_step(&w, true, 6000) != DECODE_START) return 3;
    if (decode_step(&w, true, 6600) != DECODE_FEED) return 4;
    if (decode_step(&w, false, 6800) != DECODE_FEED) return 5;
    // A second utterance in the tail is already in the live stream.
    if (decode_step(&w, true, 7000) != DECODE_FEED) return 6;
    if (decode_step(&w, false, 7600) != DECODE_FEED) return 7;
    if (decode_step(&w, false, 7601) != DECODE_CLOSE) return 8;
    if (decode_step(&w, false, 7700) != DECODE_IDLE) return 9;
    if (decode_step(&w, true, 12000) != DECODE_START) return 10;
    return 0;
}
