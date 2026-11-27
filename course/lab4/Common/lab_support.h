#ifndef LAB_SUPPORT_H
#define LAB_SUPPORT_H
#include <stdint.h>
#define SEG_BLANK 255u
void Lab_Init(uint8_t use_lcd, uint8_t use_seven);
uint32_t Lab_Millis(void);
uint8_t Lab_KeyOnce(uint32_t now);
void Lab_KeyLock(void);
void Lab_Service(uint32_t now);
void Tone_Play(uint16_t frequency, uint32_t duration_ms);
void Tone_Stop(void);
void Seg_Set(uint8_t left_index, uint8_t digit);
void Seg_Clear(void);
void FB_Clear(void);
void FB_Pixel(int16_t x, int16_t y, uint8_t black);
void FB_Rect(int16_t x, int16_t y, int16_t width, int16_t height, uint8_t filled, uint8_t black);
void FB_Text(int16_t x, int16_t y, const char *text);
void FB_Bitmap(int16_t x, int16_t y, uint8_t width, uint8_t height, const uint8_t *bitmap);
#endif
