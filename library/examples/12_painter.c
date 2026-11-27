/* PAINT + ERASER reference scenario. Copy THIS FILE to project/main.c,
 * replacing Shooter main.c. Do not compile two different main() functions.
 * 2/4/6/8 move cursor, PB15 toggle PEN/ERASE, 5 clear all ink.
 */
#include <stdint.h>
#include "core/exam_gfx.h"
#include "core/exam_input.h"
#include "core/exam_game.h"
#include "board/exam_board.h"
#define TOOL_W 5
#define TOOL_H 5
static int px=30,py=20;
static uint8_t erase_mode=0u,redraw=1u;
/* 5x5 bitmaps: each column is one byte; bit0 is top. */
static const uint8_t pen_bmp[5]={0x01u,0x03u,0x07u,0x0Fu,0x1Fu};
static const uint8_t eraser_bmp[5]={0x1Fu,0x1Fu,0x1Fu,0x1Fu,0x1Fu};
static const ExBitmap pen_img={5u,5u,pen_bmp};
static const ExBitmap eraser_img={5u,5u,eraser_bmp};
static void stamp(int x,int y){
 if(erase_mode)ex_gfx_ink_erase_rect(x,y+4,TOOL_W,1);
 else ex_gfx_ink_pixel(x+4,y+4,1u);
}
static void move_tool(uint8_t key){
 int ox=px,oy=py,nx=px,ny=py,dx,dy,n,i;
 if(key==EX_KEY_LEFT)nx-=3;
 if(key==EX_KEY_RIGHT)nx+=3;
 if(key==EX_KEY_UP)ny-=3;
 if(key==EX_KEY_DOWN)ny+=3;
 nx=ex_clamp(nx,0,EX_W-TOOL_W);
 ny=ex_clamp(ny,8,EX_H-TOOL_H);
 dx=nx-ox;dy=ny-oy;
 n=dx<0?-dx:dx;if((dy<0?-dy:dy)>n)n=dy<0?-dy:dy;
 if(!n)return;
 /* Fill the path; if moved by 3px at once, don't leave broken lines. */
 for(i=1;i<=n;i++)stamp(ox+dx*i/n,oy+dy*i/n);
 px=nx;py=ny;redraw=1u;
}
static void render_paint(void){
 ex_gfx_clear(0);
 ex_gfx_ink_composite();
 ex_gfx_fillrect(0,0,128,8,0);
 ex_gfx_text(2,1,erase_mode?"ERASER":"PEN",1);
 ex_gfx_text(48,1,"PB SWITCH",1);
 ex_gfx_line(0,8,127,8,1);
 ex_gfx_bitmap(px,py,erase_mode?&eraser_img:&pen_img,EX_BITMAP_XOR);
 ex_board_present(ex_gfx_buffer());
 redraw=0;
}
int main(void){
 uint32_t last,now;uint8_t key;
 ex_board_init();ex_input_init();ex_gfx_ink_clear();stamp(px,py);
 render_paint();last=ex_board_ms();
 for(;;){
   now=ex_board_ms();if(now==last)continue;last=now;
   ex_input_update(now,ex_board_scan_raw(),ex_board_pb15_pressed());
   while((key=ex_input_pop())!=0u){
       if(key==EX_KEY_PB15){erase_mode=(uint8_t)!erase_mode;redraw=1u;}
       if(key==EX_KEY_CENTER){ex_gfx_ink_clear();redraw=1u;}
   }
   while((key=ex_input_pop_repeat())!=0u)move_tool(key);
   if(redraw)render_paint();
 }
}
