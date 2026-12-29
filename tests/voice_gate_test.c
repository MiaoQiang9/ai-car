#include "../firmware/speech/main/voice_gate.h"
int main(void)
{
    voice_gate_t gate = {0};
    if (voice_take(&gate, 0)) return 1;
    voice_update(&gate, true, 100);
    if (!voice_take(&gate, 200)) return 2;
    voice_update(&gate, true, 300);
    if (voice_take(&gate, 300)) return 3;
    voice_update(&gate, false, 400);
    if (voice_take(&gate, 500)) return 4;
    voice_update(&gate, true, 600);
    voice_update(&gate, false, 700);
    if (voice_take(&gate, 1201)) return 5;
    voice_update(&gate, true, 1400);
    voice_update(&gate, false, 1500);
    if (!voice_take(&gate, 1800)) return 6;
    return 0;
}
