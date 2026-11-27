#include "lab8_board.h"
#include "lab8_notes.h"
#include "NUC100Series.h"
#include "MCU_init.h"

#define MUTE_BELOW 500u
#define MUSIC_ABOVE 4000u
#define SAMPLE_INTERVAL_MS 5u
#define LCD_INTERVAL_MS 75u

/* Pitches and beats are from the course PWM_Music example. 0 is a rest. */
static const uint16_t melody[] = {
    E6, D6_SHARP, E6, D6_SHARP, E6, B5, D6, C6, A5, A5, 0, 0,
    C5, E5, A5, B5, B5, 0, C5, A5, B5, C6, C6, 0,
    E6, D6_SHARP, E6, D6_SHARP, E6, B5, D6, C6, A5, A5, 0, 0,
    C5, E5, A5, B5, B5, 0, E5, C6, B5, A5, A5, 0,
    B5, C6, D6, E6, E6, 0, G5, F6, E6, D6, D6, 0,
    F5, E6, D6, C6, C6, 0, E5, D6, C6, B5, B5, 0
};
#define MELODY_LENGTH (sizeof(melody) / sizeof(melody[0]))

static void show_adc(uint16_t value)
{
    char line[] = "ADC: 0000";

    line[5] = (char)('0' + value / 1000u);
    line[6] = (char)('0' + value / 100u % 10u);
    line[7] = (char)('0' + value / 10u % 10u);
    line[8] = (char)('0' + value % 10u);
    Lab8_Line(1u, line);
}

int main(void)
{
    uint8_t in_music = 0u;
    uint8_t note_index = 0u;
    uint32_t note_started = 0u;
    uint32_t last_sample = 0u;
    uint32_t last_display = 0u;

    Lab8_Init();
    ADC_Open(ADC, ADC_INPUT_MODE, ADC_OPERATION_MODE, ADC_CHANNEL_MASK);
    ADC_POWER_ON(ADC);
    ADC_START_CONV(ADC);
    Lab8_Line(0u, "Lab8-1 VR1");

    for (;;) {
        uint32_t now = Lab8_Millis();
        uint16_t value;

        if ((uint32_t)(now - last_sample) < SAMPLE_INTERVAL_MS
            || !ADC_IS_DATA_VALID(ADC, 7u))
            continue;
        last_sample = now;
        value = (uint16_t)ADC_GET_CONVERSION_DATA(ADC, 7u);

        if (value <= MUSIC_ABOVE) {
            in_music = 0u;
            if (value < MUTE_BELOW) {
                Lab8_Tone(0u);
                Lab8_Line(2u, "Mode: Silent");
            } else {
                /* Raise the requested frequency from C4 (262) to B6 (1976). */
                uint16_t frequency = (uint16_t)(C4 +
                    (uint32_t)(value - MUTE_BELOW) * (B6 - C4)
                    / (MUSIC_ABOVE - MUTE_BELOW));
                Lab8_Tone(frequency);
                Lab8_Line(2u, "Mode: Tone");
            }
        } else {
            if (!in_music) {
                in_music = 1u;
                note_index = 0u;
                note_started = now;
            } else if (note_index < MELODY_LENGTH) {
                uint16_t beat_ms = note_index < 36u ? 250u : 500u;

                if ((uint32_t)(now - note_started) >= beat_ms) {
                    ++note_index;
                    note_started += beat_ms;
                }
            }

            if (note_index < MELODY_LENGTH) {
                Lab8_Tone(melody[note_index]);
                Lab8_Line(2u, "Mode: Fur Elise");
            } else {
                Lab8_Tone(0u);
                Lab8_Line(2u, "Mode: Song end");
            }
        }

        if ((uint32_t)(now - last_display) >= LCD_INTERVAL_MS) {
            last_display = now;
            show_adc(value);
        }
    }
}
