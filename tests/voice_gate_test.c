#include "../firmware/speech/main/voice_gate.h"

int main(void)
{
    voice_gate_t g = {0};
    if (voice_result(&g, 0, VOICE_OTHER) != VOICE_BLOCK) return 1;
    voice_update(&g, true, 100);
    if (voice_result(&g, 200, VOICE_OTHER) != VOICE_ALLOW) return 2;
    voice_update(&g, true, 300);
    if (voice_result(&g, 300, VOICE_STOP) != VOICE_BLOCK) return 3;
    voice_update(&g, false, 400);
    if (voice_result(&g, 500, VOICE_MOVE) != VOICE_BLOCK) return 4;
    voice_update(&g, true, 600);
    voice_update(&g, false, 700);
    if (voice_result(&g, 1201, VOICE_MOVE) != VOICE_BLOCK) return 5;
    voice_update(&g, true, 1400);
    voice_update(&g, false, 1500);
    if (voice_result(&g, 2000, VOICE_MOVE) != VOICE_ALLOW) return 6;

    // A movement decoded mid-utterance must not steal the subsequent STOP.
    voice_update(&g, true, 2100);
    voice_update(&g, true, 2324);
    if (voice_result(&g, 2324, VOICE_MOVE) != VOICE_EARLY) return 7;
    voice_update(&g, true, 2676);
    voice_update(&g, false, 2700);
    if (voice_result(&g, 2710, VOICE_MOVE) != VOICE_EARLY) return 8;
    if (voice_result(&g, 2720, VOICE_OTHER) != VOICE_EARLY) return 9;
    if (voice_result(&g, 2730, VOICE_STOP) != VOICE_ALLOW) return 10;
    if (voice_result(&g, 2740, VOICE_STOP) != VOICE_BLOCK) return 11;

    voice_update(&g, true, 3000);
    if (voice_result(&g, 3100, VOICE_STOP) != VOICE_ALLOW) return 12;
    voice_update(&g, false, 3200);
    voice_update(&g, true, 3300);
    if (voice_result(&g, 3400, VOICE_MOVE) != VOICE_EARLY) return 13;
    voice_update(&g, false, 3500);
    if (voice_result(&g, 3901, VOICE_STOP) != VOICE_BLOCK) return 14;
    voice_update(&g, true, 4000);
    voice_update(&g, false, 4100);
    if (voice_result(&g, 4200, VOICE_MOVE) != VOICE_ALLOW) return 15;
    voice_update(&g, true, 5000);
    if (voice_result(&g, 5000, VOICE_ASLEEP_COMMAND) != VOICE_IGNORE) return 16;
    voice_update(&g, false, 5050);
    if (voice_result(&g, 5100, VOICE_OTHER) != VOICE_ALLOW) return 17;
    if (voice_result(&g, 5150, VOICE_MOVE) != VOICE_BLOCK) return 18;
    voice_update(&g, true, 6000);
    if (voice_result(&g, 6500, VOICE_ASLEEP_COMMAND) != VOICE_IGNORE) return 19;
    if (voice_result(&g, 6601, VOICE_OTHER) != VOICE_BLOCK) return 20;
    return 0;
}
