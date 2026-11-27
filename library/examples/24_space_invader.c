#include "template_loop.h"
#include "assets/battle_a.h"
#include "assets/battle_b.h"
#include <string.h>

#define COUNT 3u
#define PLAYER_Y 55
typedef struct { ExRect rect; uint8_t alive; } Actor;
static Actor player, shots[COUNT], enemies[COUNT];
static int enemy_dx;
static uint8_t hp, left, finished;
static unsigned score;
static uint32_t shot_at, enemy_at;

static void app_init(uint32_t now)
{
    unsigned i;
    memset(shots, 0, sizeof shots);
    for (i = 0u; i < COUNT; ++i) {
        enemies[i].rect.x = 20 + 20*i;
        enemies[i].rect.y = 12;
        enemies[i].rect.w = BATTLE_B_W;
        enemies[i].rect.h = BATTLE_B_H;
        enemies[i].alive = 1u;
    }
    player.rect.x = 60;
    player.rect.y = PLAYER_Y;
    player.rect.w = BATTLE_A_W;
    player.rect.h = BATTLE_A_H;
    player.alive = 1u;
    hp = left = COUNT;
    finished = 0u;
    score = 0u;
    enemy_dx = 2;
    shot_at = enemy_at = now;
    dirty = 1u;
}

static void shoot(void)
{
    unsigned i;
    for (i = 0u; i < COUNT; ++i) {
        if (shots[i].alive) continue;
        shots[i].rect.x = player.rect.x + player.rect.w/2;
        shots[i].rect.y = PLAYER_Y - 3;
        shots[i].rect.w = 1;
        shots[i].rect.h = 3;
        shots[i].alive = 1u;
        dirty = 1u;
        return;
    }
}

static void move_formation(void)
{
    unsigned i;
    uint8_t wall = 0u;
    for (i = 0u; i < COUNT; ++i) {
        if (enemies[i].alive && (enemies[i].rect.x + enemy_dx < 0 ||
                enemies[i].rect.x + enemy_dx + enemies[i].rect.w > EX_W)) wall = 1u;
    }
    if (wall) enemy_dx = -enemy_dx;
    for (i = 0u; i < COUNT; ++i) {
        if (!enemies[i].alive) continue;
        if (wall) enemies[i].rect.y += 4;
        else enemies[i].rect.x += enemy_dx;
        if (enemies[i].rect.y + enemies[i].rect.h >= EX_H) {
            enemies[i].rect.y = 12;
            if (--hp == 0u) return;
        }
    }
}

static void resolve_hits(void)
{
    unsigned i, j;
    for (i = 0u; i < COUNT; ++i) {
        if (!shots[i].alive) continue;
        for (j = 0u; j < COUNT; ++j) {
            if (!enemies[j].alive || !ex_rect_overlap(shots[i].rect, enemies[j].rect)) continue;
            shots[i].alive = enemies[j].alive = 0u;
            --left;
            score += 10u;
            ex_board_beep(1000u, 80u);
            dirty = 1u;
            break;
        }
    }
    for (i = 0u; i < COUNT && hp; ++i) {
        if (enemies[i].alive && ex_rect_overlap(player.rect, enemies[i].rect)) {
            enemies[i].rect.y = 12;
            --hp;
            ex_board_beep(360u, 100u);
            dirty = 1u;
        }
    }
    finished = !hp || !left;
}

static void app_tick(uint32_t now, uint8_t key, uint8_t pb15, uint8_t repeat)
{
    unsigned i;
    if (key == EX_KEY_9) {
        app_init(now);
        return;
    }
    if (finished) return;
    if (repeat == EX_KEY_LEFT || repeat == EX_KEY_RIGHT) {
        player.rect.x = ex_clamp(player.rect.x + (repeat == EX_KEY_LEFT ? -3 : 3), 0,
                                 EX_W - player.rect.w);
        dirty = 1u;
    }
    if (ex_timer_due(now, &shot_at, 50u)) {
        for (i = 0u; i < COUNT; ++i) {
            if (!shots[i].alive) continue;
            shots[i].rect.y -= 2;
            if (shots[i].rect.y < 9) shots[i].alive = 0u;
            dirty = 1u;
        }
    }
    if (ex_timer_due(now, &enemy_at, 250u)) {
        move_formation();
        dirty = 1u;
    }
    if (hp) {
        if (pb15) shoot();
        resolve_hits();
    } else {
        finished = 1u;
    }
}

static void app_draw(void)
{
    unsigned i;
    ex_gfx_text(0, 0, "SCORE", 1u);
    number_at(26, 0, score);
    ex_gfx_text(54, 0, "HP", 1u);
    number_at(67, 0, hp);
    ex_gfx_line(0, 7, 127, 7, 1u);
    for (i = 0u; i < COUNT; ++i) {
        if (enemies[i].alive)
            ex_gfx_bitmap(enemies[i].rect.x, enemies[i].rect.y, &battle_b, EX_BITMAP_TRANSPARENT);
        if (shots[i].alive) ex_gfx_fillrect(shots[i].rect.x, shots[i].rect.y, 1, 3, 1u);
    }
    ex_gfx_bitmap(player.rect.x, player.rect.y, &battle_a, EX_BITMAP_TRANSPARENT);
    if (finished) ex_gfx_text(45, 38, left ? "GAME OVER" : "WIN", 1u);
    ex_board_7seg((uint16_t)score, 0u);
    ex_board_leds(led_count(hp));
}
