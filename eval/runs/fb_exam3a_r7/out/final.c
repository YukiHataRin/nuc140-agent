/* answer.c – Brick Breaker (P1–P6) */
#include "exam.h"
#include "assets/brick_logo.h"

/* ----------  state  ---------- */
enum { ST_INIT, ST_PLAY, ST_CLEAR, ST_OVER };
static int state;

/* ----------  game data  ---------- */
static int score;          /* R2.4 */
static int lives;          /* R5.1 */
static int paddle_x;       /* R2.2 */
static int ball_x, ball_y; /* R2.3 */
static int ball_dx, ball_dy;
static int ball_state;     /* 0 = wait, 1 = moving */
static int bricks_destroyed;   /* R7.1,R7.2 */

/* ----------  timers  ---------- */
static uint32_t t_ball;     /* R3.1 */
static uint32_t t_speed;    /* R7.1,R7.2 */
static uint32_t t_sound;    /* R4.1‑R4.4 80 ms */
static uint32_t t_lost;     /* R4.5 300 ms */
static int last_speed_period; /* helper for R7.1,R7.2 */

/* ----------  bricks  ---------- */
static int brick[3][8];    /* 1 = alive */

/* ----------  helpers  ---------- */
static void reset_game(void)          /* R1.2 */
{
    int r, c;
    score = 0;
    lives = 3;
    led_count(lives);               /* LED 1110 */
    seg_show(score);                /* score right‑aligned */

    /* bricks */
    for (r = 0; r < 3; r++)
        for (c = 0; c < 8; c++)
            brick[r][c] = 1;
    bricks_destroyed = 0;

    /* paddle */
    paddle_x = vr_map(0, 112);

    /* ball */
    ball_x = paddle_x + 7;
    ball_y = 58;
    ball_dx = 0;
    ball_dy = 0;
    ball_state = 0;

    /* timers */
    timer_reset(&t_ball);
    timer_reset(&t_speed);
    timer_reset(&t_sound);
    timer_reset(&t_lost);
    last_speed_period = 25;          /* initial period 25 ms */

    /* sound */
    pwm_off();
}

static void start_play(void)          /* R1.2 */
{
    reset_game();
    state = ST_PLAY;
}

static void start_clear(void)         /* R6.3 */
{
    state = ST_CLEAR;
    pwm_off();                       /* stop any sound */
    static const int song[] = {1319,1245,1319,1245,1319,988,1175,1047,880};
    melody_notes(song, 9, 200, 20);   /* 9 notes, 200 ms each, 20 ms gap */
}

static void start_over(void)
{
    state = ST_OVER;
    pwm_off();
}

/* ----------  collision  ---------- */
static int rect_overlap(int ax, int ay, int aw, int ah,
                       int bx, int by, int bw, int bh)
{
    return !(ax + aw - 1 < bx || bx + bw - 1 < ax ||
             ay + ah - 1 < by || by + bh - 1 < ay);
}

/* ----------  app_init  ---------- */
void app_init(void)
{
    state = ST_INIT;          /* R1.1 */
    seg_clear();              /* R1.1 */
    led_mask(0);              /* R1.1 */
    sound_use_pwm(1);         /* use PWM for all sounds */
}

/* ----------  app_key  ---------- */
void app_key(int k)
{
    /* ----------  開機 → 遊戲  ---------- */
    if (state == ST_INIT) {
        if (k >= KEY_1 && k <= KEY_9) {          /* R1.2 */
            start_play();
        }
        return;
    }

    /* ----------  遊戲中  ---------- */
    if (state == ST_PLAY) {
        /* fire ball */
        if (k == KEY_5 && ball_state == 0) {      /* R3.1 */
            ball_dx = 1;
            ball_dy = -1;
            ball_state = 1;
        }
    }

    /* ----------  結算 → 開機  ---------- */
    if ((state == ST_CLEAR || state == ST_OVER) && k >= KEY_1 && k <= KEY_9) {
        start_play();   /* reset everything */
    }
}

/* ----------  app_pb15  ---------- */
void app_pb15(void)
{
    /* R5.3‑R5.4: toggle pause, stop/continue sound, display PAUSE */
    if (game_paused()) {
        game_pause(0);          /* resume */
        /* PAUSE text will disappear automatically in app_draw */
    } else {
        game_pause(1);          /* pause */
        pwm_off();              /* stop any sound */
    }
}

