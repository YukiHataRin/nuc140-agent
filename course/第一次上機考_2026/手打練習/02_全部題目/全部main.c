/* 由 poyu39 助教 sample 改寫：Digit Invader A1~A8、B1；B2/B3 要實板驗收。
 * 整份替換 main.c。保留原 BSP，不需 Exam_All.h 或新增 Library。
 * 先讀 01_A1237，再跟著教學加入敵人陣列、消除、計分、扣血和變速。
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"
#include "Seven_Segment.h"
#include "Scankey.h"
#include "LCD.h"

/* 依使用者確認的 RAW 鍵號：5 開始、7 減一、8 加一、9 消除。
 * 若需換鍵只改這四行，不要改陣列判斷式。 */
#define KEY_START 5u
#define KEY_MINUS 7u
#define KEY_PLUS  8u
#define KEY_FIRE  9u
#define KEY_DEBOUNCE_MS 15u
#define ENEMY_CAPACITY 14u
/* 依先前校正 PC12 在左。若你的板相反改為 0，扣血才會從右開始。 */
#define LED_PC12_IS_LEFT 1

enum { READY, RUNNING, GAME_OVER };
static uint8_t state = READY;
static uint8_t player_digit = 0u;
/* index 0 是目前最靠左的敵人；陣列只存 0~9，不存空白或冒號。 */
static uint8_t enemy_digits[ENEMY_CAPACITY];
static uint8_t enemy_count = 0u;
static uint8_t hp = 4u;
static uint32_t score = 0u;
static uint8_t speed = 1u;
static uint32_t spawn_interval_ms = 1500u, led_dark_ms = 900u, led_bright_ms = 600u;
static uint32_t last_spawn_ms = 0u, led_started_ms = 0u;
static volatile uint32_t elapsed_ms = 0u;
static uint32_t random_seed = 0u;
static uint8_t random_seeded = 0u;

/* 中斷只讀這兩個輸出快照，不碰會搬移中的敵人陣列。 */
static volatile uint32_t seven_score = 0u;
static volatile uint8_t seven_visible = 0u;
static char lcd_want[4][17], lcd_shown[4][17];

/* A6/B2：原 sample 遇到數字 0 就 return，會誤傷 101 中間的 0。
 * 這裡只略過「前導零」，而且一定先關上一格，避免殘影。
 * 每 1ms 掃一格，四格約每 4ms 輪完；與按鍵、LCD 工作分開。 */
static void scan_seven_segment(void)
{
    static uint8_t position = 0u;
    static const uint16_t divisor[4] = {1u, 10u, 100u, 1000u};
    uint32_t displayed = seven_score % 10000u;
    CloseSevenSegment();
    if (seven_visible && (position == 0u || displayed >= divisor[position]))
        ShowSevenSegment(position, (uint8_t)((displayed / divisor[position]) % 10u));
    position = (uint8_t)((position + 1u) % 4u);
}

void SysTick_Handler(void)
{
    ++elapsed_ms;
    scan_seven_segment();
}

static void init_GPIO(void)
{
    GPIO_SetMode(PC, BIT12 | BIT13 | BIT14 | BIT15, GPIO_MODE_OUTPUT);
    PC12 = 1; PC13 = 1; PC14 = 1; PC15 = 1;
}

static uint8_t read_key_once(uint32_t now)
{
    static uint8_t candidate = 0u, stable = 0u, armed = 1u;
    static uint32_t changed_ms = 0u;
    uint8_t raw = ScanKey();
    if (raw != candidate) { candidate = raw; changed_ms = now; }
    if ((uint32_t)(now - changed_ms) < KEY_DEBOUNCE_MS || stable == candidate)
        return 0u;
    stable = candidate;
    if (stable == 0u) armed = 1u;
    else if (armed) { armed = 0u; return stable; }
    return 0u;
}

/* 所有行先補滿空白，才不會從長文字換短文字後留下舊字。
 * enemy_count=7 時從第 9 欄開始畫，最後一個一定在第 15 欄。
 * 因此左方的玩家與冒號完全不參與移動。 */
static void compose_lcd(void)
{
    uint8_t row, i;
    char text[32];
    for (row = 0u; row < 4u; ++row) {
        memset(lcd_want[row], ' ', 16u);
        lcd_want[row][16] = '\0';
    }
    if (state == READY) memcpy(lcd_want[1], "Digit Invader", 13u);
    else if (state == GAME_OVER) {
        memcpy(lcd_want[1], "Game Over!", 10u);
        sprintf(text, "Score: %lu", (unsigned long)score);
        /* LCD 一行只有 16 字；極大總分超過一行時截斷，不跨行破壞記憶體。 */
        memcpy(lcd_want[2], text, strlen(text) > 16u ? 16u : strlen(text));
        lcd_want[2][16] = '\0';
    }
    else {
        lcd_want[1][0] = (char)('0' + player_digit);
        lcd_want[1][1] = ':';
        for (i = 0u; i < enemy_count; ++i)
            lcd_want[1][16u - enemy_count + i] = (char)('0' + enemy_digits[i]);
    }
    sprintf(text, "Speed: %u", (unsigned)speed);
    memcpy(lcd_want[3], text, strlen(text));
}

/* 僅送改變的字；本次至多一字，下一圈接著送。不能每圈 clear_LCD。 */
static void service_lcd(void)
{
    static uint8_t next_cell = 0u;
    uint8_t checked, cell, row, col;
    for (checked = 0u; checked < 64u; ++checked) {
        cell = next_cell; next_cell = (uint8_t)((next_cell + 1u) % 64u);
        row = (uint8_t)(cell / 16u); col = (uint8_t)(cell % 16u);
        if (lcd_shown[row][col] != lcd_want[row][col]) {
            printC(col * 8, row * 16, (unsigned char)lcd_want[row][col]);
            lcd_shown[row][col] = lcd_want[row][col];
            return;
        }
    }
}

