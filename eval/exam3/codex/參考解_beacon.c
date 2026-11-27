#include "exam.h"

enum { HOME, SEARCH, SHADE, COOL, RESULT };
enum { SAVE_ADDR = 512, LIMIT_MS = 24000, SHADE_MS = 1600, COOL_MS = 700 };

static int phase, probe_x, radius, target_x, found, result_ds;
static uint32_t start_real, start_game, shade_start, cool_start;
static int16_t best;
static char rx[5];
static size_t rx_len;

static int selected_radius(void)
{
    int adc = vr_read();
    if (adc < 1024) return 6;
    if (adc < 3072) return 12;
    return 20;
}

static int remaining(void)
{
    uint32_t dt = game_ms() - start_game;
    return dt < LIMIT_MS ? (int)((LIMIT_MS - dt + 99) / 100) : 0;
}

static void finish(void)
{
    int16_t record = (int16_t)remaining();
    result_ds = record;
    phase = RESULT;
    if (found == 3) {
        rgb_pwm(0, 255, 0);
        if ((best < 0 || record > best) && eeprom_save(SAVE_ADDR, &record, sizeof record))
            best = record;
    } else {
        rgb_pwm(255, 0, 0);
    }
}

static void receive(void)
{
    int byte, id, pos;
    while ((byte = uart_getc()) >= 0) {
        if (byte == 'T') {
            rx_len = 1;
        } else if (rx_len > 0 && byte >= '0' && byte <= '9') {
            rx[rx_len++] = (char)byte;
            if (rx_len == sizeof rx) {
                rx_len = 0;
                if (phase == HOME || phase == RESULT || target_x >= 0) continue;
                id = rx[1] - '0';
                pos = (rx[2] - '0') * 100 + (rx[3] - '0') * 10 + (rx[4] - '0');
                if (id == found + 1 && pos >= 8 && pos <= 119) target_x = pos;
            }
        } else {
            rx_len = 0;
        }
    }
}

static void running_lamp(void)
{
    int portion, light;
    if (phase == COOL) {
        rgb_pwm(255, 96, 0);
        return;
    }
    portion = (int)((now_ms() - start_real) % 800);
    if (portion > 400) portion = 800 - portion;
    light = 64 + portion * 191 / 400;
    if (phase == SHADE) rgb_pwm(light, 0, light);
    else rgb_pwm(0, 0, light);
}

void app_init(void)
{
    phase = HOME;
    rx_len = 0;
    uart_begin(0, 115200);
    rgb_pwm_off();
    if (!eeprom_load(SAVE_ADDR, &best, sizeof best) || best < 0 || best > 240)
        best = -1;
}

void app_pb15(void)
{
    int ok;

    if (phase == HOME) {
        phase = SEARCH;
        probe_x = 64;
        radius = selected_radius();
        target_x = -1;
        found = 0;
        start_real = now_ms();
        start_game = game_ms();
    } else if (phase == SEARCH && target_x >= 0 && remaining() > 0) {
        radius = selected_radius();
        ok = iabs(probe_x - target_x) <= radius;
        uart_printf("R%d%d", found + 1, ok);
        if (ok) {
            target_x = -1;
            led_count(++found);
            if (found == 3) finish();
        } else {
            phase = COOL;
            cool_start = now_ms();
        }
    } else if (phase == RESULT) {
        phase = HOME;
        led_count(0);
        rgb_pwm_off();
    }
}

void app_key(int key)
{
    if (phase == SEARCH || phase == COOL) {
        if (key == KEY_4) probe_x = clamp(probe_x - 4, 8, 119);
        else if (key == KEY_6) probe_x = clamp(probe_x + 4, 8, 119);
        else if (key == KEY_8 && phase == SEARCH) {
            phase = SHADE;
            shade_start = now_ms();
            game_pause(1);
        }
    }
}

void app_tick(void)
{
    if (phase == SHADE && now_ms() - shade_start >= SHADE_MS) {
        phase = SEARCH;
        game_pause(0);
    } else if (phase == COOL && now_ms() - cool_start >= COOL_MS) {
        phase = SEARCH;
    }
    if (phase != HOME && phase != RESULT && remaining() == 0) finish();
    receive();
    if (phase == HOME) {
        if (best < 0) seg_text("----");
        else seg_show_zero(best);
    } else if (phase == RESULT) {
        seg_show_zero(result_ds);
    } else {
        if (phase != SHADE) radius = selected_radius();
        seg_show_zero(remaining());
        running_lamp();
    }
}

void app_draw(void)
{
    char text[20];
    int left, right;
    if (phase == HOME) {
        print_line(0, "Beacon Rescue");
        print_line(2, "PB15 TO START");
    } else if (phase == RESULT) {
        print_line(0, found == 3 ? "RESCUED" : "TIME OUT");
        sprintf(text, "Found:%d", found);
        print_line(2, text);
    } else {
        if (phase == SHADE) print_line(0, "SHADE");
        else if (phase == COOL) print_line(0, "COOLDOWN");
        else if (target_x < 0) print_line(0, "NO BEACON");
        else {
            sprintf(text, "BEACON %d", found + 1);
            print_line(0, text);
        }
        draw_line(8, 18, 119, 18, 1);
        draw_line(8, 57, 119, 57, 1);
        if (target_x >= 0) {
            draw_line(target_x - 2, 39, target_x + 2, 39, 1);
            draw_line(target_x, 37, target_x, 41, 1);
        }
        left = clamp(probe_x - radius, 8, 119);
        right = clamp(probe_x + radius, 8, 119);
        fill_rect(left, 46, right - left + 1, 3, 1);
        fill_rect(probe_x - 1, 52, 3, 3, 1);
    }
}
