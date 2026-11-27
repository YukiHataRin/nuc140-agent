#include "exam.h"

static char sec[5];
static char opp_result[5];
static ExDigits in;
static ExTextLog hist;
static char buf[24];

void app_init(void)
{
    uart_begin(0, 115200);          /* R3.1 初始化 UART */
    
    /* R5.1 嘗試從 EEPROM 讀取秘密 */
    char loaded_sec[5];
    int valid = 0;
    if (eeprom_load(0, loaded_sec, 5) == 1) {
        /* 檢查讀取的資料是否為 4 個不重複的 1~9 數字 */
        int i, j;
        valid = 1;
        for (i = 0; i < 4; i++) {
            if (loaded_sec[i] < '1' || loaded_sec[i] > '9') {
                valid = 0; break;
            }
            for (j = i + 1; j < 4; j++) {
                if (loaded_sec[i] == loaded_sec[j]) {
                    valid = 0; break;
                }
            }
            if (!valid) break;
        }
    }
    
    if (!valid) {
        ab_secret(sec, 4);          /* R1.1 產生秘密 */
    } else {
        strcpy(sec, loaded_sec);    /* 使用讀取到的秘密 */
    }
    
    eeprom_save(0, sec, 5);         /* R5.2 秘密存入 EEPROM */
    
    digits_init(&in, 4, 1);         /* R1.2 初始化輸入 */
    seg_text(sec);                  /* R1.2 七段顯示秘密 */
    led_count(0);                   /* LED 全暗 */
    textlog_clear(&hist);           /* 清空歷史 */
    opp_result[0] = 0;              /* 初始化對方結果 */
}

void app_key(int k)
{
    if (k >= 1 && k <= 9) {
        digits_key(&in, k);         /* R1.2 接收輸入 */
    }
}

void app_pb15(void)
{
    if (digits_full(&in)) {
        opp_result[0] = 0;          /* R4.3 送出新猜測時清除對方結果 */
        uart_print(in.s);           /* R2.1 送出 4 位猜測 */
        digits_clear(&in);          /* 清空輸入 */
    } else {
        pwm_beep(300, 100);         /* R2.2 不足 4 位提示音 */
    }
}

void app_key_up(int k, uint32_t held_ms)
{
    (void)k; (void)held_ms;
}

void app_tick(void)
{
    char rx[5];
    int a, b;
    /* R3.1 接收對方猜測（支援有/無換行） */
    while (uart_read_frame(rx, 4)) {
        rx[4] = 0;                  /* 確保字串結尾 */

        /* R4.2 判斷是否為對方回傳的結果 */
        if (rx[1] == 'A') {
            strcpy(opp_result, rx); /* 儲存對方結果 */
            continue;               /* 跳過猜測處理 */
        }

        /* R7.1 驗證：必須是 4 個 1~9 且不重複 */
        int valid = 1;
        for (int i = 0; i < 4; i++) {
            if (rx[i] < '1' || rx[i] > '9') { valid = 0; break; }
        }
        if (valid) {
            for (int i = 0; i < 4; i++) {
                for (int j = i + 1; j < 4; j++) {
                    if (rx[i] == rx[j]) { valid = 0; break; }
                }
                if (!valid) break;
            }
        }

        if (!valid) {
            uart_print("ERR!");     /* R7.1 無效回傳 ERR! */
            continue;
        }

        /* R3.1 比對秘密 */
        ab_score(sec, rx, &a, &b);
        char result[24];
        sprintf(result, "%dA%dB", a, b);
        uart_print(result);         /* R4.1 回傳結果 */

        /* R6.1 R6.2 音效 */
        if (a == 4) pwm_beep(2000, 300);
        else pwm_beep(1000, 50);

        /* R3.2 R3.3 歷史紀錄 */
        char log_buf[32];
        sprintf(log_buf, "%s %dA%dB", rx, a, b);
        textlog_add(&hist, log_buf);

        /* R5.3 4A0B 換題 */
        if (a == 4) {
            textlog_clear(&hist);
            ab_secret(sec, 4);
            eeprom_save(0, sec, 5);
            seg_text(sec);
        }
    }
}

void app_draw(void)
{
    sprintf(buf, "Input:%s", in.s); /* R1.2 組合輸入提示 */
    print_line(3, buf);             /* R1.2 LCD 第 3 行顯示 */
    textlog_draw(&hist, 0, 0, 3, 0);/* R3.2 R3.3 LCD 第 0～2 行顯示歷史，最新在下 */
    if (opp_result[0] != 0) {
        draw_text(88, 48, opp_result); /* R4.2 顯示對方回傳結果 */
    }
}