/* B1：門檻看累積 score，不看玩家目前瞄準的 player_digit。
 * 真正換速度才重設週期；每圈都重設會使敵人永遠等不到生成時間。 */
static void update_speed(uint32_t now)
{
    uint8_t wanted = score >= 200u ? 3u : (score >= 100u ? 2u : 1u);
    if (wanted != speed) {
        speed = wanted;
        last_spawn_ms = now;
        led_started_ms = now;
    }
    spawn_interval_ms = (uint32_t)(4u - speed) * 500u;
    led_dark_ms = (uint32_t)(4u - speed) * 300u;
    led_bright_ms = (uint32_t)(4u - speed) * 200u;
}

static void start_game(uint32_t now)
{
    /* 用第一次按 S 的時間讓亂數序列較不易每次一樣，不是每產生一個就 srand。
     * 人為等待時間不是保證唯一的熵；同時間開局仍可能重複序列。 */
    if (!random_seeded) {
        random_seed = now ^ 0x1402026u;
        srand((unsigned)random_seed);
        random_seeded = 1u;
    }
    state = RUNNING; player_digit = 0u; enemy_count = 0u;
    memset(enemy_digits, 0, sizeof(enemy_digits));
    hp = 4u; score = 0u; speed = 1u;
    last_spawn_ms = now; led_started_ms = now;
    update_speed(now);
    seven_score = 0u; seven_visible = 1u;
    compose_lcd();
}

/* A5：先搬後減長度，後面的敵人才會補上洞；只刪最先找到的一個。 */
static void remove_enemy(uint8_t index)
{
    uint8_t i;
    for (i = index; i + 1u < enemy_count; ++i)
        enemy_digits[i] = enemy_digits[i + 1u];
    --enemy_count;
}

static void fire(uint32_t now)
{
    uint8_t i;
    for (i = 0u; i < enemy_count; ++i) {
        if (enemy_digits[i] == player_digit) {
            score += enemy_digits[i]; /* 搬移前先取得命中的分數。 */
            remove_enemy(i);
            seven_score = score;
            update_speed(now);
            compose_lcd();
            return;
        }
    }
}

/* A1~A3/A5：指定 FIRE 鍵才判定，不是按任意按鍵都射擊。 */
static void handle_key(uint8_t key, uint32_t now)
{
    if (state != RUNNING) {
        if (key == KEY_START) start_game(now); /* Game Over 後可再按 S 重開。 */
        return;
    }
    if (key == KEY_PLUS) player_digit = (uint8_t)((player_digit + 1u) % 10u);
    else if (key == KEY_MINUS) player_digit = (uint8_t)((player_digit + 9u) % 10u);
    else if (key == KEY_FIRE) { fire(now); return; }
    else return;
    compose_lcd();
}

/* A4/A8：滿 14 個後，新敵人進來會擠出最左一個並扣血一次。
 * 不是把十四格全清空，也不能寫到 enemy_digits[14]。 */
static void spawn_enemy(void)
{
    uint8_t digit = (uint8_t)(rand() % 10);
    if (enemy_count == ENEMY_CAPACITY) {
        remove_enemy(0u);
        --hp;
    }
    enemy_digits[enemy_count++] = digit;
    if (hp == 0u) state = GAME_OVER;
    compose_lcd();
}

static void update_game(uint32_t now)
{
    if (state != RUNNING) return;
    if ((uint32_t)(now - last_spawn_ms) >= spawn_interval_ms) {
        last_spawn_ms += spawn_interval_ms;
        spawn_enemy();
    }
}

/* A7/A8：每個剩餘 HP 對應左側一盞；右側先熄滅。按鍵不重設亮暗相位。 */
static void update_led(uint32_t now)
{
    uint8_t pin, logical_left_index;
    uint8_t on = (uint8_t)(((uint32_t)(now - led_started_ms)
                           % (led_dark_ms + led_bright_ms)) >= led_dark_ms);
    for (pin = 0u; pin < 4u; ++pin) {
        logical_left_index = LED_PC12_IS_LEFT ? pin : (uint8_t)(3u - pin);
        GPIO_PIN_DATA(2, 12u + pin) = (on && logical_left_index < hp) ? 0 : 1;
    }
}

int main(void)
{
    uint32_t now, last_loop_ms;
    SYS_Init(); init_GPIO(); OpenKeyPad(); OpenSevenSegment(); CloseSevenSegment();
    init_LCD(); clear_LCD();
    memset(lcd_shown, ' ', sizeof(lcd_shown));
    compose_lcd();
    /* 初始化完才開背景計時。之後不再呼叫會重設 SysTick 的 CLK_SysTickDelay。 */
    SystemCoreClockUpdate();
    if (SysTick_Config(SystemCoreClock / 1000u) != 0u) {
        while (1) { }
    }
    last_loop_ms = elapsed_ms;
    while (1) {
        now = elapsed_ms;
        if (now == last_loop_ms) continue;
        last_loop_ms = now;
        /* 同一時間有按鍵與敵人到期：先處理按鍵，再生成。
         * 因此及時射擊空出一格，可以避免本次滿格扣血。 */
        handle_key(read_key_once(now), now);
        update_game(now);
        update_led(now);
        service_lcd();
    }
}
