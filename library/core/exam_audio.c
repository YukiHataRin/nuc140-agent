#include "exam_audio.h"
#include "../board/exam_board.h"
static const ExNote *s_notes;
static uint8_t s_len,s_index,s_stage;
static uint32_t s_stage_start;
void ex_audio_stop(void){s_notes=0;s_len=s_index=s_stage=0;ex_board_sound_stop();}
void ex_audio_play(const ExNote *notes,uint8_t length,uint32_t now){
 ex_audio_stop();
 if(!notes||!length)return;
 s_notes=notes;s_len=length;s_index=0;s_stage=1;s_stage_start=now;
 if(notes[0].hz && notes[0].duration_ms)ex_board_beep(notes[0].hz,notes[0].duration_ms);
}
void ex_audio_update(uint32_t now){
 const ExNote *n;
 if(!s_notes)return;
 n=&s_notes[s_index];
 if(s_stage==1u){
  if((uint32_t)(now-s_stage_start)<n->duration_ms)return;
  ex_board_sound_stop();s_stage=2;s_stage_start=now;
 }
 if(s_stage==2u && (uint32_t)(now-s_stage_start)>=n->gap_ms){
  s_index++;
  if(s_index>=s_len){s_notes=0;s_stage=0;return;}
  n=&s_notes[s_index];s_stage=1;s_stage_start=now;
  if(n->hz && n->duration_ms)ex_board_beep(n->hz,n->duration_ms);
 }
}
uint8_t ex_audio_busy(void){return s_notes?1u:0u;}
