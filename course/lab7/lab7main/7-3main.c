/* Lab7-3：依投影片九鍵配置；PB15清除，閒置後關畫面並保留資料。 */
#include <stdio.h>
#include "NUC100Series.h"
#include "lab7_support.h"
#define IDLE_SLEEP_MS 10000u
#define INPUT_MAX 9999u
static unsigned operand_a,operand_b;
static uint8_t editing_b,has_a,has_b,has_answer,divide_error;
static char operation='+';
static double answer;
static void ClearCalculation(void)
{
    operand_a=0u;operand_b=0u;editing_b=0u;has_a=0u;has_b=0u;
    has_answer=0u;divide_error=0u;answer=0.0;operation='+';
}
static void AddDigit(unsigned digit)
{
    unsigned *operand;
    if(has_answer){ClearCalculation();}
    operand=editing_b?&operand_b:&operand_a;
    /* 限制四位輸入，避免不斷乘10造成溢位。 */
    if(*operand<=(INPUT_MAX-digit)/10u){
        *operand=*operand*10u+digit;
        if(editing_b)has_b=1u;else has_a=1u;
    }
}
static void Calculate(void)
{
    if(!has_a || !has_b)return;
    divide_error=0u;
    switch(operation){
        case '+':answer=(double)operand_a+operand_b;break;
        case '-':answer=(double)operand_a-operand_b;break;
        case '*':answer=(double)operand_a*operand_b;break;
        default:if(!operand_b)divide_error=1u;else answer=(double)operand_a/operand_b;break;
    }
    has_answer=1u;
}
static void HandleKey(uint8_t key)
{
    if(key==1u)AddDigit(1u);
    else if(key==2u)AddDigit(2u);
    else if(key==4u)AddDigit(3u);
    else if(key==5u)AddDigit(4u);
    else if(key==7u)Calculate();
    else if(has_a){
        if(key==3u)operation='+';
        else if(key==6u)operation='-';
        else if(key==8u)operation='/';
        else if(key==9u)operation='*';
        else return;
        editing_b=1u;has_answer=0u;divide_error=0u;
    }
}
static void DrawCalculation(void)
{
    char text[40];
    if(has_a)sprintf(text,"A: %u",operand_a);else sprintf(text,"A:");
    Lab_Line(0,text);
    if(editing_b)sprintf(text,"OP: %c",operation);else sprintf(text,"OP:");
    Lab_Line(1,text);
    if(has_b)sprintf(text,"B: %u",operand_b);else sprintf(text,"B:");
    Lab_Line(2,text);
    if(!has_answer)sprintf(text,"ANS:");
    else if(divide_error)sprintf(text,"ANS: DIV0 ERROR");
    else if(operation=='/')sprintf(text,"ANS: %.2f",answer);
    else sprintf(text,"ANS: %.0f",answer);
    Lab_Line(3,text);
}
int main(void)
{
    uint32_t now,last_activity;uint8_t key,sleeping=0u,wait_release=0u;
    Lab_Init();ClearCalculation();DrawCalculation();last_activity=Lab_Millis();
    while(1){
        now=Lab_Millis();
        if(Lab_ClearPressed()){
            if(sleeping){Lab_DisarmKeyWake();Lab_LCDSleep(0u);sleeping=0u;}
            ClearCalculation();DrawCalculation();last_activity=now;wait_release=0u;
        }
        if(sleeping){
            if(Lab_WakeRequested()){
                Lab_DisarmKeyWake();Lab_LCDSleep(0u);sleeping=0u;
                wait_release=1u;last_activity=now;
            }else{__WFI();continue;}
        }
        key=Lab_ReadKey();
        if(wait_release){
            /* 喚醒那一次只開畫面，放開後下一次才真的輸入。 */
            extern uint8_t ScanKey(void);
            if(ScanKey()==0u)wait_release=0u;
            last_activity=now;
        }else if(key){HandleKey(key);DrawCalculation();last_activity=now;}
        if((uint32_t)(now-last_activity)>=IDLE_SLEEP_MS){
            Lab_LCDSleep(1u);Lab_ArmKeyWake();sleeping=1u;
        }
    }
}
