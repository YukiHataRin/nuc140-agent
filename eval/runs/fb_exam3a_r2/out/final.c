/* answer.c – Brick Breaker – NUC140 on‑machine test
 *  修正勝利畫面音樂播放問題
 *  追加 R7.1 / R7.2：球速隨破磚數變化
 */
#include "exam.h"
#include "assets/brick_logo.h"          /* img_brick_logo 128×24 */

enum { ST_INIT, ST_PLAY, ST_PAUSE, ST_CLEAR, ST_OVER };
static int state;

/* bricks[r][c] – 1 = present, 0 = destroyed */
static int bricks[3][8];
static int paddle_x;                  /* left edge of paddle (VR1) */
static const int paddle_y = 60;       /* fixed y */

/* ball */
static int ball_x, ball_y;            /* top‑left */
static int ball_dx, ball_dy;          /* direction, 1 or –1 */
static int ball_state;                /* 0 = waiting, 1 = moving */

/* score, life, hit counter */
static int score, life, hit_cnt;

/* timers */
static uint32_t t_ball;                /* ball move period */
static uint32_t t_sound;               /* sound duration */
static uint32_t t_sound_start;         /* when sound started */

/* clear‑state flag for one‑time melody */
static int clear_played;

/* ------------------------------------------------------------------ */
/*  initialise game objects                                         */
static void reset_game(void)
{
    int r, c;
    for (r = 0; r < 3; ++r)
        for (c = 0; c < 8; ++c)
            bricks[r][c] = 1;          /* all bricks present */

    paddle_x = vr_map(0, 112);          /* VR1 → 0..112 */
    ball_x   = paddle_x + 7;            /* ball above paddle */
    ball_y   = 58;
    ball_dx  = 1;
    ball_dy  = -1;
    ball_state = 0;                     /* waiting for fire */

    score = 0;
    life  = 3;
    hit_cnt = 0;

    seg_show(0);                        /* score 0, right‑aligned */
    led_count(3);                       /* LED 1110 (left 3) */
    t_sound = 0;
    timer_reset(&t_ball);
    clear_played = 0;                    /* reset clear flag */
}

/* ------------------------------------------------------------------ */
/*  app_init – called once at power‑on                               */
void app_init(void)
{
    state = ST_INIT;
    seg_clear();
    led_mask(0);
    timer_reset(&t_ball);
    t_sound = 0;
}

/* ------------------------------------------------------------------ */
/*  app_key – keypad press (1~9)                                     */
void app_key(int k)
{
    /* from init or after clear/over: start game */
    if (state == ST_INIT) {
        if (k >= KEY_1 && k <= KEY_9) {
            reset_game();
            state = ST_PLAY;
        }
        return;
    }

    /* after clear or over: return to init screen */
    if (state == ST_CLEAR || state == ST_OVER) {
        if (k >= KEY_1 && k <= KEY_9) {
            state = ST_INIT;          /* go back to opening screen */
        }
        return;
    }

    if (state == ST_PLAY) {
        if (k == KEY_5 && ball_state == 0) {   /* fire ball */
            ball_state = 1;
            ball_dx = 1;
            ball_dy = -1;
            timer_reset(&t_ball);
        }
    }
}

/* ------------------------------------------------------------------ */
/*  app_pb15 – external interrupt (pause)                            */
void app_pb15(void)
{
    if (state == ST_PLAY) {
        game_pause(1);
        pwm_off();                /* stop any sound */
        state = ST_PAUSE;
    } else if (state == ST_PAUSE) {
        game_pause(0);
        state = ST_PLAY;
    }
}

/* ------------------------------------------------------------------ */
/*  sound helper – stop after duration                               */
static void check_sound(void)
{
    if (t_sound) {
        uint32_t elapsed = game_ms() - t_sound_start;
        if ((t_sound == 80 && elapsed >= 80) ||
            (t_sound == 300 && elapsed >= 300)) {
            pwm_off();
            t_sound = 0;
        }
    }
}

