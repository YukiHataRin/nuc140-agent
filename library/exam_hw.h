/* Hardware port used by exam_core.c. One implementation for the board, one for the PC simulator. */
#ifndef EXAM_HW_H
#define EXAM_HW_H
#include <stdint.h>
void hw_init(void);
uint32_t hw_ms(void);              /* also services LCD transfer and tone end */
int hw_scan_key(void);             /* raw keypad value 0..9 */
/* Simulator script override. Keeps a seed set before the first input. */
void exam_replay_seed(uint32_t seed);

int hw_take_pb15(void);            /* 1 once per PB15 interrupt */
int hw_pb15_down(void);
void hw_leds_left(int bits);       /* bit0 = leftmost LED */
void hw_rgb(int r, int g, int b);
void hw_rgb_pwm(int r, int g, int b);   /* 0~255 硬體 PWM（PWM0 CH0~2）；r < 0 = 關掉 PWM、腳位還給 GPIO */
void hw_seg_dot(int pos, int on);
void hw_seg_raw(int pos, int segs);  /* segs bit0..6 = a..g, 1 = on */   /* decimal point of digit pos */
void hw_seg(int pos, int digit);   /* pos 0 = leftmost; digit < 0 = blank */
void hw_tone(int hz, int ms);
void hw_tone_stop(void);
int hw_vr(void);                   /* VR1 (ADC7, PA7) 0..4095 */
void hw_pwm(int hz);
int hw_adc(int ch);                /* ADC ch 0..7 (PA0..PA7) 0..4095 */
void hw_uart_begin(int port, int baud);
int hw_uart_rx(void);              /* -1 = empty */
void hw_uart_tx(int c);
int hw_i2c_xfer(int dev, const uint8_t *w, int wn, uint8_t *r, int rn); /* 1 = ok */
void hw_i2c_slave_begin(int addr);
int hw_i2c_slave_rx(void);         /* -1 = empty */
void hw_i2c_slave_reply(const uint8_t *d, int n);
void hw_timer3_start(uint32_t period_ms);
void hw_timer3_stop(void);
int hw_timer3_take(void);
void hw_pwm_duty(int duty);         /* PWM high-time percent for later tones (default 90) */
void hw_reset(void);               /* chip reset (simulator: reboot after this ms) */               /* PWM1 CH0 on PB11 continuous tone, hz <= 0 = off */
uint8_t *hw_frame(void);           /* 1024-byte page-major frame sent to the LCD */
const unsigned char *hw_font8x16(void);
void hw_timer2_start(uint32_t period_ms);
void hw_timer2_stop(void);
int hw_timer2_take(void);
void hw_lcd_sleep(int on);
void exam_boot(void);
void exam_poll(void);
#endif
