/* Lab4.1：中音 Do Re Mi Fa So La Si，各響 0.2 秒、停 0.2 秒。
 * 開機播放一遍，完成後保持安靜；再按 Reset 可重播。
 */
#include "lab_support.h"
static const uint16_t notes[7]={523u,587u,659u,698u,784u,880u,988u};
static uint8_t note_index=0u, gap=0u, finished=0u;
static uint32_t phase_started=0u;
static void App_Init(uint32_t now)
{
    note_index=0u;gap=0u;finished=0u;phase_started=now;
    Tone_Play(notes[0],200u);
}
static void App_Step(uint32_t now)
{
    if(finished || (uint32_t)(now-phase_started)<200u)return;
    phase_started+=200u;
    if(!gap) { Tone_Stop();gap=1u; }
    else {
        gap=0u;++note_index;
        if(note_index>=7u){finished=1u;Tone_Stop();}
        else Tone_Play(notes[note_index],200u);
    }
}
int main(void)
{
    uint32_t now;
    Lab_Init(0u,0u); App_Init(Lab_Millis());
    while(1){now=Lab_Millis();App_Step(now);Lab_Service(now);}
}
