#include "exam.h"

enum { IDLE, SAMPLING, HOLD, REPORT };
enum { SAVE_ADDR = 384, SAMPLES = 8, SAMPLE_MS = 500, HOLD_MS = 1500 };

static int phase, target, taken, passed, last_flow;
static uint8_t best[2];
static uint32_t start_real, start_game, hold_start, sound_start;
static int sound_ms;
static int rx_digits, rx_target;

static int flow(void)
{
    return (vr_read() * 60 + 2047) / 4095;
}

static int valid_target(int t)
{
    return t == 15 || t == 30 || t == 45;
}

static void play(int hz, int ms)
{
    pwm_tone(hz);
    sound_start = now_ms();
    sound_ms = ms;
}

static void start(int t)
{
    phase = SAMPLING;
    target = t;
    taken = 0;
    passed = 0;
    start_real = now_ms();
    start_game = game_ms();
    led_count(0);
}

static void sample(void)
{
    int ok;
    uint8_t record[2];

    last_flow = flow();
    ok = iabs(last_flow - target) <= 5;
    ++taken;
    if (ok) ++passed;
    led_count(passed / 2);
    if (taken == SAMPLES) {
        phase = REPORT;
        uart_printf("R%02d%d%d", target, passed, passed >= 7);
        play(passed >= 7 ? 880 : 220, passed >= 7 ? 180 : 250);
        if (passed >= 7 && passed > best[0]) {
            record[0] = (uint8_t)passed;
            record[1] = (uint8_t)target;
            if (eeprom_save(SAVE_ADDR, record, sizeof record)) {
                best[0] = record[0];
                best[1] = record[1];
            }
        }
    } else if (!ok) {
        play(330, 80);
    }
}

static void receive(void)
{
    int byte;
    while ((byte = uart_getc()) >= 0) {
        if (byte == 'Q') {
            rx_digits = 0;
            uart_printf("T%d%02d%02d%d%d", phase, target, flow(), taken, passed);
        } else if (byte == 'S') {
            rx_digits = 2;
            rx_target = 0;
        } else if (rx_digits > 0 && byte >= '0' && byte <= '9') {
            rx_target = rx_target * 10 + (byte - '0');
            if (--rx_digits == 0 && valid_target(rx_target)) {
                if (phase == IDLE) start(rx_target);
                else if (phase == SAMPLING || phase == HOLD) uart_putc('B');
            }
        } else {
            rx_digits = 0;
        }
    }
}

void app_init(void)
{
    phase = IDLE;
    target = 30;
    taken = passed = last_flow = sound_ms = 0;
    rx_digits = 0;
    pwm_off();
    uart_begin(0, 115200);
    if (!eeprom_load(SAVE_ADDR, best, sizeof best) ||
        best[0] < 7 || best[0] > 8 || !valid_target(best[1]))
        best[0] = best[1] = 0;
}

void app_key(int key)
{
    if (phase == IDLE && key >= 1 && key <= 3) {
        target = key * 15;
    } else if (phase == SAMPLING && key == KEY_5) {
        phase = HOLD;
        hold_start = now_ms();
        game_pause(1);
    }
}

void app_pb15(void)
{
    if (phase == IDLE) {
        start(target);
    } else if (phase == REPORT) {
        phase = IDLE;
        taken = passed = 0;
        led_count(0);
    }
}

void app_tick(void)
{
    if (sound_ms && now_ms() - sound_start >= (uint32_t)sound_ms) {
        pwm_off();
        sound_ms = 0;
    }
    if (phase == HOLD && now_ms() - hold_start >= HOLD_MS) {
        phase = SAMPLING;
        game_pause(0);
    }
    if (phase == SAMPLING && game_ms() - start_game >= (uint32_t)(taken + 1) * SAMPLE_MS)
        sample();
    receive();
    seg_pair(phase == REPORT ? last_flow : flow(), taken);
}

void app_draw(void)
{
    char text[24];
    if (phase == REPORT) {
        print_line(0, passed >= 7 ? "PASS" : "FAIL");
        sprintf(text, "OK:%d/8 T:%d", passed, target);
        print_line(2, text);
        return;
    }
    sprintf(text, "Set:%d Now:%d", target, flow());
    print_line(1, text);
    if (phase == IDLE) {
        print_line(0, "Flow Bench");
        if (best[0]) {
            sprintf(text, "Best:%d T:%d", best[0], best[1]);
            print_line(2, text);
        } else {
            print_line(2, "Best:--");
        }
    } else {
        draw_text5x7(0, 0, phase == HOLD ? "HOLD" : "SAMPLING");
        if (((now_ms() - start_real) / 250) % 2 == 0) fill_rect(121, 2, 3, 3, 1);
        sprintf(text, "OK:%d/8", passed);
        print_line(2, text);
    }
}