/* ------------------------------------------------------------------ */
/*  app_tick – called every 1 ms                                       */
void app_tick(void)
{
    /* ------------------------------------------------------------------ */
    /*  clear state – play melody once when entering clear state          */
    if (state == ST_CLEAR) {
        if (!clear_played) {
            static const int notes[] = {1319,1245,1319,1245,1319,988,1175,1047,880};
            melody_play(notes, 9, 20);   /* 9 notes, 200 ms each, 20 ms gap */
            clear_played = 1;
        }
        return;
    }

    /* ------------------------------------------------------------------ */
    /*  game over state – nothing to do except waiting for key press      */
    if (state == ST_OVER) {
        return;
    }

    /* ------------------------------------------------------------------ */
    /*  normal play logic                                                */
    if (state != ST_PLAY) return;   /* safety */

    /* ball movement period depends on hit count */
    uint32_t period = (hit_cnt < 8) ? 25 :          /* R7.1 8 bricks → 20 ms/px */
                      (hit_cnt < 16) ? 20 :         /* R7.2 16 bricks → 15 ms/px */
                      15;                          /* after 16 bricks */
    if (!every(&t_ball, period))
        return;                     /* wait until next step */

    /* read VR1 for paddle position */
    paddle_x = vr_map(0, 112);

    /* next position */
    int nx = ball_x + ball_dx;
    int ny = ball_y + ball_dy;

    /* wall collision */
    if (nx < 0 || nx > 126) ball_dx = -ball_dx;
    if (ny < 0)             ball_dy = -ball_dy;

    /* paddle collision – only when moving down */
    if (ball_dy == 1 && ball_y + 1 == 60 &&
        nx + 1 >= paddle_x && nx <= paddle_x + 15) {
        ball_dy = -1;
        if (nx + 1 <= paddle_x + 7) ball_dx = -1;
        else                         ball_dx = 1;
        /* paddle sound 523 Hz, 80 ms */
        pwm_tone(523);
        t_sound = 80;
        t_sound_start = game_ms();
    }

    /* brick collision – first brick that overlaps */
    int hit_r = -1, hit_c = -1;
    for (int r = 0; r < 3 && hit_r < 0; ++r)
        for (int c = 0; c < 8 && hit_r < 0; ++c)
            if (bricks[r][c]) {
                int bx = 1 + 16 * c;
                int by = 2 + 6 * r;
                if (rect_overlap(nx, ny, 2, 2, bx, by, 14, 4)) {
                    hit_r = r; hit_c = c;
                }
            }

    if (hit_r >= 0) {
        bricks[hit_r][hit_c] = 0;
        hit_cnt++;
        /* score */
        if (hit_r == 0) score += 30;
        else if (hit_r == 1) score += 20;
        else score += 10;
        seg_show(score);
        /* brick sound */
        if (hit_r == 0) pwm_tone(1046);
        else if (hit_r == 1) pwm_tone(784);
        else pwm_tone(659);
        t_sound = 80;
        t_sound_start = game_ms();
        ball_dy = -ball_dy;
    }

    /* update ball position */
    ball_x = nx;
    ball_y = ny;

    /* miss – ball below paddle */
    if (ball_y > 61) {
        life--;
        led_count(life);          /* LED 1110 → 1100 → 1000 → 0000 */
        /* miss sound 262 Hz, 300 ms */
        pwm_tone(262);
        t_sound = 300;
        t_sound_start = game_ms();
        /* reset ball to waiting state */
        ball_state = 0;
        ball_dx = 0;
        ball_dy = 0;
        ball_x = paddle_x + 7;
        ball_y = 58;
        if (life <= 0) {
            state = ST_OVER;
        }
    }

    /* check if all bricks destroyed → clear state */
    if (hit_cnt == 24) {
        state = ST_CLEAR;
        clear_played = 0;          /* reset flag for melody */
    }

    /* check sound timer */
    check_sound();
}

/* ------------------------------------------------------------------ */
/*  app_draw – called every 20 ms                                      */
void app_draw(void)
{
    if (state == ST_INIT) {
        /* logo */
        draw_bitmap(0, 0, &img_brick_logo);
        /* texts */
        print_line(2, "Brick Breaker");
        print_line(3, "Press any key");
        seg_clear();
        led_mask(0);
        return;
    }

    if (state == ST_PAUSE) {
        /* draw current game state */
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 8; ++c)
                if (bricks[r][c])
                    fill_rect(1 + 16 * c, 2 + 6 * r, 14, 4, 1);
        fill_rect(paddle_x, paddle_y, 16, 2, 1);
        fill_rect(ball_x, ball_y, 2, 2, 1);
        /* pause overlay */
        print_line_center(2, "PAUSE");
        return;
    }

    if (state == ST_OVER || state == ST_CLEAR) {
        /* clear screen */
        fill_rect(0, 0, 128, 64, 0);
        if (state == ST_CLEAR)
            print_line(1, "Clear!");
        else
            print_line(1, "Game Over");
        char buf[20];
        sprintf(buf, "Score:%d", score);
        print_line(3, buf);
        return;
    }

    /* normal play drawing */
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 8; ++c)
            if (bricks[r][c])
                fill_rect(1 + 16 * c, 2 + 6 * r, 14, 4, 1);
    fill_rect(paddle_x, paddle_y, 16, 2, 1);
    fill_rect(ball_x, ball_y, 2, 2, 1);
}
