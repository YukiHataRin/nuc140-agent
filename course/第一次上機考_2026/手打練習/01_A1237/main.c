#include <stdint.h>
#include <string.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"
#include "Seven_Segment.h"
#include "Scankey.h"
#include "LCD.h"


#define KEY_START 2u
#define KEY_MINUS 6u
#define KEY_PLUS  5u
#define KEY_DEBOUNCE_MS 15u
#define LED_DARK_MS 900u
#define LED_BRIGHT_MS 600u

enum { READY, RUNNING };
static uint8_t state = READY;
static uint8_t player_digit = 0u;
static volatile uint32_t elapsed_ms = 0u;
static uint32_t led_started_ms = 0u;


static char lcd_want[4][17];
static char lcd_shown[4][17];

void SysTick_Handler(void)
{
    ++elapsed_ms;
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
    if (raw != candidate) {
        candidate = raw;
        changed_ms = now;
    }
    if ((uint32_t)(now - changed_ms) < KEY_DEBOUNCE_MS || stable == candidate)
        return 0u;
    stable = candidate;
    if (stable == 0u) armed = 1u;
    else if (armed) {
        armed = 0u;
        return stable;
    }
    return 0u;
}

static void compose_lcd(void)
{
    uint8_t row;
    for (row = 0u; row < 4u; ++row) {
        memset(lcd_want[row], ' ', 16u);
        lcd_want[row][16] = '\0';
    }
    if (state == READY) memcpy(lcd_want[1], "Digit Invader", 13u);
    else {
        lcd_want[1][0] = (char)('0' + player_digit);
        lcd_want[1][1] = ':';
    }
}


static void service_lcd(void)
{
    static uint8_t next_cell = 0u;
    uint8_t checked, cell, row, col;
    for (checked = 0u; checked < 64u; ++checked) {
        cell = next_cell;
        next_cell = (uint8_t)((next_cell + 1u) % 64u);
        row = (uint8_t)(cell / 16u); col = (uint8_t)(cell % 16u);
        if (lcd_shown[row][col] != lcd_want[row][col]) {
            printC(col * 8, row * 16, (unsigned char)lcd_want[row][col]);
            lcd_shown[row][col] = lcd_want[row][col];
            return;
        }
    }
}


static void handle_key(uint8_t key, uint32_t now)
{
    if (state == READY) {
        if (key == KEY_START) {
            player_digit = 0u;
            state = RUNNING;
            led_started_ms = now;
            compose_lcd();
        }
        return;
    }
    if (key == KEY_PLUS) player_digit = (uint8_t)((player_digit + 1u) % 10u);
    else if (key == KEY_MINUS) player_digit = (uint8_t)((player_digit + 9u) % 10u);
    else return;
    compose_lcd();
}


static void update_led(uint32_t now)
{
    uint8_t on = (uint8_t)(((uint32_t)(now - led_started_ms)
                           % (LED_DARK_MS + LED_BRIGHT_MS)) >= LED_DARK_MS);
    PC12 = !on; PC13 = !on; PC14 = !on; PC15 = !on;
}

int main(void)
{
    uint32_t now, last_loop_ms;
    SYS_Init(); init_GPIO(); OpenKeyPad(); OpenSevenSegment();
    CloseSevenSegment();
    init_LCD(); clear_LCD();
    memset(lcd_shown, ' ', sizeof(lcd_shown));
    compose_lcd();


    SystemCoreClockUpdate();
    if (SysTick_Config(SystemCoreClock / 1000u) != 0u) {
        while (1) { } 
    }
    last_loop_ms = elapsed_ms;
    while (1) {
        now = elapsed_ms;
        if (now == last_loop_ms) continue;
        last_loop_ms = now;
        handle_key(read_key_once(now), now);
        update_led(now);
        service_lcd();
    }
}
