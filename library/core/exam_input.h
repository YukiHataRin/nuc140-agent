#ifndef EXAM_INPUT_H
#define EXAM_INPUT_H
#include <stdint.h>
/* These are debounced actions. Raw keypad values are set in board config. */
enum { EX_KEY_NONE=0, EX_KEY_UP=1, EX_KEY_DOWN=2, EX_KEY_LEFT=3,
       EX_KEY_RIGHT=4, EX_KEY_CENTER=5, EX_KEY_PB15=6,
       EX_KEY_1=11, EX_KEY_3=13, EX_KEY_7=17, EX_KEY_9=19 };
/* Aliases use the printed keypad labels, not the numeric action values. */
enum { EX_KEY_2 = EX_KEY_UP, EX_KEY_4 = EX_KEY_LEFT, EX_KEY_5 = EX_KEY_CENTER,
       EX_KEY_6 = EX_KEY_RIGHT, EX_KEY_8 = EX_KEY_DOWN };
void ex_input_init(void);
void ex_input_set_timing(uint32_t debounce_ms, uint32_t repeat_delay_ms, uint32_t repeat_period_ms);
void ex_input_update(uint32_t now,uint8_t raw_key,uint8_t pb15_down);
uint8_t ex_input_pop(void); /* single-press event; 0 = empty */
uint8_t ex_input_pop_repeat(void); /* first press, then configured repeats */
uint8_t ex_input_held(uint8_t semantic_key);
uint8_t ex_input_raw_stable(void);
#endif
