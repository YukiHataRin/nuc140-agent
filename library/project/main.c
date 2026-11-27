#include "lab_support.h"
#include <stdio.h>

#if defined(BOARD_CHECK)
int main(void)
{
    static const uint8_t colors[] = {0u, RGB_BLUE, RGB_GREEN, RGB_RED, 0u};
    char key_text[] = "RAW: -";
    char pb_text[] = "PB15: 0";
    uint8_t count = 0u, leds = 0u;
    uint32_t last = 0u;
    Lab_Init(1u, 1u);
    FB_Text(0, 0, "BOARD CHECK");
    FB_Text(0, 16, key_text);
    FB_Text(0, 32, pb_text);
    Seg_Number(0u, 4u, 0u);
    for (;;) {
        uint32_t now = Lab_Millis();
        uint8_t key = Lab_KeyOnce(now);
        if (key) {
            key_text[5] = (char)('0' + key);
            FB_Text(0, 16, key_text);
            Seg_Number(key, 4u, 0u);
            if (key == 5u) Tone_Play(880u, 100u);
        }
        if (Lab_TakePB15()) {
            count = (uint8_t)((count + 1u) % 10u);
            pb_text[6] = (char)('0' + count);
            FB_Text(0, 32, pb_text);
        }
        if (now-last >= 400u) {
            last = now;
            leds = (uint8_t)((leds + 1u) % 5u);
            Lab_SetLEDs(leds);
            Lab_RGBMask(colors[leds]);
        }
        Lab_Service(now);
    }
}
#else

/* EDIT 1: Configure physical keys, timing, and initial values. */
#define KEY_START 9u
#define KEY_ACTION 5u
#define STEP_MS 1000u
#define INITIAL_HP 4u
/* Example: (1u<<4) | (1u<<6) repeats left and right only. */
static const KeyConfig key_config = {20u, 350u, 110u, 0u};

typedef enum { READY, RUNNING, PAUSED, FINISHED } GameMode;

/* EDIT 2: Add fields for the question. Put each independent timer here. */
typedef struct {
    GameMode mode;
    uint16_t score;
    uint16_t steps;
    uint8_t hp;
    uint8_t dirty;
    ExamClock step;
} Game;
static Game game;

static void ResetRound(uint32_t now)
{
    game.score = 0u;
    game.steps = 0u;
    game.hp = INITIAL_HP;
    game.mode = RUNNING;
    game.dirty = 1u;
    Clock_Start(&game.step, now, STEP_MS);
    /* EDIT 3: Clear your grid, actors, layers, and extra clocks. */
}

static void HandleKey(uint8_t key, uint32_t now)
{
    /* EDIT 4: Change game data. Use an early return for invalid states. */
    if (key == KEY_START && (game.mode == READY || game.mode == FINISHED)) {
        ResetRound(now);
        return;
    }
    if (game.mode != RUNNING) return;
    if (key == KEY_ACTION && game.score < 9999u) {
        ++game.score;
        game.dirty = 1u;
    }
}

static void HandlePB15(uint32_t now)
{
    /* EDIT 5: Pause, reset or emergency action according to the exam. */
    if (game.mode == RUNNING) {
        Clock_Pause(&game.step, now);
        game.mode = PAUSED;
        game.dirty = 1u;
    } else if (game.mode == PAUSED) {
        Clock_Resume(&game.step, now);
        game.mode = RUNNING;
        game.dirty = 1u;
    }
}

static void UpdateGame(uint32_t now)
{
    /* EDIT 6: Advance a timed event only when its clock is due. */
    if (game.mode != RUNNING) return;
    if (Clock_Take(&game.step, now, 1u)) {
        ++game.steps;
        game.dirty = 1u;
    }
}

static void Render(void)
{
    char line[17];
    /* EDIT 7: Compose the screen from data. No input or game rules here. */
    FB_Clear();
    if (game.mode == READY) {
        FB_Text(0, 0, "EXAM READY");
        FB_Text(0, 16, "PRESS 9");
        Seg_Clear();
        Lab_SetLEDs(0u);
        return;
    }
    if (game.mode == PAUSED) FB_Text(0, 0, "PAUSE");
    else if (game.mode == FINISHED) FB_Text(0, 0, "FINISHED");
    else FB_Text(0, 0, "EXAM RUN");
    snprintf(line, sizeof(line), "STEP %u", (unsigned)game.steps);
    FB_Text(0, 16, line);
    snprintf(line, sizeof(line), "SCORE %u", (unsigned)game.score);
    FB_Text(0, 32, line);
    Seg_Number(game.score, 4u, 0u);
    Lab_SetLEDs(game.hp);
}

int main(void)
{
    Lab_Init(1u, 1u);
    game.mode = READY;
    game.dirty = 1u;
    for (;;) {
        uint32_t now = Lab_Millis();
        KeyEvent key = Lab_Keys(now, &key_config);
        /* EDIT 8: Default order is PB15, key, then time. Swap for the paper. */
        if (Lab_TakePB15()) {
            HandlePB15(now);
        } else if (key.pressed || key.repeated) {
            HandleKey(key.pressed ? key.pressed : key.repeated, now);
        }
        UpdateGame(now);
        if (game.dirty) {
            game.dirty = 0u;
            Render();
        }
        Lab_Service(now);
    }
}
#endif
