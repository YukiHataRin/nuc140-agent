#include <stdio.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"
#include "Seven_Segment.h"
#include "Scankey.h"

// ?????? (Index 3:??, 2:??, 1:??, 0:??)
int8_t seg_buf[4] = {-1, -1, -1, -1}; // -1 ????????(??)

// ????????
void Display_7seg_Array(void)
{
    uint8_t i;
    for (i = 0; i < 4; i++) {
        CloseSevenSegment(); // ???????
        if (seg_buf[i] != -1) {
            ShowSevenSegment(i, (uint8_t)seg_buf[i]);
            CLK_SysTickDelay(5000); // ?? 5ms
        }
    }
}

int main(void)
{
    uint8_t raw_key = 0;
    uint8_t last_key = 0;
    int8_t temp;
    uint8_t i;

    SYS_Init();
    OpenSevenSegment();
    OpenKeyPad();
    CloseSevenSegment(); // ????

    while(1) {
        raw_key = ScanKey();

        // ?????? (Debounce ???)
        if (raw_key != 0 && last_key == 0) {
            
            // ?????? (1~9) ????
            switch (raw_key) {
                // --- ?????? ---
                case 1: // ?? ???????
                    temp = seg_buf[3];
                    seg_buf[3] = seg_buf[2];
                    seg_buf[2] = seg_buf[1];
                    seg_buf[1] = seg_buf[0];
                    seg_buf[0] = temp;
                    break;

                case 2: // ?R ??/Reset?
                    seg_buf[0] = -1;
                    seg_buf[1] = -1;
                    seg_buf[2] = -1;
                    seg_buf[3] = -1;
                    CloseSevenSegment();
                    break;

                case 3: // ?? ???????
                    temp = seg_buf[0];
                    seg_buf[0] = seg_buf[1];
                    seg_buf[1] = seg_buf[2];
                    seg_buf[2] = seg_buf[3];
                    seg_buf[3] = temp;
                    break;

                // --- ?????? 4, 5, 6 ---
                case 4: // ?? 4
                case 5: // ?? 5
                case 6: // ?? 6
                    // ??????,???????
                    seg_buf[3] = seg_buf[2];
                    seg_buf[2] = seg_buf[1];
                    seg_buf[1] = seg_buf[0];
                    seg_buf[0] = raw_key; 
                    break;

                // --- ?????? 1, 2, 3 ---
                case 7: // ???? 1
                case 8: // ???? 2
                case 9: // ???? 3
                    seg_buf[3] = seg_buf[2];
                    seg_buf[2] = seg_buf[1];
                    seg_buf[1] = seg_buf[0];
                    seg_buf[0] = raw_key - 6; // 7->1, 8->2, 9->3
                    break;

                default:
                    break;
            }
        }
        last_key = raw_key;

        // ???????
        Display_7seg_Array();
    }
}