/* answer.c – Piano Hero – NUC140 – Keil ARM Compiler 5 (C99) */
#include "exam.h"
#include "assets/piano_logo.h"

/* ------------------------------------------------------------------ */
/*  constants & globals                                               */
/* ------------------------------------------------------------------ */
#define NOTE_W 16
#define NOTE_H 4
#define MAX_NOTES 30
#define NUM_TRACKS 7
#define LINE_Y 56
#define FEVER_DURATION_MS 5000

/* key to frequency mapping */
static const int freq[8] = {0, 523, 587, 659, 698, 784, 880, 988};

/* game state machine */
enum { ST_BOOT, ST_PLAY, ST_RESULT, ST_FAIL };
static int state;

/* game variables */
static int difficulty;          /* 1~5 */
static int score;
static int combo;
static int max_combo;
static int hp;                  /* 0~4 */
static int fever_active;
static uint32_t t_fever;        /* fever start time (game_ms) */

/* note pool */
typedef struct {
    int on;
    int x, y;          /* top‑left */
} Note;
static Note notes[MAX_NOTES];
static int note_cnt;

/* timers */
static uint32_t t_spawn;        /* 800 ms */
static uint32_t t_drop;         /* 60‑10×difficulty ms */

/* ------------------------------------------------------------------ */
/*  helper functions                                                 */
/* ------------------------------------------------------------------ */
static void reset_game(void)
{
    difficulty = vr_map(1, 5);   /* current difficulty */
    score = 0;
    combo = 0;
    max_combo = 0;
    hp = 4;
    fever_active = 0;
    t_fever = 0;
    note_cnt = 0;
    for (int i = 0; i < MAX_NOTES; ++i) notes[i].on = 0;
    timer_reset(&t_spawn);
    timer_reset(&t_drop);
}

static void start_fever(void)
{
    fever_active = 1;
    t_fever = game_ms();
    rgb_led(0, 1, 0);          /* green */
}

static void stop_fever(void)
{
    fever_active = 0;
    rgb_led(0, 0, 0);
}

/* ------------------------------------------------------------------ */
/*  app_init – called once at power‑on                               */
/* ------------------------------------------------------------------ */
void app_init(void)
{
    state = ST_BOOT;
    timer_reset(&t_spawn);
    timer_reset(&t_drop);
    led_count(0);
    seg_clear();
    /* no drawing here – handled in app_draw */
}

