#include <stdio.h>
#include <stdlib.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"
#include "LCD.h"
#include "Scankey.h"
#include "Seven_Segment.h"

volatile int8_t left_num = -1;
volatile int8_t right_num = -1;

void TMR0_IRQHandler(void)
{
    static uint8_t scan_idx = 0;

    TIMER0->TISR = 1;

    CloseSevenSegment();

    if (scan_idx == 0)
    {
        if (left_num >= 0)
        {
            ShowSevenSegment(3, left_num);
        }
        scan_idx = 1;
    }
    else
    {
        if (right_num >= 0)
        {
            ShowSevenSegment(0, right_num);
        }
        scan_idx = 0;
    }
}

void Init_Timer0(void)
{
    CLK->APBCLK |= (1UL << 2);
    CLK->CLKSEL1 = (CLK->CLKSEL1 & ~(7UL << 8));

    TIMER0->TCSR = 0;
    TIMER0->TCSR = (11UL << 0) | (1UL << 27) | (1UL << 29);
    TIMER0->TCMPR = 2000;

    NVIC_EnableIRQ(TMR0_IRQn);
    TIMER0->TCSR |= (1UL << 30);
}

uint8_t GetKey(void)
{
    uint8_t key = 0;

    while (key == 0)
    {
        key = ScanKey();
    }

    while (ScanKey() != 0);
    CLK_SysTickDelay(20000);

    return key;
}

int main(void)
{
    char buf[32];
    char line[17];
    uint8_t num1, num2;

    SYS_Init();
    init_LCD();
    clear_LCD();
    OpenKeyPad();
    OpenSevenSegment();

    Init_Timer0();

    while (1)
    {
        num1 = GetKey();
        left_num = num1;
        right_num = -1;

        num2 = GetKey();
        right_num = num2;

        sprintf(buf, "%d + %d = %d", num1, num2, num1 + num2);
        sprintf(line, "%-16s", buf);
        print_Line(0, line);

        sprintf(buf, "%d - %d = %d", num1, num2, num1 - num2);
        sprintf(line, "%-16s", buf);
        print_Line(1, line);

        sprintf(buf, "%d x %d = %d", num1, num2, num1 * num2);
        sprintf(line, "%-16s", buf);
        print_Line(2, line);

        if (num2 != 0)
        {
            sprintf(buf, "%d / %d = %d", num1, num2, num1 / num2);
        }
        else
        {
            sprintf(buf, "%d / 0 = ERR", num1);
        }
        sprintf(line, "%-16s", buf);
        print_Line(3, line);
    }
}
