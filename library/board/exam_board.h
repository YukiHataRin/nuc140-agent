#ifndef EXAM_BOARD_H
#define EXAM_BOARD_H
#include <stdint.h>
void ex_board_init(void);
/* Also services differential LCD writes and hardware tone completion. */
uint32_t ex_board_ms(void);
uint8_t ex_board_scan_raw(void);
uint8_t ex_board_pb15_pressed(void);
void ex_board_present(const uint8_t *frame_1024);
void ex_board_leds(uint8_t mask4);
void ex_board_7seg(uint16_t number,uint8_t show_leading_zero);
void ex_board_7seg_off(void);
void ex_board_beep(uint16_t hz,uint16_t duration_ms);
void ex_board_sound_stop(void);
/* Linux/PC simulation port extra controls; not defined on real board. */
#ifdef EXAM_SIM
void ex_board_sim_advance(uint32_t ms);
void ex_board_sim_keys(uint8_t raw,uint8_t pressed);
uint8_t ex_board_sim_seg_mask(void);
uint16_t ex_board_sim_score(void);
int ex_board_sim_export_pbm(const char *path);
#endif
#endif
