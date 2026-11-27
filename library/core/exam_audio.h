#ifndef EXAM_AUDIO_H
#define EXAM_AUDIO_H
#include <stdint.h>
typedef struct { uint16_t hz; uint16_t duration_ms; uint16_t gap_ms; } ExNote;
/* Asynchronous melody player: call ex_audio_update(now) once per main-loop tick.
 * Hardware tones themselves use TMR1 inside exam_board_nuc140.c.
 */
void ex_audio_play(const ExNote *notes,uint8_t length,uint32_t now);
void ex_audio_update(uint32_t now);
void ex_audio_stop(void);
uint8_t ex_audio_busy(void);
#endif
