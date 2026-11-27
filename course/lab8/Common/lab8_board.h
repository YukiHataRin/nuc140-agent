#ifndef LAB8_BOARD_H
#define LAB8_BOARD_H

#include <stdint.h>

void Lab8_Init(void);
uint32_t Lab8_Millis(void);
void Lab8_Tone(uint16_t frequency);
void Lab8_Line(uint8_t row, const char *text);

#endif
