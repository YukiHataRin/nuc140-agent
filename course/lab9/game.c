#include "game.h"

void Game_MakeSecret(uint32_t seed, uint8_t secret[GUESS_LENGTH])
{
    uint8_t available[] = "123456789";
    uint8_t position;

    if (seed == 0u)
        seed = 1u;
    for (position = 0u; position < GUESS_LENGTH; ++position) {
        uint8_t slot;
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        slot = (uint8_t)(seed % (9u - position));
        secret[position] = available[slot];
        available[slot] = available[8u - position];
    }
}

GuessScore Game_Score(const uint8_t secret[GUESS_LENGTH], const uint8_t guess[GUESS_LENGTH])
{
    GuessScore result = {0u, 0u};
    uint16_t remaining = 0u;
    uint8_t i;

    /* Reserve exact matches before counting digits in other positions. */
    for (i = 0u; i < GUESS_LENGTH; ++i) {
        if (secret[i] == guess[i])
            ++result.exact;
        else
            remaining |= (uint16_t)(1u << (secret[i] - '1'));
    }
    for (i = 0u; i < GUESS_LENGTH; ++i) {
        if (guess[i] >= '1' && guess[i] <= '9' && secret[i] != guess[i]) {
            uint16_t bit = (uint16_t)(1u << (guess[i] - '1'));
            if ((remaining & bit) != 0u) {
                ++result.misplaced;
                remaining &= (uint16_t)~bit;
            }
        }
    }
    return result;
}

uint8_t Game_ReceiveByte(GuessReceiver *rx, uint8_t byte, uint32_t now)
{
    /* A gap separates button presses and lets us drop a truncated guess. */
    if ((uint32_t)(now - rx->last_byte_at) >= 20u)
        rx->count = 0u;
    rx->last_byte_at = now;
    if (byte < '1' || byte > '9') {
        rx->count = 0u;
        return 0u;
    }

    rx->bytes[rx->count++] = byte;
    if (rx->count == GUESS_LENGTH) {
        rx->count = 0u;
        return 1u;
    }
    return 0u;
}