/* ----------  app_tick  ---------- */
void app_tick(void)
{
    if (state != ST_PLAY) return;

    /* ----------  paddle  ---------- */
    if (!game_paused()) {            /* R5.3: paddle follows VR1 only when not paused */
        paddle_x = vr_map(0, 112);
    }

    /* ----------  ball movement  ---------- */
    if (!game_paused() && ball_state == 1) {
        /* determine speed period based on bricks destroyed */
        int period = 25;
        if (bricks_destroyed >= 16) period = 15;
        else if (bricks_destroyed >= 8) period = 20;
        if (period != last_speed_period) {
            last_speed_period = period;
            timer_reset(&t_speed);
        }

        /* move every period ms */
        if (every(&t_speed, period)) { /* R7.1,R7.2 */
            int next_x = ball_x + ball_dx;
            int next_y = ball_y + ball_dy;

            /* wall collision */
            if (next_x < 0 || next_x > 126) ball_dx = -ball_dx;
            if (next_y < 0) ball_dy = -ball_dy;

            /* update position */
            ball_x += ball_dx;
            ball_y += ball_dy;

            /* paddle collision */
            if (ball_dy == 1 && ball_y == 58) {
                if (ball_x + 1 >= paddle_x && ball_x <= paddle_x + 15) {
                    ball_dy = -1;
                    if (ball_x + 1 <= paddle_x + 7) ball_dx = -1;
                    else ball_dx = 1;
                    pwm_tone(523);                     /* R4.1 */
                    timer_reset(&t_sound);              /* 80 ms */
                }
            }

            /* brick collision – first hit only */
            int hit = 0;
            int r, c;
            for (r = 0; r < 3 && !hit; r++)
                for (c = 0; c < 8 && !hit; c++)
                    if (brick[r][c] &&
                        rect_overlap(ball_x, ball_y, 2, 2,
                                     1 + 16 * c, 2 + 6 * r, 14, 4)) {
                        brick[r][c] = 0;
                        hit = 1;
                        bricks_destroyed++;
                        ball_dy = -ball_dy;
                        /* score */
                        if (r == 0) score += 30;
                        else if (r == 1) score += 20;
                        else score += 10;
                        seg_show(score);
                        /* sound */
                        if (r == 0) pwm_tone(1046);        /* R4.2 */
                        else if (r == 1) pwm_tone(784);    /* R4.3 */
                        else pwm_tone(659);                /* R4.4 */
                        timer_reset(&t_sound);              /* 80 ms */
                    }

            /* lost ball */
            if (ball_y > 61) {
                lives--;                     /* R5.1 */
                led_count(lives);            /* LED 1110→1100→1000→0000 */
                pwm_tone(262);               /* R4.5 */
                timer_reset(&t_lost);        /* 300 ms */
                /* reset ball */
                ball_x = paddle_x + 7;
                ball_y = 58;
                ball_state = 0;
                if (lives <= 0) start_over();
            }

            /* all bricks cleared */
            int all = 1;
            for (r = 0; r < 3 && all; r++)
                for (c = 0; c < 8 && all; c++)
                    if (brick[r][c]) all = 0;
            if (all) start_clear();
        }
    }

    /* ----------  sound timers  ---------- */
    if (!game_paused()) {            /* R5.3: timers run only when not paused */
        if (every(&t_sound, 80)) pwm_off();   /* stop paddle/brick sound */
        if (every(&t_lost, 300)) pwm_off();   /* stop miss sound */
    }
}

/* ----------  app_draw  ---------- */
void app_draw(void)
{
    if (state == ST_INIT) {                     /* R1.1 */
        draw_bitmap(0, 0, &img_brick_logo);
        print_line(2, "Brick Breaker");
        print_line(3, "Press any key");
        seg_clear();
        led_mask(0);
        return;
    }

    if (state == ST_PLAY) {                     /* R2.1,R2.2,R2.3,R2.4 */
        /* bricks – solid */
        int r, c;
        for (r = 0; r < 3; r++)
            for (c = 0; c < 8; c++)
                if (brick[r][c])
                    fill_rect(1 + 16 * c, 2 + 6 * r, 14, 4, 1);

        /* paddle – solid */
        fill_rect(paddle_x, 60, 16, 2, 1);

        /* ball – solid */
        fill_rect(ball_x, ball_y, 2, 2, 1);

        /* score & lives */
        seg_show(score);          /* R2.4: right‑aligned */
        led_count(lives);         /* R2.4: LED 1110 */

        /* PAUSE overlay */
        if (game_paused()) {
            print_line_center(2, "PAUSE");      /* R5.3‑R5.4 */
        }
        return;
    }

    if (state == ST_CLEAR) {                    /* R6.1,R6.3 */
        /* clear LCD */
        print_line(0,"");
        print_line(1,"");
        print_line(2,"");
        print_line(3,"");
        /* message */
        print_line(1, "Clear!");
        char buf[20];
        sprintf(buf, "Score:%d", score);
        draw_text(0, 48, buf);
        seg_show(score);
        led_count(lives);
        return;
    }

    if (state == ST_OVER) {                     /* R6.2 */
        /* clear LCD */
        print_line(0,"");
        print_line(1,"");
        print_line(2,"");
        print_line(3,"");
        /* message */
        print_line(1, "Game Over");
        char buf[20];
        sprintf(buf, "Score:%d", score);
        draw_text(0, 48, buf);
        seg_show(score);
        led_count(lives);
        return;
    }
}
