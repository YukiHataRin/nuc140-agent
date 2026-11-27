#include "exam_board.h"
#include "exam_board_config.h"
#include "lab_support.h"
#include "NUC100Series.h"
#include "Scankey.h"

void ex_board_init(void)
{
    Lab_Init(1u, 1u);
}

uint32_t ex_board_ms(void)
{
    uint32_t now = Lab_Millis();
    /* Existing ex_ examples call this in every iteration, including idle. */
    Lab_Service(now);
    return now;
}

uint8_t ex_board_scan_raw(void)
{
    return ScanKey();
}

uint8_t ex_board_pb15_pressed(void)
{
    return EX_PB15_ACTIVE_LOW ? (PB15 == 0) : (PB15 != 0);
}

void ex_board_present(const uint8_t *frame_1024)
{
    /* ex_gfx_buffer() is already the shared framebuffer. */
    if (frame_1024) FB_LoadLayer(frame_1024);
}

void ex_board_leds(uint8_t mask4)
{
    Lab_LEDMask(mask4);
}

void ex_board_7seg(uint16_t number, uint8_t show_leading_zero)
{
    Seg_Number(number, 4u, show_leading_zero);
}

void ex_board_7seg_off(void)
{
    Seg_Clear();
}

void ex_board_beep(uint16_t hz, uint16_t duration_ms)
{
    if (!hz || !duration_ms) {
        Tone_Stop();
        return;
    }
    if (hz < 100u) hz = 100u;
    if (hz > 3000u) hz = 3000u;
    Tone_Play(hz, duration_ms);
}

void ex_board_sound_stop(void)
{
    Tone_Stop();
}
