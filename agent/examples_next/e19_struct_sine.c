/* 機制範例 E19 結構物件正弦擺動（關鍵字：struct 結構 正弦 sin 擺動 角色 動畫 振幅 週期）
 * 角色左上角 x=cx+振幅*sin(phase)，y 固定。4/6 改振幅，2/8 改週期，PB15 暫停。
 * 本例示範助教的 32×32 page bitmap。答題時只 include 該題提供的素材。 */
#include "exam.h"
#include "assets/charmander.h"

typedef struct {
    const char *name;
    const ExBitmap *bitmap;
    int x, y, cx, amplitude;
    uint32_t period_ms;
} Actor;

static Actor actor = {"CHARMANDER", &charm, 48, 24, 48, 32, 4000u};
static uint32_t phase_origin;

static void change_period(uint32_t period)
{
    uint32_t now = game_ms();
    uint32_t phase_ms = (now - phase_origin) % actor.period_ms;
    phase_origin = now - phase_ms * period / actor.period_ms;
    actor.period_ms = period;
}

void app_init(void) { phase_origin = game_ms(); }
void app_pb15(void) { game_pause_toggle(); }

void app_key(int key)
{
    if (game_paused()) return;
    if (key == KEY_4) actor.amplitude = clamp(actor.amplitude - 4, 0, 48);
    if (key == KEY_6) actor.amplitude = clamp(actor.amplitude + 4, 0, 48);
    if (key == KEY_2) change_period((uint32_t)clamp((int)actor.period_ms - 500, 1000, 8000));
    if (key == KEY_8) change_period((uint32_t)clamp((int)actor.period_ms + 500, 1000, 8000));
}

void app_tick(void)
{
    uint32_t phase_ms = (game_ms() - phase_origin) % actor.period_ms;
    int degrees = (int)(phase_ms * 360u / actor.period_ms);
    actor.x = clamp(actor.cx + isin(degrees) * actor.amplitude / 1024, 0, LCD_W - actor.bitmap->w);
}

void app_draw(void)
{
    print_line(0, actor.name);
    draw_bitmap(actor.x, actor.y, actor.bitmap);
}
