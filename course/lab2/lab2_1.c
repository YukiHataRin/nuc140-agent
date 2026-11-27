#include <stdio.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"
#include "Seven_Segment.h"
#include "Scankey.h"

// ??????:?????????? 789 / 456 / 123
// ????: 0  1  2  3  4  5  6  7  8  9
const uint8_t key_map[10] = {0, 7, 8, 9, 4, 5, 6, 1, 2, 3};

// ??????????????(??????? 0)
void Display_7seg_Shift(uint16_t value, uint8_t count)
{
    if (count == 0) {
        CloseSevenSegment();
        return;
    }

    // ? 0 ? (???)
    if (count >= 1) {
        CloseSevenSegment();
        ShowSevenSegment(0, value % 10);
        CLK_SysTickDelay(5000);
    }

    // ? 1 ? (???)
    if (count >= 2) {
        CloseSevenSegment();
        ShowSevenSegment(1, (value / 10) % 10);
        CLK_SysTickDelay(5000);
    }

    // ? 2 ? (???)
    if (count >= 3) {
        CloseSevenSegment();
        ShowSevenSegment(2, (value / 100) % 10);
        CLK_SysTickDelay(5000);
    }

    // ? 3 ? (???)
    if (count >= 4) {
        CloseSevenSegment();
        ShowSevenSegment(3, (value / 1000) % 10);
        CLK_SysTickDelay(5000);
    }
}

int main(void)
{
    uint16_t display_value = 0;
    uint8_t count = 0;
    uint8_t raw_key = 0;
    uint8_t key = 0;
    uint8_t last_key = 0;

    SYS_Init();
    OpenSevenSegment();
    OpenKeyPad();

    CloseSevenSegment(); // ????,?? 0

    while(1) {
        raw_key = ScanKey(); // ???????? (0~9)

        // ???????? 7 8 9 / 4 5 6 / 1 2 3
        key = (raw_key <= 9) ? key_map[raw_key] : 0;

        // ?????? (Debounce ???)
        if (key != 0 && last_key == 0) {
            // ????????,?????
            display_value = (display_value * 10 + key) % 10000;
            
            if (count < 4) {
                count++;
            }
        }
        last_key = key;

        // ??????
        Display_7seg_Shift(display_value, count);
    }
}