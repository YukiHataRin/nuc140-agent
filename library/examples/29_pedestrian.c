#include "template_loop.h"
#include "assets/lab6_pedestrian.h"

#define GREEN_MS 9000u
#define RED_MS 5000u
#define FRAME_MS 250u
static uint32_t changed_at;
static unsigned seconds;
static uint8_t green, frame;

static void enter_phase(uint8_t next_green, uint32_t now)
{
    green = next_green;
    changed_at = now;
    frame = 0u;
    seconds = (green ? GREEN_MS : RED_MS)/1000u;
    dirty = 1u;
}

static void app_init(uint32_t now)
{
    enter_phase(1u, now);
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    uint32_t duration, age;
    unsigned next_second;
    uint8_t next_frame;
    (void)key;
    (void)pb15;
    (void)repeat;
    if (Lab_TakePB15()) {
        enter_phase(0u, now);
        ex_board_beep(880u, 100u);
        return;
    }
    duration = green ? GREEN_MS : RED_MS;
    while (elapsed(now, changed_at, duration)) {
        enter_phase(!green, changed_at + duration);
        duration = green ? GREEN_MS : RED_MS;
    }
    age = now - changed_at;
    next_second = (duration - age + 999u)/1000u;
    next_frame = green ? (uint8_t)((age/FRAME_MS) % 3u) : 0u;
    if (seconds != next_second || frame != next_frame) dirty = 1u;
    seconds = next_second;
    frame = next_frame;
}

static void app_draw(void)
{
    static const ExBitmap *const walking[] = {&green1_image, &green2_image, &green3_image};
    ex_gfx_bitmap(0, 0, green ? walking[frame] : &red1_image, EX_BITMAP_TRANSPARENT);
    ex_gfx_text(0, 0, green ? "GREEN" : "RED", 1u);
    number_at(4, 13, seconds);
    Lab_RGBMask(green ? RGB_GREEN : RGB_RED);
    Seg_Clear();
    Seg_Set(green ? 3u : 0u, (uint8_t)seconds);
}
