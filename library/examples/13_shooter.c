/* ========================================================================
 * NUC140 SECOND PRACTICAL EXAM STARTER -- TARGET SHOOTER
 * Modify THIS file's CONFIG and game logic for the question. Other modules
 * should be left alone after they have been validated on your Keil project.
 *
 * 2/4/6/8: move aim; 5: start/pause/resume; PB15: fire.
 * LED: remaining HP; seven segment: score; LCD: framebuffer and bitmap.
 * TO USE A NEW BITMAP: convert a BMP in assets/ with tools/bitmap_converter_offline.html,
 * copy the resulting assets_generated.h into assets/, replacing the old file.
 * ======================================================================== */
#include <stdint.h>
#include "core/exam_gfx.h"
#include "core/exam_game.h"
#include "core/exam_input.h"
#include "board/exam_board.h"
#include "assets/assets_generated.h"

/* ====================== CHANGE EXAM RULES HERE ========================== */
#define GAME_SECONDS        45u
#define GAME_LIVES           3u
#define SCORE_PER_HIT       10u
#define AIM_STEP             2
#define TARGET_MOVE_MS    1500u
#define AIM_MIN_Y            9
/* ======================================================================== */

typedef struct {
    ExGameState state;
    int aim_x,aim_y,target_x,target_y;
    uint16_t score;
    uint8_t hp,seconds;
    uint32_t last_second,last_target;
    uint8_t redraw;
} Shooter;
static Shooter g;
static const ExBitmap target_img = { EXAM_BITMAP_W,EXAM_BITMAP_H,exam_bitmap };

static void put_number(int x,int y,unsigned n){
    char tmp[6];char rev[6];unsigned i=0,j=0;
    do{rev[i++]=(char)('0'+(n%10u));n/=10u;}while(n&&i<5u);
    while(i>0u)tmp[j++]=rev[--i];
    tmp[j]=0;
    ex_gfx_text(x,y,tmp,1);
}
static void target_respawn(void){
    int max_x=EX_W-(int)target_img.w-2;
    int max_y=EX_H-(int)target_img.h-2;
    if(max_x<3)max_x=3;
    if(max_y<AIM_MIN_Y)max_y=AIM_MIN_Y;
    g.target_x=2+(int)ex_rng_range((uint32_t)(max_x-1));
    g.target_y=AIM_MIN_Y+(int)ex_rng_range((uint32_t)(max_y-AIM_MIN_Y+1));
    g.redraw=1;
}
static void reset_game(uint32_t now){
    g.state=EX_PLAYING;g.aim_x=EX_W/2;g.aim_y=EX_H/2;
    g.score=0;g.hp=GAME_LIVES;g.seconds=GAME_SECONDS;
    g.last_second=now;g.last_target=now;g.redraw=1;
    ex_rng_seed(now+0x5A8C1234u);
    target_respawn();
    ex_board_7seg(g.score,0);
    ex_board_leds((uint8_t)((1u<<g.hp)-1u));
}
static void fire_once(void){
    ExRect r;
    if(g.state!=EX_PLAYING)return;
    r.x=g.target_x;r.y=g.target_y;r.w=target_img.w;r.h=target_img.h;
    if(ex_point_in_rect(g.aim_x,g.aim_y,r)){
        g.score=(uint16_t)(g.score+SCORE_PER_HIT);
        ex_board_7seg(g.score,0);
        ex_board_beep(1250u,100u);
        target_respawn();
    }else{
        if(g.hp>0u)g.hp--;
        ex_board_leds((uint8_t)((1u<<g.hp)-1u));
        ex_board_beep(330u,180u);
        if(g.hp==0u)g.state=EX_GAME_OVER;
    }
    g.redraw=1;
}
static void update_move(uint8_t key){
    int nx=g.aim_x,ny=g.aim_y;
    if(g.state!=EX_PLAYING)return;
    if(key==EX_KEY_LEFT)nx-=AIM_STEP;
    if(key==EX_KEY_RIGHT)nx+=AIM_STEP;
    if(key==EX_KEY_UP)ny-=AIM_STEP;
    if(key==EX_KEY_DOWN)ny+=AIM_STEP;
    nx=ex_clamp(nx,5,EX_W-6);ny=ex_clamp(ny,AIM_MIN_Y+5,EX_H-6);
    if(nx!=g.aim_x||ny!=g.aim_y){g.aim_x=nx;g.aim_y=ny;g.redraw=1;}
}
static void handle_button(uint8_t key,uint32_t now){
    if(key==EX_KEY_PB15){fire_once();return;}
    if(key!=EX_KEY_CENTER)return;
    if(g.state==EX_READY||g.state==EX_GAME_OVER){reset_game(now);return;}
    if(g.state==EX_PLAYING)g.state=EX_PAUSED;
    else if(g.state==EX_PAUSED)g.state=EX_PLAYING;
    g.last_second=now;g.last_target=now;g.redraw=1;
}
static void display_scene(void){
    ex_gfx_clear(0u);
    ex_gfx_text(2,1,"SCORE",1);put_number(25,1,g.score);
    ex_gfx_text(80,1,"TIME",1);put_number(104,1,g.seconds);
    ex_gfx_line(0,7,127,7,1);
    if(g.state==EX_READY){
        ex_gfx_text(15,22,"TARGET SHOOTER",1);
        ex_gfx_text(13,36,"PRESS 5 TO START",1);
    }else{
        /* Permanent scene is reconstructed first. Cursor is drawn LAST. */
        ex_gfx_bitmap(g.target_x,g.target_y,&target_img,EX_BITMAP_TRANSPARENT);
        ex_gfx_crosshair(g.aim_x,g.aim_y,1u);
        if(g.state==EX_PAUSED)ex_gfx_text(46,54,"PAUSED",1);
        if(g.state==EX_GAME_OVER)ex_gfx_text(31,54,"GAME OVER",1);
    }
    ex_board_present(ex_gfx_buffer());
    g.redraw=0u;
}
/* Safe to invoke repeatedly. Called every millisecond on real board. */
static void app_tick(uint32_t now){
    uint8_t key;
    ex_input_update(now,ex_board_scan_raw(),ex_board_pb15_pressed());
    while((key=ex_input_pop())!=0u)handle_button(key,now);
    while((key=ex_input_pop_repeat())!=0u)update_move(key);
    if(g.state==EX_PLAYING){
        if(ex_timer_due(now,&g.last_second,1000u)){
            if(g.seconds>0u)g.seconds--;
            if(g.seconds==0u){g.state=EX_GAME_OVER;ex_board_beep(260u,350u);}
            g.redraw=1u;
        }
#if TARGET_MOVE_MS > 0
        if(ex_timer_due(now,&g.last_target,TARGET_MOVE_MS))target_respawn();
#endif
    }else{
        /* Do NOT count seconds while paused or waiting. */
        g.last_second=now;g.last_target=now;
    }
    if(g.redraw)display_scene();
}
static void app_init(void){
    ex_board_init();ex_input_init();
    g.state=EX_READY;g.aim_x=64;g.aim_y=32;g.score=0;g.hp=GAME_LIVES;
    g.seconds=GAME_SECONDS;g.last_second=ex_board_ms();g.last_target=ex_board_ms();g.redraw=1;
    ex_board_leds(0u);ex_board_7seg_off();display_scene();
}
#ifndef EXAM_NO_MAIN
int main(void){
    uint32_t now,last;
    app_init();last=ex_board_ms();
    for(;;){
        now=ex_board_ms();
        if(now==last)continue;
        /* If LCD render took >1 ms, update with current elapsed time. */
        last=now;
        app_tick(now);
    }
}
#endif
