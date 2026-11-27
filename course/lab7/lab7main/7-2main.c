/* Lab7-2：左上開始／停，中上記錄，右上清除；每100ms算一秒。 */
#include <stdio.h>
#include "lab7_support.h"
#define START_STOP_KEY 1u
#define RECORD_KEY 2u
#define CLEAR_KEY 3u
#define SIMULATED_SECOND_MS 100u
static uint32_t elapsed_seconds,base_ms;
static uint8_t running,record_count;
static void UpdateTime(uint32_t now)
{
    uint32_t steps;
    if(!running)return;
    steps=(uint32_t)(now-base_ms)/SIMULATED_SECOND_MS;
    base_ms+=steps*SIMULATED_SECOND_MS;
    elapsed_seconds=(elapsed_seconds+steps)%6000u;
}
int main(void)
{
    uint8_t key,row;uint32_t now;char text[24];
    Lab_Init();Lab_SegNumber(0u);Lab_SegDots(2u);
    while(1){
        now=Lab_Millis();UpdateTime(now);key=Lab_ReadKey();
        if(key==START_STOP_KEY){running=(uint8_t)!running;if(running)base_ms=now;}
        else if(key==RECORD_KEY && record_count<4u){
            sprintf(text,"%u: %02lu:%02lu",(unsigned)(record_count+1u),
                    (unsigned long)(elapsed_seconds/60u),(unsigned long)(elapsed_seconds%60u));
            Lab_Line(record_count,text);++record_count;
        }else if(key==CLEAR_KEY){
            running=0u;elapsed_seconds=0u;record_count=0u;base_ms=now;
            for(row=0u;row<4u;++row)Lab_Line(row,"");
        }
        Lab_SegNumber((uint16_t)((elapsed_seconds/60u)*100u+elapsed_seconds%60u));
    }
}
