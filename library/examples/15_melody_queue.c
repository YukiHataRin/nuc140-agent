#include "template_loop.h"
#include "core/exam_audio.h"

#define CAPACITY 3u
static const ExNote songs[3][3] = {
    {{523,200,200},{587,200,200},{659,200,200}},
    {{659,200,200},{587,200,200},{523,200,200}},
    {{523,200,200},{523,200,200},{523,200,200}}
};
static uint8_t queue[CAPACITY], length, playing, active_song;

static void play_next(uint32_t now)
{
    unsigned i;
    if (!length) {
        playing = active_song = 0u;
    } else {
        active_song = queue[0];
        for (i = 1u; i < length; ++i) queue[i - 1u] = queue[i];
        --length;
        ex_audio_play(songs[active_song - 1u], 3u, now);
    }
    dirty = 1u;
}

static void app_init(uint32_t now)
{
    (void)now;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    uint8_t song;
    (void)pb15;
    (void)repeat;
    ex_audio_update(now);
    if (playing) {
        if (!ex_audio_busy()) play_next(now);
        return;
    }
    song = key == EX_KEY_1 ? 1u : key == EX_KEY_UP ? 2u : key == EX_KEY_3 ? 3u : 0u;
    if (song && length < CAPACITY) queue[length++] = song;
    if (key == EX_KEY_LEFT) length = 0u;
    if (key == EX_KEY_RIGHT && length) --length;
    if (key == EX_KEY_CENTER && length) {
        playing = 1u;
        play_next(now);
    }
    if (key) dirty = 1u;
}

static void app_draw(void)
{
    unsigned i, first = 4u - length;
    ex_gfx_text(0, 0, playing ? "PLAYING" : "SONG QUEUE", 1u);
    if (playing) number_at(52, 0, active_song);
    ex_gfx_text(0, 18, "1-3 ADD  5 PLAY", 1u);
    ex_gfx_text(0, 34, "4 CLEAR  6 DELETE", 1u);
    Seg_Clear();
    if (playing) Seg_Set(0u, active_song);
    for (i = 0u; i < length; ++i) {
        number_at(20 + 12*i, 50, queue[i]);
        Seg_Set((uint8_t)(first + i), queue[i]);
    }
}
