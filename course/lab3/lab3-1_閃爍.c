#include <stdio.h>
#include <stdlib.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"
#include "LCD.h"
#include "Scankey.h"
#include "Seven_Segment.h"

int8_t left_num = -1;
int8_t right_num = -1;

void Refresh_Seven_Segment(void)
{
    if (left_num >= 0)
    {
        ShowSevenSegment(3, left_num);
        CLK_SysTickDelay(2500);
        CloseSevenSegment();
    }

    if (right_num >= 0)
    {
        ShowSevenSegment(0, right_num);
        CLK_SysTickDelay(2500);
        CloseSevenSegment();
    }
}

uint8_t GetKey_With_Scan(void)
{
    uint8_t key = 0;

    while (1)
    {
        key = ScanKey();
        if (key != 0) break;
        Refresh_Seven_Segment();
    }

    while (ScanKey() != 0)
    {
        Refresh_Seven_Segment();
    }

    return key;
}

int main(void)
{
    char str[17];
    uint8_t num1, num2;

    SYS_Init();
    init_LCD();
    clear_LCD();
    OpenKeyPad();
    OpenSevenSegment();

    while (1)
    {
        num1 = GetKey_With_Scan();
        left_num = num1;
        right_num = -1;

        num2 = GetKey_With_Scan();
        right_num = num2;

        clear_LCD();

        sprintf(str, "%d + %d = %d", num1, num2, num1 + num2);
        print_Line(0, str);

        sprintf(str, "%d - %d = %d", num1, num2, num1 - num2);
        print_Line(1, str);

        sprintf(str, "%d x %d = %d", num1, num2, num1 * num2);
        print_Line(2, str);

        if (num2 != 0)
        {
            sprintf(str, "%d / %d = %d", num1, num2, num1 / num2);
        }
        else
        {
            sprintf(str, "%d / 0 = ERR", num1);
        }
        print_Line(3, str);
    }
}
