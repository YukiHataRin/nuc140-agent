#include "exam_game.h"
static uint32_t rng_state=0x6D2B79F5u;
int ex_clamp(int v,int lo,int hi){if(v<lo)return lo;if(v>hi)return hi;return v;}
uint8_t ex_point_in_rect(int x,int y,ExRect b){return (uint8_t)(x>=b.x && y>=b.y && x<b.x+b.w && y<b.y+b.h);}
uint8_t ex_rect_overlap(ExRect a,ExRect b){return (uint8_t)(a.w>0&&a.h>0&&b.w>0&&b.h>0&&a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h);}
uint8_t ex_circle_hit(int x1,int y1,int r1,int x2,int y2,int r2){long dx=x1-x2,dy=y1-y2,r=r1+r2;return (uint8_t)(dx*dx+dy*dy<=r*r);}
void ex_object_step(ExObject *o){if(!o||!o->alive)return;o->x+=o->vx;o->y+=o->vy;}
void ex_object_bounce(ExObject *o,int minx,int miny,int maxx,int maxy){
 if(!o)return;
 if(o->x<minx){o->x=minx;if(o->vx<0)o->vx=-o->vx;}
 if(o->y<miny){o->y=miny;if(o->vy<0)o->vy=-o->vy;}
 if(o->x+o->w>maxx){o->x=maxx-o->w;if(o->vx>0)o->vx=-o->vx;}
 if(o->y+o->h>maxy){o->y=maxy-o->h;if(o->vy>0)o->vy=-o->vy;}
}
void ex_rng_seed(uint32_t seed){rng_state=seed?seed:0x6D2B79F5u;}
uint32_t ex_rng_next(void){uint32_t x=rng_state;x^=x<<13;x^=x>>17;x^=x<<5;rng_state=x;return x;}
uint32_t ex_rng_range(uint32_t limit){return limit?ex_rng_next()%limit:0u;}
uint8_t ex_timer_due(uint32_t now,uint32_t *last,uint32_t interval){uint32_t elapsed;if(!last||!interval)return 0u;elapsed=now-*last;if(elapsed<interval)return 0u;*last+=(elapsed/interval)*interval;return 1u;}
