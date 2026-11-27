/* answer.c – Safe Cracker – 完整實作（修正 LCD 清空） */
#include "exam.h"
#include "assets/safe_logo.h"

/* ---------- 狀態 ----------
 * ST_INIT  : 開機畫面
 * ST_PLAY  : 遊戲中
 * ST_WIN   : 勝利畫面
 * ST_OVER  : 失敗畫面
 */
enum { ST_INIT, ST_PLAY, ST_WIN, ST_OVER };
static int state;

/* ---------- 密碼 ----------
 * 3 組 0~99
 */
static int code[3];
static int solved[3];          /* 0 = 未解開，1 = 已解開 */
static int solved_cnt;         /* 已解開組數 */

/* ---------- 時間 ----------
 * 60 秒倒數
 */
static int remain_sec;
static uint32_t t_countdown;

/* ---------- 連續對齊計時 ----------
 * R4.1 需要 1000 ms 的持續對齊
 */
static uint32_t t_match;
static int match_active;

/* ---------- 提示 / 警報 ----------
 * R5.1 / R5.2
 */
static ExTimed hint_t;          /* 2000 ms 顯示 Hint */
static ExTimed alarm_t;         /* 1000 ms 顯示 ALARM */
static uint32_t t_alarm_sample; /* 每 200 ms 取樣 D */
static int last_D;              /* 上一次 D */
static int alarm_active;        /* 1 = 正在顯示 ALARM */

/* ---------- 結算畫面文字 ----------
 * 只在 enter_win / enter_over 內設定，app_draw 依此畫出
 */
static char win_text[16];
static char win_subtext[32];
static char over_text[16];
static char over_subtext[32];

/* ---------- 進入遊戲初始化 ----------
 * R1.3 產生密碼並進入遊戲
 */
static void start_game(void)
{
    srand(key_idle_ms());          /* 以按鍵時間做種子 */
    for (int i = 0; i < 3; ++i)
        code[i] = rand() % 100;    /* 0~99 */
    remain_sec = 60;               /* 60 秒倒數 */
    timer_reset(&t_countdown);     /* 重新計時器 */
    seg_show(remain_sec);          /* 顯示剩餘秒數 */
    led_count(0);                 /* LED 全暗 */
    solved_cnt = 0;
    for (int i = 0; i < 3; ++i) solved[i] = 0;
    match_active = 0;
    state = ST_PLAY;               /* 進入遊戲中 */
}

/* ---------- 進入勝利畫面 ----------
 * R6.1 需要播放音樂、顯示時間
 */
static int win_played = 0;
static void enter_win(void)
{
    state = ST_WIN;
    win_played = 0;
    pwm_off();                     /* 停止持續音 */
    rgb_led(0,0,0);                /* RGB 關掉 */
    led_count(3);                  /* LED 1110 */
    seg_show(remain_sec);           /* 七段停在剩餘秒數 */

    /* 設定畫面文字，app_draw 會繪製 */
    strcpy(win_text, "Unlocked!");
    sprintf(win_subtext, "Time left:%d", remain_sec);

    timed_stop(&hint_t);           /* 清除提示 */
    timed_stop(&alarm_t);          /* 清除警報 */
    alarm_active = 0;
}

/* ---------- 進入失敗畫面 ----------
 * R6.2
 */
static void enter_over(void)
{
    state = ST_OVER;
    pwm_off();                     /* 停止持續音 */
    rgb_led(0,0,0);                /* RGB 關掉 */
    led_count(3);                  /* LED 1110 */
    seg_show(0);                   /* 七段停在 0 */

    /* 設定畫面文字，app_draw 會繪製 */
    strcpy(over_text, "Caught!");
    sprintf(over_subtext, "Code:%02d %02d %02d",
            code[0], code[1], code[2]);

    timed_stop(&hint_t);           /* 清除提示 */
    timed_stop(&alarm_t);          /* 清除警報 */
    alarm_active = 0;
}

