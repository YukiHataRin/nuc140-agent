#include "exam_input.h"
#include "../board/exam_board_config.h"
#define EX_DEBOUNCE_MS 15u
#define EX_REPEAT_WAIT 300u
#define EX_REPEAT_PERIOD 100u
static uint8_t candidate,stable,pb_candidate,pb_stable,raw_key_held;
static uint32_t debounce_ms = EX_DEBOUNCE_MS;
static uint32_t repeat_delay_ms = EX_REPEAT_WAIT;
static uint32_t repeat_period_ms = EX_REPEAT_PERIOD;
static uint32_t changed_at,pb_changed_at,repeated_at,pressed_at;
static uint8_t events[8],repeats[8],eh,et,rh,rt;
static void push(uint8_t *q,uint8_t *h,uint8_t *t,uint8_t k){uint8_t next=(uint8_t)((*h+1u)%8u);if(next!=*t){q[*h]=k;*h=next;}}
static uint8_t pop(uint8_t *q,uint8_t *h,uint8_t *t){uint8_t out=0;if(*t!=*h){out=q[*t];*t=(uint8_t)((*t+1u)%8u);}return out;}
static uint8_t map_key(uint8_t raw){
 if(raw==EX_RAW_UP)return EX_KEY_UP;
 if(raw==EX_RAW_DOWN)return EX_KEY_DOWN;
 if(raw==EX_RAW_LEFT)return EX_KEY_LEFT;
 if(raw==EX_RAW_RIGHT)return EX_KEY_RIGHT;
 if(raw==EX_RAW_CENTER)return EX_KEY_CENTER;
 if(raw==EX_RAW_1)return EX_KEY_1;
 if(raw==EX_RAW_3)return EX_KEY_3;
 if(raw==EX_RAW_7)return EX_KEY_7;
 if(raw==EX_RAW_9)return EX_KEY_9;
 return 0;
}
void ex_input_init(void){candidate=stable=pb_candidate=pb_stable=raw_key_held=0;changed_at=pb_changed_at=repeated_at=pressed_at=0;eh=et=rh=rt=0;ex_input_set_timing(EX_DEBOUNCE_MS,EX_REPEAT_WAIT,EX_REPEAT_PERIOD);}
void ex_input_set_timing(uint32_t debounce, uint32_t delay, uint32_t period)
{
    debounce_ms = debounce;
    repeat_delay_ms = delay;
    repeat_period_ms = period;
}
void ex_input_update(uint32_t now,uint8_t raw,uint8_t pb){
 if(raw!=candidate){candidate=raw;changed_at=now;}
 if((uint32_t)(now-changed_at)>=debounce_ms && stable!=candidate){
    stable=candidate;raw_key_held=map_key(stable);pressed_at=now;repeated_at=now;
    if(raw_key_held){push(events,&eh,&et,raw_key_held);push(repeats,&rh,&rt,raw_key_held);}
 }
 if(pb!=pb_candidate){pb_candidate=pb;pb_changed_at=now;}
 if((uint32_t)(now-pb_changed_at)>=debounce_ms && pb_stable!=pb_candidate){pb_stable=pb_candidate;if(pb_stable)push(events,&eh,&et,EX_KEY_PB15);}
 if(raw_key_held && candidate==stable && repeat_period_ms &&
    (uint32_t)(now-pressed_at)>=repeat_delay_ms &&
    (uint32_t)(now-repeated_at)>=repeat_period_ms){
   repeated_at=now;push(repeats,&rh,&rt,raw_key_held);
 }
}
uint8_t ex_input_pop(void){return pop(events,&eh,&et);}
uint8_t ex_input_pop_repeat(void){return pop(repeats,&rh,&rt);}
uint8_t ex_input_held(uint8_t key){return (uint8_t)((raw_key_held==key)||(key==EX_KEY_PB15&&pb_stable));}
uint8_t ex_input_raw_stable(void){return stable;}
