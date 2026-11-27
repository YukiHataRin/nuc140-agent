#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"
#include "LCD.h"
#include "Scankey.h"
#include "Seven_Segment.h"

volatile int8_t seg_digits[4] = {-1, -1, -1, -1};
uint32_t seed_counter = 0;

void TMR0_IRQHandler(void)
{
    static uint8_t scan_idx = 0;

    TIMER0->TISR = 1;

    CloseSevenSegment();

    if (seg_digits[scan_idx] >= 0)
    {
        ShowSevenSegment(3 - scan_idx, seg_digits[scan_idx]);
    }

    scan_idx = (scan_idx + 1) % 4;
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

void Init_LED(void)
{
    GPIO_SetMode(PC, BIT12, GPIO_PMD_OUTPUT);
    GPIO_SetMode(PC, BIT13, GPIO_PMD_OUTPUT);
    GPIO_SetMode(PC, BIT14, GPIO_PMD_OUTPUT);
    GPIO_SetMode(PC, BIT15, GPIO_PMD_OUTPUT);

    PC12 = 1;
    PC13 = 1;
    PC14 = 1;
    PC15 = 1;
}

void LED_Marquee(void)
{
    PC12 = 0; CLK_SysTickDelay(100000); PC12 = 1;
    PC13 = 0; CLK_SysTickDelay(100000); PC13 = 1;
    PC14 = 0; CLK_SysTickDelay(100000); PC14 = 1;
    PC15 = 0; CLK_SysTickDelay(100000); PC15 = 1;
}

void LED_Blink(void)
{
    PC12 = 0; PC13 = 0; PC14 = 0; PC15 = 0;
    CLK_SysTickDelay(300000);
    PC12 = 1; PC13 = 1; PC14 = 1; PC15 = 1;
}

uint8_t GetKey(void)
{
    uint8_t key = 0;

    while (key == 0)
    {
        seed_counter++;
        key = ScanKey();
    }

    while (ScanKey() != 0)
    {
        seed_counter++;
    }
    CLK_SysTickDelay(20000);

    return key;
}

int main(void)
{
    char input_str[5] = "";
    char target_str[5] = "";
    char line_buf[20];
    char display_lines[4][17];
    uint8_t record_count = 0;
    uint8_t key;
    uint8_t i;

    SYS_Init();
    init_LCD();
    clear_LCD();
    OpenKeyPad();
    OpenSevenSegment();
    Init_LED();
    Init_Timer0();

    for (i = 0; i < 4; i++)
    {
        strcpy(display_lines[i], "                ");
    }

    srand(1);
    for (i = 0; i < 4; i++)
    {
        int d = (rand() % 6) + 1;
        target_str[i] = d + '0';
        seg_digits[i] = d;
    }
    target_str[4] = '\0';

    while (1)
    {
        key = GetKey();

        if (key == 7)
        {
            srand(seed_counter);
            for (i = 0; i < 4; i++)
            {
                int d = (rand() % 6) + 1;
                target_str[i] = d + '0';
                seg_digits[i] = d;
            }
            target_str[4] = '\0';
        }
        else if (key == 8)
        {
            clear_LCD();
            for (i = 0; i < 4; i++)
            {
                strcpy(display_lines[i], "                ");
                print_Line(i, display_lines[i]);
            }
            record_count = 0;
            input_str[0] = '\0';
        }
        else if (key == 9)
        {
            if (record_count < 4)
            {
                if (strlen(input_str) == 0)
                {
                    sprintf(line_buf, "%-10s%s", "", "NULL");
                    sprintf(display_lines[record_count], "%-16s", line_buf);
                    print_Line(record_count, display_lines[record_count]);
                    record_count++;
                }
                else
                {
                    if (strcmp(input_str, target_str) == 0)
                    {
                        sprintf(line_buf, "%-10s%s", input_str, "PASS");
                        sprintf(display_lines[record_count], "%-16s", line_buf);
                        print_Line(record_count, display_lines[record_count]);
                        record_count++;
                        LED_Marquee();
                    }
                    else
                    {
                        sprintf(line_buf, "%-10s%s", input_str, "ERROR");
                        sprintf(display_lines[record_count], "%-16s", line_buf);
                        print_Line(record_count, display_lines[record_count]);
                        record_count++;
                        LED_Blink();
                    }
                    input_str[0] = '\0';
                }
            }
        }
        else if (key >= 1 && key <= 6)
        {
            if (record_count < 4 && strlen(input_str) < 4)
            {
                uint8_t len = strlen(input_str);
                input_str[len] = key + '0';
                input_str[len + 1] = '\0';

                sprintf(line_buf, "%-16s", input_str);
                print_Line(record_count, line_buf);
            }
        }
    }
}