/* ---------- 初始化 ----------
 * R1.1‑R1.3
 */
void app_init(void)
{
    state = ST_INIT;
    seg_clear();                    /* 七段全暗 */
    led_mask(0);                    /* LED 全暗 */
    timer_reset(&t_countdown);      /* 重新計時器，未使用但保留 */
    /* 初始化提示 / 警報 */
    timed_start_real(&hint_t, 0);   /* 立即關閉 */
    timed_start_real(&alarm_t, 0);
    t_alarm_sample = 0;
    last_D = -1;
    alarm_active = 0;
}

/* ---------- 按鍵 ----------
 * R1.3 產生密碼並進入遊戲
 * R6.1/6.2 重新開始
 */
void app_key(int k)
{
    if (state == ST_INIT &&
        (k == KEY_1 || k == KEY_2 || k == KEY_3 ||
         k == KEY_4 || k == KEY_5 || k == KEY_6 ||
         k == KEY_7 || k == KEY_8 || k == KEY_9))
    {
        start_game();
        return;
    }
    if ((state == ST_WIN || state == ST_OVER) &&
        (k == KEY_1 || k == KEY_2 || k == KEY_3 ||
         k == KEY_4 || k == KEY_5 || k == KEY_6 ||
         k == KEY_7 || k == KEY_8 || k == KEY_9))
    {
        app_init();                 /* 重新回到開機畫面 */
        return;
    }
}

/* ---------- PB15 ----------
 * R5.1 提示
 */
void app_pb15(void)
{
    if (state != ST_PLAY) return;
    /* 只啟動提示一次 */
    timed_start(&hint_t, 2000);     /* 2000 ms */
    /* 顯示 Hint 時，先清除任何警報 */
    alarm_active = 0;
    rgb_led(0,0,0);                /* 先關紅燈 */
    /* 立即扣 5 秒（不低於 0） */
    remain_sec = (remain_sec > 5) ? remain_sec - 5 : 0;
    seg_show(remain_sec);
}

/* ---------- 每 1 ms ----------
 * R2.2 60 秒倒數
 * R3.1 連續對齊判斷
 * R3.2 PWM 持續發聲
 * R4.1 連續 1000 ms 解開
 * R4.2 3 組解開 → 勝利
 * R5.2 警報偵測
 * R6.1/6.2 失敗判斷
 * R7.1 七段閃爍
 */
void app_tick(void)
{
    if (state == ST_PLAY)
    {
        /* 1 秒減 1 秒 */
        if (every(&t_countdown, 1000))
        {
            if (remain_sec > 0)
            {
                remain_sec--;
            }
        }

        /* 連續對齊判斷 */
        if (solved_cnt < 3)
        {
            int D = vr_map(0, 99);            /* 0~99 */
            int N = code[solved_cnt];
            int dist = abs(D - N);

            /* PWM 持續發聲 */
            int freq = 1500 - 12 * dist;      /* 312~1500 */
            pwm_tone(freq);                   /* R3.1 */

            /* 連續 1000 ms 判斷 */
            if (D == N)
            {
                if (!match_active)
                {
                    timer_reset(&t_match);
                    match_active = 1;          /* R4.1 */
                }
                else if (every(&t_match, 1000))
                {
                    solved[solved_cnt] = 1;
                    solved_cnt++;
                    led_count(solved_cnt);     /* R2.3 */
                    match_active = 0;
                    if (solved_cnt == 3)       /* R4.2 */
                        enter_win();
                }
            }
            else
            {
                match_active = 0;               /* 失配即重置 */
            }
        }

        /* 警報偵測：每 200 ms 取樣 D，差 ≥ 30 觸發警報 */
        if (every(&t_alarm_sample, 200))
        {
            int D = vr_map(0, 99);
            if (last_D >= 0 && abs(D - last_D) >= 30)
            {
                /* 觸發警報 */
                alarm_active = 1;
                timed_start(&alarm_t, 1000);   /* 1000 ms */
                rgb_led(1,0,0);               /* 紅燈 */
                /* 立即扣 5 秒（不低於 0） */
                remain_sec = (remain_sec > 5) ? remain_sec - 5 : 0;
                seg_show(remain_sec);
            }
            last_D = D;
        }

        /* 警報持續顯示 */
        if (alarm_active)
        {
            if (!timed_on(&alarm_t))
            {
                alarm_active = 0;
                rgb_led(0,0,0);               /* 關紅燈 */
            }
        }
    }
    else if (state == ST_PLAY && remain_sec == 0 && solved_cnt < 3)
    {
        enter_over();                         /* R6.2 */
    }

    /* 勝利音樂一次 */
    if (state == ST_WIN && !win_played)
    {
        static const int song[] = {784, 988, 1175, 1568};
        melody_notes(song, 4, 150, 20);
        win_played = 1;
    }

    /* 七段顯示 / 閃爍（R7.1） */
    if (state == ST_PLAY)
    {
        if (remain_sec > 10 || !blink(500))
            seg_show(remain_sec);   /* 正常顯示 */
        else
            seg_clear();           /* 閃爍時全暗 */
    }
}

