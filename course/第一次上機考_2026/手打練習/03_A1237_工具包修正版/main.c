/* A1/A2/A3/A7：依使用者提供的 EX_ 工具包版本修正。
 * 用現有 ExamBook 工程，只替換 main.c，不新增第二份 main。
 * 此版本依賴工具包，不是直接放進助教原始 BSP 就能使用的版本。
 */
#include "Exam_All.h"

#define WAITING 0u
#define PLAYING 1u

/* RAW 鍵號沿用你的設定；不是保證與鍵帽印字相同。 */
#define KEY_START 5u
#define KEY_MINUS 7u
#define KEY_PLUS  8u

#define KEY_DEBOUNCE_MS 20u
#define KEY_REPEAT_ENABLE 1u /* 改成 0：長按只觸發一次。 */
#define KEY_REPEAT_DELAY_MS 450u
#define KEY_REPEAT_INTERVAL_MS 140u
#define LED_DARK_MS 900u
#define LED_BRIGHT_MS 600u

/* 工具包必須由 main 提供這個入口，而且整個工程只能定義一次。
 * 它會清 Timer0 旗標、累加毫秒並刷新七段；不能只呼叫 EX_Time_Init。 */
void TMR0_IRQHandler(void)
{
    EX_Time_TickISR();
}

static uint8_t ReadGameKey(uint32_t now)
{
    static uint8_t candidate = 0u, stable = 0u;
    static uint32_t changed_at = 0u, pressed_at = 0u, repeated_at = 0u;
    uint8_t raw = EX_Key_ReadRaw();

    if (raw != candidate) {
        candidate = raw;
        changed_at = now;
    }

    if (candidate != stable && (uint32_t)(now - changed_at) >= KEY_DEBOUNCE_MS) {
        stable = candidate;
        pressed_at = now;
        repeated_at = now;
        if (stable != 0u) return stable;
    }

    /* 只讓加減鍵連發；開始鍵按住不會反覆開始。 */
    if (KEY_REPEAT_ENABLE && candidate == stable &&
        (stable == KEY_MINUS || stable == KEY_PLUS) &&
        (uint32_t)(now - pressed_at) >= KEY_REPEAT_DELAY_MS &&
        (uint32_t)(now - repeated_at) >= KEY_REPEAT_INTERVAL_MS) {
        repeated_at = now;
        return stable;
    }
    return 0u;
}

static void DrawGame(uint8_t player)
{
    char line[3];
    line[0] = (char)('0' + player);
    line[1] = ':';
    line[2] = '\0'; /* 結束字串，不是顯示第三個字元。 */
    EX_LCD_Line(1u, line);
}

int main(void)
{
    uint8_t key = 0u, state = WAITING, player = 0u;
    uint8_t mask = 0u, desired = 0u;
    uint32_t now, blink_base, phase;

    /* 已包含 SYS_Init、LED、七段、LCD、Timer0、Keypad 初始化。
     * 不要在後面又呼叫一次 SYS_Init 或 EX_Time_Init。 */
    EX_App_Init();
    EX_Seg_Clear();
    EX_LED_AllOff();
    EX_LCD_Line(1u, "Digit Invader");
    blink_base = EX_Time_Millis();

    while (1) {
        now = EX_Time_Millis();
        key = ReadGameKey(now);

        if (state == WAITING) {
            if (key == KEY_START) {
                state = PLAYING;
                player = 0u;
                EX_LCD_Clear();
                DrawGame(player);
            }
        }
        else if (state == PLAYING) {
            if (key == KEY_MINUS) {
                player = (uint8_t)((player + 9u) % 10u);
                DrawGame(player);
            }
            else if (key == KEY_PLUS) {
                player = (uint8_t)((player + 1u) % 10u);
                DrawGame(player);
            }
        }

        /* A7 從開機就持續閃爍，不能放在 PLAYING 的大括號裡。
         * 按 S、加減時不重設 blink_base，避免按鍵打斷亮暗週期。 */
        phase = (uint32_t)(now - blink_base) % (LED_DARK_MS + LED_BRIGHT_MS);
        desired = phase < LED_DARK_MS ? 0u : 15u;
        if (desired != mask) {
            EX_LED_SetMask(desired);
            mask = desired;
        }

        /* LCD 函式先修改緩衝畫面；每圈都要服務，包含 WAITING 狀態。
         * 本版未啟用工具包 LED 動畫，由上面的手寫亮暗規則控制。 */
        EX_App_Service();
    }
}
