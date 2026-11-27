/* Lab7-1：中間鍵開始／暫停；PB15故意卡住，交給WDT重新開機。 */
#include <stdio.h>
#include <stdlib.h>
#include "lab7_support.h"
#define START_PAUSE_KEY 5u
#define RANDOM_INTERVAL_MS 1000u
static void ShowAnswers(unsigned number)
{
    int a=(int)(number/100u),b=(int)(number%100u);char text[32];
    sprintf(text,"%d+%d=%d",a,b,a+b);Lab_Line(0,text);
    sprintf(text,"%d-%d=%d",a,b,a-b);Lab_Line(1,text);
    sprintf(text,"%d*%d=%d",a,b,a*b);Lab_Line(2,text);
    if(b==0)sprintf(text,"%d/0=ERROR",a);
    else sprintf(text,"%d/%d=%.2f",a,b,(double)a/b);
    Lab_Line(3,text);
}
int main(void)
{
    uint8_t running=0u,seeded=0u,key;unsigned number=0u;
    uint32_t now,last_update=0u;
    Lab_Init();Lab_EnableWatchdog();Lab_SegNumber(0u);
    Lab_Line(0,"S: START/PAUSE");
    while(1){
        now=Lab_Millis();key=Lab_ReadKey();
        if(key==START_PAUSE_KEY){
            running=(uint8_t)!running;
            if(running){
                /* 第一次開始才設種子；之後保留亂數序列，不每圈重設。 */
                if(!seeded){srand((unsigned)now);seeded=1u;}
                last_update=now;
                Lab_Line(0,"RUNNING");Lab_Line(1,"");Lab_Line(2,"");Lab_Line(3,"");
            }else ShowAnswers(number);
        }
        if(running && (uint32_t)(now-last_update)>=RANDOM_INTERVAL_MS){
            last_update+=RANDOM_INTERVAL_MS;
            number=(unsigned)rand()%10000u;Lab_SegNumber((uint16_t)number);
        }
        /* 只在正常主流程餵狗；PB15卡住後就不會再跑到這裡。 */
        Lab_FeedDog();
    }
}