/* ------------------------------------------------------------------ */
/*  app_key – key press (debounced)                                 */
/* ------------------------------------------------------------------ */
void app_key(int k)
{
    if (state == ST_BOOT) {
        if (k == 9) {                /* start game */
            srand((unsigned)now_ms());
            reset_game();
            state = ST_PLAY;
            /* initialise timers with current difficulty */
            timer_reset(&t_spawn);
            timer_reset(&t_drop);
        }
        return;
    }

    if (state != ST_PLAY) {
        /* return to boot from result/fail */
        if ((state == ST_RESULT || state == ST_FAIL) && k == 9) {
            state = ST_BOOT;
            reset_game();                /* ensure all vars cleared */
            timer_reset(&t_spawn);
            timer_reset(&t_drop);
            led_count(0);
            seg_clear();
        }
        return;
    }

    /* key 1‑7 – play note */
    if (k >= 1 && k <= 7) {
        pwm_tone(freq[k]);

        /* find lowest note on this track */
        int track = k - 1;
        int best = -1, best_y = -1;
        for (int i = 0; i < MAX_NOTES; ++i) {
            if (!notes[i].on) continue;
            if (notes[i].x != 1 + 18 * track) continue;
            if (notes[i].y > best_y) {
                best_y = notes[i].y;
                best = i;
            }
        }

        if (best >= 0) {
            int bottom = notes[best].y + NOTE_H - 1;
            if (bottom >= 52 && bottom <= 60) {          /* hit */
                notes[best].on = 0;
                int base = (bottom >= 55 && bottom <= 57) ? 20 : 10; /* R7.1/2 */
                int add = fever_active ? base * 2 : base;             /* R7.2 */
                score += add;
                combo++;
                if (combo > max_combo) max_combo = combo;
                if (combo % 10 == 0 && combo <= 30) start_fever();
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/*  app_key_up – key release (used for PWM stop)                     */
/* ------------------------------------------------------------------ */
void app_key_up(int k, uint32_t held_ms)
{
    if (k >= 1 && k <= 7) pwm_off();
}

/* ------------------------------------------------------------------ */
/*  app_tick – called every 1 ms                                      */
/* ------------------------------------------------------------------ */
static int result_played = 0;   /* R6.3 */

void app_tick(void)
{
    if (state != ST_PLAY) {
        if (state == ST_RESULT || state == ST_FAIL) {
            /* play victory melody once */
            if (!result_played) {
                static const int song[] = {523, 659, 784, 1046};
                if (state == ST_RESULT)
                    melody_notes(song, 4, 150, 20);
                result_played = 1;
            }
        }
        return;
    }

    /* spawn notes every 800 ms */
    if (every(&t_spawn, 800)) {
        if (note_cnt < MAX_NOTES) {
            int idx = note_cnt++;
            notes[idx].on = 1;
            notes[idx].x = 1 + 18 * (rand_int(0, NUM_TRACKS - 1));
            notes[idx].y = 8;
        }
    }

    /* drop notes */
    if (every(&t_drop, 60 - 10 * difficulty)) {
        for (int i = 0; i < MAX_NOTES; ++i) {
            if (!notes[i].on) continue;
            notes[i].y += 1;
            if (notes[i].y > 60) {          /* missed */
                notes[i].on = 0;
                hp--;
                combo = 0;
                led_count(hp);
                if (hp <= 0) {
                    state = ST_FAIL;
                    stop_fever();
                }
            }
        }
    }

    /* fever timeout */
    if (fever_active && game_ms() - t_fever >= FEVER_DURATION_MS) {
        stop_fever();
    }

    /* check if all notes finished */
    int any = 0;
    for (int i = 0; i < MAX_NOTES; ++i) if (notes[i].on) { any = 1; break; }
    if (!any && note_cnt >= MAX_NOTES) {
        state = ST_RESULT;
        stop_fever();
    }

    /* update displays */
    seg_show(score);   /* R2.5 */
    led_count(hp);     /* R2.6 */
}

/* ------------------------------------------------------------------ */
/*  app_draw – called every 20 ms                                     */
/* ------------------------------------------------------------------ */
void app_draw(void)
{
    /* clear dynamic area (except logo) */
    fill_rect(0, 24, 128, 40, 0);

    if (state == ST_BOOT) {
        /* logo */
        draw_bitmap(0, 0, &img_piano_logo);
        /* text */
        print_line(2, "Piano Hero");
        char buf[8];
        sprintf(buf, "Speed:%d", vr_map(1, 5));
        print_line(3, buf);
        seg_clear();
        led_count(0);
        return;
    }

    if (state == ST_PLAY) {
        /* combo */
        char buf[16];
        sprintf(buf, "Combo:%d", combo);
        draw_text_small(0, 0, buf);

        /* judgement line */
        draw_line(0, LINE_Y, LCD_W - 1, LINE_Y, 1);

        /* notes */
        for (int i = 0; i < MAX_NOTES; ++i) {
            if (!notes[i].on) continue;
            fill_rect(notes[i].x, notes[i].y, NOTE_W, NOTE_H, 1);
        }

        /* fever text */
        if (fever_active) draw_text_small(98, 0, "FEVER");
        else fill_rect(98, 0, LCD_W - 98, 8, 0);   /* erase */
        return;
    }

    if (state == ST_RESULT || state == ST_FAIL) {
        /* clear screen */
        fill_rect(0, 0, 128, 64, 0);

        /* result title */
        if (state == ST_RESULT) print_line(1, "Result");
        else print_line(1, "Failed");

        /* score & max combo (small 5x7) */
        char buf[24];
        sprintf(buf, "Score:%d", score);
        draw_text_small(0, 48, buf);
        sprintf(buf, "MaxCombo:%d", max_combo);
        draw_text_small(0, 56, buf);

        /* keep score on seven‑segment, LED shows HP */
        seg_show(score);
        led_count(hp);
        rgb_led(0, 0, 0);

        return;
    }
}
