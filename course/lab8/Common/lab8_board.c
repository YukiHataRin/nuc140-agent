#include <string.h>

#include "NUC100Series.h"
#include "SYS_init.h"
#include "LCD.h"
#include "lab8_board.h"

static volatile uint32_t milliseconds;
static uint16_t current_frequency;
static char lcd_lines[4][17];

void SysTick_Handler(void)
{
    ++milliseconds;
}

void Lab8_Init(void)
{
    SYS_Init();

    /* PB11 is active low. Leave it high as GPIO until a note starts. */
    PB11 = 1;
    GPIO_SetMode(PB, BIT11, GPIO_MODE_OUTPUT);
    init_LCD();
    clear_LCD();
    SysTick_Config(SystemCoreClock / 1000u);
}

uint32_t Lab8_Millis(void)
{
    return milliseconds;
}

void Lab8_Tone(uint16_t frequency)
{
    if (frequency == current_frequency)
        return;

    if (frequency == 0u) {
        SYS_UnlockReg();
        SYS->GPB_MFP &= ~SYS_PB_H_MFP_PB11_MFP_Msk;
        SYS_LockReg();
        PWM_DisableOutput(PWM1, PWM_CH_0_MASK);
        PWM_ForceStop(PWM1, PWM_CH_0_MASK);
    } else {
        /* Match the duty cycle in the supplied PWM_Music example. */
        PWM_ConfigOutputChannel(PWM1, PWM_CH0, frequency, 90u);
        if (current_frequency == 0u) {
            PWM_EnableOutput(PWM1, PWM_CH_0_MASK);
            PWM_Start(PWM1, PWM_CH_0_MASK);
            SYS_UnlockReg();
            SYS->ALT_MFP = (SYS->ALT_MFP & ~SYS_ALT_MFP_PB11_Msk)
                          | SYS_ALT_MFP_PB11_PWM4;
            SYS->GPB_MFP = (SYS->GPB_MFP & ~SYS_PB_H_MFP_PB11_MFP_Msk)
                          | SYS_PB_H_MFP_PB11_MFP_PWM_CH4;
            SYS_LockReg();
        }
    }

    current_frequency = frequency;
}

void Lab8_Line(uint8_t row, const char *text)
{
    char padded[17];
    uint8_t column = 0u;

    while (column < 16u && text[column] != '\0') {
        padded[column] = text[column];
        ++column;
    }
    while (column < 16u)
        padded[column++] = ' ';
    padded[16] = '\0';

    if (strcmp(lcd_lines[row], padded) != 0) {
        uint8_t i;

        for (i = 0u; i < 16u; ++i) {
            if (lcd_lines[row][i] != padded[i])
                printC(i * 8, row * 16, padded[i]);
        }
        memcpy(lcd_lines[row], padded, sizeof(padded));
    }
}
