#include "lab8_board.h"
#include "lab8_notes.h"
#include "Scankey.h"

#define SCAN_INTERVAL_MS 5u
#define DEBOUNCE_MS 20u

static const uint16_t frequencies[] = {0, C4, D4, E4, F4, G4, A4, B4, C5, D5};
static const char *const note_lines[] = {
    "Note: --", "Note: C4", "Note: D4", "Note: E4", "Note: F4",
    "Note: G4", "Note: A4", "Note: B4", "Note: C5", "Note: D5"
};

int main(void)
{
    uint8_t candidate = 0u;
    uint8_t stable = 0u;
    uint32_t changed_at = 0u;
    uint32_t last_scan = 0u;

    Lab8_Init();
    OpenKeyPad();
    Lab8_Line(0u, "Lab8-2 Keyboard");
    Lab8_Line(1u, "Key: -");
    Lab8_Line(2u, note_lines[0]);

    for (;;) {
        uint32_t now = Lab8_Millis();
        uint8_t key;
        char key_line[] = "Key: -";

        if ((uint32_t)(now - last_scan) < SCAN_INTERVAL_MS)
            continue;
        last_scan = now;
        key = ScanKey();

        if (key != candidate) {
            candidate = key;
            changed_at = now;
        } else if (candidate != stable && (uint32_t)(now - changed_at) >= DEBOUNCE_MS) {
            stable = candidate;
            Lab8_Tone(frequencies[stable]);
            if (stable != 0u)
                key_line[5] = (char)('0' + stable);
            Lab8_Line(1u, key_line);
            Lab8_Line(2u, note_lines[stable]);
        }
    }
}
