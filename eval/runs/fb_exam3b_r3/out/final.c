/* answer.c – Piano Hero – full implementation */
#include "exam.h"
#include "assets/piano_logo.h"

/* ---------- constants ---------- */
#define NUM_TRACKS      7
#define NOTE_W          16
#define NOTE_H          4
#define NOTE_X0         1
#define NOTE_Y0         8
#define NOTE_DY         1
#define NOTE_GEN_MS     800
#define NOTE_DROP_MS(n) (60u - 10u * (n))   /* n = difficulty 1..5 */
#define MAX_NOTES       30
#define HP_MAX          4
#define FEVER_COMBO     10
#define FEVER_TIME_MS   5000
/* score values – see R7.1/R7.2 */
#define SCORE_NORMAL    10   /* R7.2 */
#define SCORE_PERFECT  20   /* R7.2 */
#define FEVER_TEXT_X    98
#define FEVER_TEXT_Y    0
#define COMBO_TEXT_X    0
#define COMBO_TEXT_Y    0

/* ---------- state machine ---------- */
enum {
    ST_BOOT,          /* R1.1‑R1.5 */
    ST_PLAY,          /* R2‑R7 */
    ST_RESULT,        /* R6.1‑R6.5 */
    ST_FAIL           /* R6.2‑R6.5 */
};
static int state;

/* ---------- game data ---------- */
static int difficulty;          /* R1.3 */
static int score;               /* R2.6 */
static int combo;               /* R2.1, R7.1 */
static int max_combo;           /* R6.1‑R6.5 */
static int hp;                  /* R4.1‑R4.3, R6.1‑R6.5 */
static int fever;               /* 0/1 */
static uint32_t t_fever;        /* R5.4 */
static uint32_t t_gen;          /* R2.3 */
static uint32_t t_drop;         /* R2.5 */
static int notes_spawned;       /* R2.4 */
static int last_combo_threshold;/* R5.1 */

/* ---------- note pool ---------- */
typedef struct {
    int on;
    int x, y;
    int track;          /* 0..6 */
} Note;
static Note notes[MAX_NOTES];

/* ---------- helper functions ---------- */
static void reset_game(void) {
    /* called when starting a new game (state ST_PLAY) */
    score = 0;
    combo = 0;
    max_combo = 0;
    hp = HP_MAX;
    fever = 0;
    t_fever = 0;
    last_combo_threshold = 0;
    timer_reset(&t_gen);
    timer_reset(&t_drop);
    notes_spawned = 0;
    for (int i = 0; i < MAX_NOTES; ++i) notes[i].on = 0;
    seg_show(score);
    led_count_right(HP_MAX);
    rgb_led(0,0,0);
}

static void start_fever(void) {
    fever = 1;
    t_fever = game_ms();
    rgb_led(0,1,0);
}

static void stop_fever(void) {
    fever = 0;
    rgb_led(0,0,0);
}

static void update_fever(void) {
    if (!fever) return;
    if (game_ms() - t_fever >= FEVER_TIME_MS) stop_fever();
}

static int note_index(void) {
    for (int i = 0; i < MAX_NOTES; ++i)
        if (!notes[i].on) return i;
    return -1;
}

static void spawn_note(void) {
    int idx = note_index();
    if (idx < 0) return;
    notes[idx].on = 1;
    notes[idx].track = rand_int(0, NUM_TRACKS-1);
    notes[idx].x = NOTE_X0 + NOTE_W * notes[idx].track;
    notes[idx].y = NOTE_Y0;
    notes_spawned++;
}

static void drop_notes(void) {
    for (int i = 0; i < MAX_NOTES; ++i) {
        if (!notes[i].on) continue;
        notes[i].y += NOTE_DY;
        if (notes[i].y > 60) {
            notes[i].on = 0;
            hp--;
            combo = 0;
            last_combo_threshold = 0;
            led_count(hp);
            if (hp <= 0) state = ST_FAIL;
        }
    }
}

static void handle_hit(int track) {
    int lowest = -1;
    for (int i = 0; i < MAX_NOTES; ++i) {
        if (!notes[i].on) continue;
        if (notes[i].track != track) continue;
        if (lowest < 0 || notes[i].y > notes[lowest].y)
            lowest = i;
    }
    if (lowest < 0) return;
    int ybottom = notes[lowest].y + NOTE_H - 1;   /* y+3 */
    /* Hit zone 52~60 */
    if (ybottom < 52 || ybottom > 60) return;
    notes[lowest].on = 0;
    /* Perfect detection 55~57 */
    int add = (ybottom >= 55 && ybottom <= 57) ? SCORE_PERFECT : SCORE_NORMAL;
    if (fever) add *= 2;
    score += add;
    combo++;
    if (combo > max_combo) max_combo = combo;
    seg_show(score);
    /* Start Fever when combo reaches a multiple of 10 */
    if (combo > last_combo_threshold && combo % FEVER_COMBO == 0 && !fever) {
        start_fever();
        last_combo_threshold = combo;
    }
}

