#ifndef EXAM_GAME_H
#define EXAM_GAME_H
#include <stdint.h>
typedef struct { int x,y,w,h; } ExRect;
typedef struct { int x,y,vx,vy,w,h; uint8_t alive; } ExObject;
typedef enum { EX_READY=0, EX_PLAYING=1, EX_PAUSED=2, EX_GAME_OVER=3 } ExGameState;
int ex_clamp(int value,int lo,int hi);
uint8_t ex_point_in_rect(int x,int y,ExRect b);
uint8_t ex_rect_overlap(ExRect a,ExRect b);
uint8_t ex_circle_hit(int x1,int y1,int r1,int x2,int y2,int r2);
void ex_object_step(ExObject *o);
void ex_object_bounce(ExObject *o,int minx,int miny,int maxx,int maxy);
void ex_rng_seed(uint32_t seed);
uint32_t ex_rng_next(void);
uint32_t ex_rng_range(uint32_t limit);
/* Clock wrap-safe; now and last must be uint32_t. Returns 1 once interval is reached. */
uint8_t ex_timer_due(uint32_t now,uint32_t *last,uint32_t interval);
#endif
