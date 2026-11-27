#ifndef LAB9_GAME_H
#define LAB9_GAME_H

#include <stdint.h>

#define GUESS_LENGTH 4u

typedef struct {
    uint8_t exact;
    uint8_t misplaced;
} GuessScore;

typedef struct {
    uint8_t bytes[GUESS_LENGTH];
    uint8_t count;
    uint32_t last_byte_at;
} GuessReceiver;

void Game_MakeSecret(uint32_t seed, uint8_t secret[GUESS_LENGTH]);
GuessScore Game_Score(const uint8_t secret[GUESS_LENGTH], const uint8_t guess[GUESS_LENGTH]);
uint8_t Game_ReceiveByte(GuessReceiver *rx, uint8_t byte, uint32_t now);

#endif
