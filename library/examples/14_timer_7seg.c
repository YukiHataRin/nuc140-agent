/* One-second countdown + 1ms seven-seg ISR handled by board adapter. */
#include <stdint.h>
#include "core/exam_gfx.h"
#include "core/exam_game.h"
#include "board/exam_board.h"
static void show_count(unsigned sec){
 char digits[3];digits[0]=(char)('0'+(sec/10u)%10u);digits[1]=(char)('0'+sec%10u);digits[2]=0;
 ex_gfx_clear(0);ex_gfx_text(12,20,"TIME",1);ex_gfx_text(60,20,digits,1);ex_board_present(ex_gfx_buffer());
 ex_board_7seg((uint16_t)sec,0);
}
int main(void){uint32_t last,now;unsigned sec=30;
 ex_board_init();last=ex_board_ms();show_count(sec);ex_board_leds(15u);
 for(;;){now=ex_board_ms();if(ex_timer_due(now,&last,1000u)){
  if(sec)sec--;else sec=30;
  ex_board_leds(sec<=5?15u:0u);if(sec==0)ex_board_beep(880u,150u);
  show_count(sec);
 }}
}