/* ---------- API implementations ---------- */

void app_init(void) {
    state = ST_BOOT;
    timer_reset(&t_gen);
    timer_reset(&t_drop);
    timer_reset(&t_fever);
    seg_clear();
    led_mask(0);
    rgb_led(0,0,0);
    srand(0);
}

void app_key(int k) {
    if (state == ST_BOOT) {
        if (k == KEY_9) {
            difficulty = vr_map(1,5);
            reset_game();
            state = ST_PLAY;
        }
        return;
    }
    if (state == ST_PLAY) {
        if (k >= KEY_1 && k <= KEY_7) {
            int freq[] = {523,587,659,698,784,880,988};
            pwm_tone(freq[k-1]);
            handle_hit(k-1);
        }
        if (k == KEY_9) {
            difficulty = vr_map(1,5);
            reset_game();
        }
        return;
    }
    /* Result / Fail → back to boot */
    if ((state == ST_RESULT || state == ST_FAIL) && k == KEY_9) {
        state = ST_BOOT;
    }
}

void app_key_up(int k, uint32_t held_ms) {
    if (k >= KEY_1 && k <= KEY_7) pwm_off();
}

void app_pb15(void) { /* unused */ }

/* flag to play melody only once when entering result state */
static int result_played = 0;

void app_tick(void) {
    if (state == ST_PLAY) {
        if (every(&t_gen, NOTE_GEN_MS)) {
            if (notes_spawned < MAX_NOTES) spawn_note();
        }
        if (every(&t_drop, NOTE_DROP_MS(difficulty))) {
            drop_notes();
        }
        update_fever();
        if (notes_spawned == MAX_NOTES) {
            int any = 0;
            for (int i = 0; i < MAX_NOTES; ++i)
                if (notes[i].on) { any = 1; break; }
            if (!any) state = ST_RESULT;
        }
    }

    /* play victory melody only once when entering result state */
    if (state == ST_RESULT && !result_played) {
        static const int win_notes[] = {523,659,784,1046};
        /* each note 150 ms, 20 ms gap */
        melody_notes(win_notes, 4, 150, 20);
        result_played = 1;
        /* ensure final score stays on seven‑segment */
        seg_show(score);
    }
    /* reset flag when leaving result state */
    if (state != ST_RESULT) result_played = 0;
}

void app_draw(void)
{
    if (state == ST_BOOT) {
        draw_bitmap(0,0,&img_piano_logo);
        print_line(2,"Piano Hero");
        char buf[8];
        sprintf(buf,"Speed:%d",vr_map(1,5));
        print_line(3,buf);
        seg_clear();
        led_mask(0);
        return;
    }
    if (state == ST_PLAY) {
        char buf[16];
        sprintf(buf,"Combo:%d",combo);
        draw_text5x7(COMBO_TEXT_X,COMBO_TEXT_Y,buf);
        draw_line(0,56,127,56,1);
        for (int i = 0; i < MAX_NOTES; ++i) {
            if (!notes[i].on) continue;
            draw_rect(notes[i].x, notes[i].y, NOTE_W, NOTE_H, 1);
        }
        if (fever) {
            draw_text5x7(FEVER_TEXT_X,FEVER_TEXT_Y,"FEVER");
        } else {
            /* clear FEVER area */
            fill_rect(FEVER_TEXT_X, FEVER_TEXT_Y, 30, 8, 0);
        }
        return;
    }
    if (state == ST_RESULT) {
        /* clear LCD */
        print_line(0,"");
        print_line(1,"");
        print_line(2,"");
        print_line(3,"");
        /* Result */
        print_line(1,"Result");
        /* Score at (0,48) */
        char buf[16];
        sprintf(buf,"Score:%d",score);
        draw_text5x7(0,48,buf);
        /* MaxCombo at (0,56) */
        sprintf(buf,"MaxCombo:%d",max_combo);
        draw_text5x7(0,56,buf);
        seg_show(score);
        led_count_right(hp);
        rgb_led(0,0,0);
        return;
    }
    if (state == ST_FAIL) {
        /* clear LCD */
        print_line(0,"");
        print_line(1,"");
        print_line(2,"");
        print_line(3,"");
        /* Failed */
        print_line(1,"Failed");
        /* Score at (0,48) */
        char buf[16];
        sprintf(buf,"Score:%d",score);
        draw_text5x7(0,48,buf);
        /* MaxCombo at (0,56) */
        sprintf(buf,"MaxCombo:%d",max_combo);
        draw_text5x7(0,56,buf);
        seg_show(score);
        led_mask(0);
        rgb_led(0,0,0);
        return;
    }
}
