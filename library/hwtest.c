#include "exam.h"
#include "assets/star.h"
static int n2;
void app_init(void){ hwtimer_start(250); led_set(1,1); }
void app_key(int k){ if(k==KEY_1) led_toggle(0); }
void app_tick(void){ int n=hwtimer_take(); n2+=n; if(key_held_ms(KEY_5)>=1000) seg_show(9999); else seg_show(n2); }
void app_draw(void){ lcd_printf(0,"N=%d L=%d",n2,led_get(0)); draw_bitmap_scale(0,20,&img_star,2); draw_bitmap_clip(40,20,&img_star,40,20,8,4); }
