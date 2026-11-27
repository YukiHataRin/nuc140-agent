#ifndef LAB7_SUPPORT_H
#define LAB7_SUPPORT_H
#include <stdint.h>
void Lab_Init(void);
uint32_t Lab_Millis(void);
uint8_t Lab_ReadKey(void);
uint8_t Lab_ClearPressed(void);
void Lab_Line(uint8_t row, const char *text);
void Lab_LCDSleep(uint8_t asleep);
void Lab_SegNumber(uint16_t value);
void Lab_SegBlank(void);
void Lab_SegDots(uint8_t left_dot_mask);
void Lab_FeedDog(void);
void Lab_EnableWatchdog(void);
void Lab_ArmKeyWake(void);
uint8_t Lab_WakeRequested(void);
void Lab_DisarmKeyWake(void);
#endif
