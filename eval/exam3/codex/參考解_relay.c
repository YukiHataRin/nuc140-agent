#include "exam.h"

enum { HOME, ROLL, BRAKE, WAIT_ACK, RESULT };
enum { SAVE_ADDR = 256, LIMIT_MS = 20000, STOP_MS = 1200, ACK_MS = 1200 };

static int phase, x, lane, cargo, sent, received, received_ok, elapsed_ds;
static int8_t replies[100];
static int16_t best;
static uint32_t started, stepped, braked, arrived, sound_started;
static int sound_ms;
static char rx[4];
static size_t rx_len;

static int selected_lane(void)
{
    int adc = vr_read();
    if (adc < 1365) return 1;
    if (adc < 2730) return 2;
    return 3;
}

static void play(int hz, int ms)
{
    pwm_tone(hz);
    sound_started = now_ms();
    sound_ms = ms;
}

static void next_cargo(void)
{
    phase = ROLL;
    ++cargo;
    x = 8;
    lane = selected_lane();
    stepped = game_ms();
}

static void finish(void)
{
    int16_t record;
    phase = RESULT;
    elapsed_ds = (int)((game_ms() - started) / 100);
    if (sent == 3 && (best < 0 || elapsed_ds < best)) {
        record = (int16_t)elapsed_ds;
        if (eeprom_save(SAVE_ADDR, &record, sizeof record)) best = record;
    }
}

static void complete_delivery(int ok)
{
    if (!ok) {
        play(220, 160);
    } else {
        ++sent;
        led_count(sent);
        play(880, 100);
    }
    if (sent == 3) finish();
    else next_cargo();
}

static void handle_packet(void)
{
    int id = (rx[1] - '0') * 10 + (rx[2] - '0');
    int value = rx[3] - '0';

    if (phase == HOME || phase == RESULT || id == 0) return;
    if (rx[0] == 'A' && phase == WAIT_ACK && id == cargo && value <= 1) {
        complete_delivery(value);
    } else if (rx[0] == 'D' && value >= 1 && value <= 3) {
        if (replies[id] < 0) {
            replies[id] = (int8_t)(value == selected_lane());
            received = id;
            received_ok = replies[id];
        }
        uart_printf("A%02d%d", id, (int)replies[id]);
    }
}

static void receive(void)
{
    int byte;
    while ((byte = uart_getc()) >= 0) {
        if (byte == 'D' || byte == 'A') {
            rx[0] = (char)byte;
            rx_len = 1;
        } else if (rx_len > 0 && byte >= '0' && byte <= '9') {
            rx[rx_len++] = (char)byte;
            if (rx_len == sizeof rx) {
                rx_len = 0;
                handle_packet();
            }
        } else {
            rx_len = 0;
        }
    }
}

void app_init(void)
{
    phase = HOME;
    sound_ms = 0;
    rx_len = 0;
    pwm_off();
    uart_begin(0, 115200);
    if (!eeprom_load(SAVE_ADDR, &best, sizeof best) || best < 0 || best > 200)
        best = -1;
}

void app_pb15(void)
{
    int i;
    if (phase == HOME) {
        game_pause(0);
        started = game_ms();
        sent = 0;
        received = 0;
        cargo = 0;
        for (i = 0; i < 100; ++i) replies[i] = -1;
        led_count(0);
        next_cargo();
    } else if (phase == RESULT) {
        phase = HOME;
        led_count(0);
    }
}

void app_key(int key)
{
    if (key == KEY_5 && phase == ROLL) {
        phase = BRAKE;
        braked = now_ms();
        game_pause(1);
    }
}

void app_tick(void)
{
    uint32_t dt;
    if (sound_ms && now_ms() - sound_started >= (uint32_t)sound_ms) {
        sound_ms = 0;
        pwm_off();
    }
    if (phase != HOME && phase != RESULT) {
        dt = game_ms() - started;
        if (dt >= LIMIT_MS) {
            finish();
        } else if (phase == BRAKE && now_ms() - braked >= STOP_MS) {
            phase = ROLL;
            lane = selected_lane();
            game_pause(0);
        } else if (phase == ROLL) {
            lane = selected_lane();
            if (game_ms() - stepped >= 25) {
                stepped += 25;
                ++x;
                if (x + 5 == 92) {
                    phase = WAIT_ACK;
                    arrived = now_ms();
                    play(440, 60);
                    uart_printf("D%02d%d", cargo, lane);
                }
            }
        } else if (phase == WAIT_ACK && now_ms() - arrived >= ACK_MS) {
            complete_delivery(0);
        }
    }
    receive();
    if (phase == HOME) {
        if (best < 0) seg_text("----");
        else seg_show_zero(best);
    } else if (phase == RESULT) {
        seg_show_zero(elapsed_ds);
    } else {
        dt = game_ms() - started;
        seg_pair(sent, (int)((LIMIT_MS - dt + 999) / 1000));
    }
}

void app_draw(void)
{
    static const int row[3] = {22, 36, 50};
    char text[20];
    int i;

    if (phase == HOME) {
        print_line(0, "Rail Relay");
        print_line(2, "PB15 TO START");
    } else if (phase == RESULT) {
        print_line(0, sent == 3 ? "COMPLETE" : "FAILED");
        sprintf(text, "Sent:%d", sent);
        print_line(2, text);
    } else {
        draw_text5x7(0, 0, phase == BRAKE ? "BRAKE" :
                          phase == WAIT_ACK ? "WAIT ACK" : "RAIL");
        if (phase == BRAKE && ((now_ms() - braked) / 200) % 2 == 0)
            fill_rect(121, 2, 3, 3, 1);
        for (i = 0; i < 3; ++i) draw_line(8, row[i] + 5, 91, row[i] + 5, 1);
        draw_line(92, 20, 92, 56, 1);
        fill_rect(x, row[lane - 1], 6, 4, 1);
        if (received) {
            sprintf(text, "RX %d %s", received, received_ok ? "OK" : "NO");
            draw_text5x7(0, 56, text);
        } else {
            draw_text5x7(0, 56, "RX --");
        }
    }
}
