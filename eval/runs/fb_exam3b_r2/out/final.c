/* answer.c – Piano Hero – full implementation */
#include "exam.h"
#include "assets/piano_logo.h"

/* ---------- constants ---------- */
#define MAX_NOTES      30
#define NOTE_W         16
#define NOTE_H         4
#define NOTE_X0        1
#define NOTE_Y0        8
#define NOTE_DROP_BASE 60          /* 60 - 10 * difficulty */
#define NOTE_DROP_MIN  10          /* min 10 ms at difficulty 5 */
#define NOTE_GEN_MS    800
#define HP_MAX         4
#define COMBO_MAX      30
#define FEVER_TIME_MS  5000
#define FEVER_COMBO    10
#define SCORE_PER      10
#define SCORE_PERFECT  20
#define SCORE_FEVER    20
#define SCORE_FEVER_PERFECT 40
#define RESULT_MUSIC_FREQS 523, 659, 784, 1046
#define RESULT_MUSIC_DUR 150
#define RESULT_MUSIC_GAP 20

/* ---------- state machine ---------- */
enum {
    ST_BOOT,
    ST_PLAY,
    ST_FEVER,
    ST_RESULT,
    ST_FAILED
};
static int state;

/* ---------- game variables ---------- */
static int difficulty;          /* 1..5 */
static int score;
static int combo;
static int max_combo;
static int hp;
static int current_key;         /* key currently held (1..7) or 0 */
static int notes_generated;     /* how many notes have been spawned */

/* ---------- note object ---------- */
typedef struct {
    int on;
    int x, y;
} Note;
static Note notes[MAX_NOTES];

/* ---------- timers ---------- */
static uint32_t t_gen;          /* note generation */
static uint32_t t_drop;         /* note dropping */
static uint32_t t_fever;        /* fever timer */

/* ---------- helper prototypes ---------- */
static void reset_game(void);
static void start_fever(void);   /* R5.1 R5.2 R5.3 R5.4 */
static void stop_fever(void);    /* R5.3 */
static void play_result_music(void);
static void draw_notes(void);
static void draw_line_custom(void);
static void draw_combo(void);
static void draw_fever(void);    /* R5.4 */
static void draw_result(void);
static void draw_failed(void);

/* ---------- init ---------- */
void app_init(void)
{
    state = ST_BOOT;
    reset_game();
    timer_reset(&t_gen);
    timer_reset(&t_drop);
    timer_reset(&t_fever);
    seg_clear();
    led_mask(0);
    rgb_led(0,0,0);
}

/* ---------- key down ---------- */
void app_key(int k)
{
    /* ---------- R1.6 ---------- */
    if (state == ST_BOOT) {
        if (k == 9) {
            difficulty = vr_map(1,5);
            srand((unsigned)now_ms());
            reset_game();
            state = ST_PLAY;
            timer_reset(&t_gen);
            timer_reset(&t_drop);
            timer_reset(&t_fever);
            seg_show(score);
            led_count(HP_MAX);
            rgb_led(0,0,0);
        }
        return;
    }

    /* ---------- R3.1 ---------- */
    if (state == ST_PLAY || state == ST_FEVER) {
        if (k >= 1 && k <= 7) {
            static const int freq[8] = {0,523,587,659,698,784,880,988};
            pwm_tone(freq[k]);
            current_key = k;
            /* ---------- R3.2 ---------- */
            int lane = k-1;
            int lane_x0 = NOTE_X0 + 18*lane;
            int lane_x1 = lane_x0 + NOTE_W - 1;
            int max_y = -1, idx = -1;
            for (int i=0;i<MAX_NOTES;i++) {
                if (!notes[i].on) continue;
                if (notes[i].x >= lane_x0 && notes[i].x <= lane_x1) {
                    if (notes[i].y > max_y) {
                        max_y = notes[i].y;
                        idx = i;
                    }
                }
            }
            if (idx >= 0) {
                int bottom = notes[idx].y + NOTE_H - 1;
                if (bottom >= 52 && bottom <= 60) {
                    /* hit */
                    notes[idx].on = 0;
                    /* ---------- R7.1 ---------- */
                    int base_score = (bottom >= 55 && bottom <= 57) ? SCORE_PERFECT : SCORE_PER;
                    int will_enter_fever = (combo+1)%FEVER_COMBO==0 && state == ST_PLAY;
                    if (state == ST_FEVER || will_enter_fever) {
                        base_score *= 2; /* double for fever */
                    }
                    score += base_score;
                    combo++;
                    if (combo > max_combo) max_combo = combo;
                    if (will_enter_fever) {
                        start_fever();
                    }
                }
            }
        }
        if (k == 9) {
            state = ST_RESULT;
            stop_fever();
            play_result_music();
        }
    }

    if (state == ST_RESULT || state == ST_FAILED) {
        if (k == 9) {
            state = ST_BOOT;
            seg_clear();
            led_mask(0);
            rgb_led(0,0,0);
        }
    }
}

/* ---------- key up ---------- */
void app_key_up(int k, uint32_t held_ms)
{
    if (k >= 1 && k <= 7 && current_key == k) {
        pwm_off();
        current_key = 0;
    }
}