/* ---------- 畫面 ----------
 * R1.1‑R7.1
 */
void app_draw(void)
{
    /* safe_logo 於開機與遊戲中顯示，勝利/失敗時不畫 */
    if (state == ST_INIT || state == ST_PLAY)
        draw_bitmap(0, 0, &img_safe_logo);

    if (state == ST_INIT)
    {
        /* R1.1：文字 */
        print_line(2, "Safe Cracker");
        print_line(3, "Press any key");
    }
    else if (state == ST_PLAY)
    {
        /* 0 行：Dial:nn */
        char buf[16];
        sprintf(buf, "Dial:%02d", vr_map(0, 99));
        print_line(0, buf);

        /* 1 行：Code:xx xx xx */
        char codebuf[32];
        sprintf(codebuf, "Code:");
        for (int i = 0; i < 3; ++i)
        {
            if (solved[i])
            {
                char tmp[4];
                sprintf(tmp, "%02d", code[i]);
                strcat(codebuf, tmp);
            }
            else
            {
                strcat(codebuf, "--");
            }
            if (i < 2) strcat(codebuf, " ");
        }
        print_line(1, codebuf);

        /* 2 行：Hint/ALARM */
        if (alarm_active)
        {
            print_line(2, "ALARM!");          /* R5.2 */
        }
        else if (timed_on(&hint_t))
        {
            int N = code[solved_cnt];
            int ten = N / 10;
            char hint[16];
            sprintf(hint, "Hint:%d?", ten);   /* R5.1 */
            print_line(2, hint);
        }
        else
        {
            print_line(2, "");                /* 清空 */
        }

        /* 3 行：長條 之後實作 */
        if (solved_cnt < 3)
        {
            int D = vr_map(0, 99);
            int N = code[solved_cnt];
            int dist = abs(D - N);
            int bar_w = 128 - 4 * dist;      /* R3.2 */
            if (bar_w > 0)
            {
                fill_rect(0, 60, bar_w, 4, 1);
            }
        }
    }
    else if (state == ST_WIN)
    {
        /* 勝利畫面：先清空畫面 */
        fill_rect(0, 0, 128, 64, 0);
        /* 勝利畫面 */
        print_line(1, win_text);          /* R6.1 */
        /* 小字 5×7 在 (0,48) */
        draw_text5x7(0, 48, win_subtext);
    }
    else if (state == ST_OVER)
    {
        /* 失敗畫面：先清空畫面 */
        fill_rect(0, 0, 128, 64, 0);
        /* 失敗畫面 */
        print_line(1, over_text);          /* R6.2 */
        /* 小字 5×7 在 (0,48) */
        draw_text5x7(0, 48, over_subtext);
    }
}