/* ---------- timer tick ---------- */
void app_tick(void)
{
    /* ---------- R2.1 R2.2 R2.3 R2.4 ---------- */
    if (state == ST_PLAY || state == ST_FEVER) {
        if (every(&t_gen, NOTE_GEN_MS)) {
            for (int i=0;i<MAX_NOTES;i++) {
                if (!notes[i].on) {
                    notes[i].on = 1;
                    notes[i].x = NOTE_X0 + 18 * (rand_int(0,6));
                    notes[i].y = NOTE_Y0;
                    notes_generated++;
                    break;
                }
            }
        }
        int drop_ms = NOTE_DROP_BASE - 10 * difficulty;
        if (drop_ms < NOTE_DROP_MIN) drop_ms = NOTE_DROP_MIN;
        if (every(&t_drop, drop_ms)) {
            for (int i=0;i<MAX_NOTES;i++) {
                if (!notes[i].on) continue;
                notes[i].y += 1;
                /* ---------- R4.1 ---------- */
                if (notes[i].y > 60) {
                    notes[i].on = 0;
                    hp--;
                    combo = 0;
                    /* ---------- R4.3 ---------- */
                    led_count(hp);
                    if (hp <= 0) {
                        state = ST_FAILED;
                        stop_fever();
                    }
                }
            }
        }
    }

    /* ---------- R2.5 R2.6 ---------- */
    if (state == ST_PLAY || state == ST_FEVER) {
        seg_show(score);
        led_count(hp);
    }

    /* ---------- end of game ---------- */
    if (state == ST_PLAY || state == ST_FEVER) {
        int any_on = 0;
        for (int i=0;i<MAX_NOTES;i++) if (notes[i].on) { any_on = 1; break; }
        if (!any_on && notes_generated >= MAX_NOTES) {
            state = ST_RESULT;
            stop_fever();
            play_result_music();
        }
    }

    /* ---------- R5.2 ---------- */
    if (state == ST_FEVER && every(&t_fever, FEVER_TIME_MS)) {
        stop_fever();
    }
}

/* ---------- drawing ---------- */
void app_draw(void)
{
    if (state == ST_BOOT) {
        draw_bitmap(0,0,&img_piano_logo);
        print_line(2,"Piano Hero");
        char buf[16];
        sprintf(buf,"Speed:%d",vr_map(1,5));
        print_line(3,buf);
        seg_clear();
        led_mask(0);
        rgb_led(0,0,0);
        return;
    }

    if (state == ST_PLAY || state == ST_FEVER) {
        draw_notes();
        draw_line_custom();
        draw_combo();
        if (state == ST_FEVER) draw_fever();
        seg_show(score);
        led_count(hp);
        return;
    }

    if (state == ST_RESULT) {
        draw_result();
        seg_show(score);
        led_count(hp);
        rgb_led(0,0,0);
        return;
    }

    if (state == ST_FAILED) {
        draw_failed();
        seg_show(score);
        led_count(hp);
        rgb_led(0,0,0);
        return;
    }
}

/* ---------- helper implementations ---------- */
static void reset_game(void)
{
    score = 0;
    combo = 0;
    max_combo = 0;
    hp = HP_MAX;
    current_key = 0;
    notes_generated = 0;
    for (int i=0;i<MAX_NOTES;i++) notes[i].on = 0;
}

static void start_fever(void)   /* R5.1 R5.2 R5.3 R5.4 */
{
    state = ST_FEVER;
    timer_reset(&t_fever);
    rgb_led(0,1,0);
}

static void stop_fever(void)    /* R5.3 */
{
    if (state == ST_FEVER) {
        state = ST_PLAY;
        rgb_led(0,0,0);
    }
}

static void play_result_music(void)
{
    static const int notes_arr[] = { RESULT_MUSIC_FREQS };
    melody_play(notes_arr, 4, RESULT_MUSIC_GAP);
}

static void draw_notes(void)
{
    for (int i=0;i<MAX_NOTES;i++) {
        if (!notes[i].on) continue;
        fill_rect(notes[i].x, notes[i].y, NOTE_W, NOTE_H, 1);
    }
}

static void draw_line_custom(void)
{
    draw_line(0,56,127,56,1);
}

static void draw_combo(void)
{
    char buf[16];
    sprintf(buf,"Combo:%d",combo);
    draw_text_small(0,0,buf);
}

static void draw_fever(void)    /* R5.4 */
{
    draw_text_small(98,0,"FEVER");
}

static void draw_result(void)
{
    ink_clear();
    print_line(0,"");
    print_line(1,"Result");
    print_line(2,"");
    print_line(3,"");
    char buf[16];
    sprintf(buf,"Score:%d",score);
    draw_text_small(0,48,buf);
    sprintf(buf,"MaxCombo:%d",max_combo);
    draw_text_small(0,56,buf);
}

static void draw_failed(void)
{
    ink_clear();
    print_line(0,"");
    print_line(1,"Failed");
    print_line(2,"");
    print_line(3,"");
    char buf[16];
    sprintf(buf,"Score:%d",score);
    draw_text_small(0,48,buf);
    sprintf(buf,"MaxCombo:%d",max_combo);
    draw_text_small(0,56,buf);
}
