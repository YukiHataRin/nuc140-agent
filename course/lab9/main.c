#include <string.h>
#include "NUC100Series.h"
#include "SYS_init.h"
#include "Seven_Segment.h"
#include "Scankey.h"
#include "LCD.h"
#include "game.h"

#define RX_QUEUE_SIZE 4u
#define RX_ERRORS (UART_FSR_BIF_Msk | UART_FSR_FEF_Msk | UART_FSR_PEF_Msk | UART_FSR_RX_OVER_IF_Msk)

typedef struct {
    uint8_t candidate;
    uint8_t stable;
    uint32_t changed_at;
} Button;

static volatile uint32_t milliseconds;
static uint8_t secret[GUESS_LENGTH];
static GuessReceiver receiver;
static volatile uint8_t received[RX_QUEUE_SIZE][GUESS_LENGTH];
static volatile uint8_t read_index, write_index;

void SysTick_Handler(void)
{
    static uint8_t position;
    ++milliseconds;
    CloseSevenSegment();
    ShowSevenSegment(3u - position, secret[position] - '0');
    position = (uint8_t)((position + 1u) % GUESS_LENGTH);
}

void UART02_IRQHandler(void)
{
    if ((UART0->FSR & RX_ERRORS) != 0u) {
        UART0->FSR = RX_ERRORS;
        UART0->FCR |= UART_FCR_RFR_Msk;
        receiver.count = 0u;
        return;
    }

    while ((UART0->FSR & UART_FSR_RX_EMPTY_Msk) == 0u) {
        uint8_t byte = UART_READ(UART0);
        if (Game_ReceiveByte(&receiver, byte, milliseconds)) {
            uint8_t next = (uint8_t)((write_index + 1u) % RX_QUEUE_SIZE);
            uint8_t i;
            if (next == read_index)
                continue;
            for (i = 0u; i < GUESS_LENGTH; ++i)
                received[write_index][i] = receiver.bytes[i];
            write_index = next;
        }
    }
}

static uint8_t take_guess(uint8_t guess[GUESS_LENGTH])
{
    uint8_t i;
    if (read_index == write_index)
        return 0u;

    /* Only the main loop removes frames. The ISR never writes this slot. */
    for (i = 0u; i < GUESS_LENGTH; ++i)
        guess[i] = received[read_index][i];
    read_index = (uint8_t)((read_index + 1u) % RX_QUEUE_SIZE);
    return 1u;
}

static uint8_t new_press(Button *button, uint8_t value, uint32_t now)
{
    if (value != button->candidate) {
        button->candidate = value;
        button->changed_at = now;
    } else if (value != button->stable && (uint32_t)(now - button->changed_at) >= 20u) {
        button->stable = value;
        return value;
    }
    return 0u;
}

static void lcd_line(uint8_t row, const char *text)
{
    char padded[17];
    size_t length = strlen(text);
    memset(padded, ' ', 16u);
    memcpy(padded, text, length);
    padded[16] = '\0';
    print_Line((int8_t)row, padded);
}

static uint32_t board_seed(void)
{
    uint32_t seed;
    SYS_UnlockReg();
    FMC_Open();
    seed = FMC_ReadUID(0u);
    seed = seed * 16777619UL ^ FMC_ReadUID(1u);
    seed = seed * 16777619UL ^ FMC_ReadUID(2u);
    FMC_Close();
    SYS_LockReg();
    return seed;
}

int main(void)
{
    Button keypad = {0u, 0u, 0u};
    Button send_button = {0u, 0u, 0u};
    uint8_t guess[GUESS_LENGTH], incoming[GUESS_LENGTH];
    uint8_t count = 0u;
    uint32_t last_scan = 0u;
    char input_line[] = "Input: ----     ";
    char history[3][14] = {{0}};
    char result_line[] = "Rx: ---- 0A0B";

    SYS_Init();
    Game_MakeSecret(board_seed(), secret);
    OpenKeyPad();
    OpenSevenSegment();
    GPIO_SetMode(PB, BIT15, GPIO_MODE_QUASI);
    PB15 = 1;
    init_LCD();
    clear_LCD();
    lcd_line(2u, input_line);

    SysTick_Config(SystemCoreClock / 1000u);
    UART_Open(UART0, 115200u);
    UART_ENABLE_INT(UART0, UART_IER_RDA_IEN_Msk);
    NVIC_EnableIRQ(UART02_IRQn);

    for (;;) {
        uint32_t now = milliseconds;
        if ((uint32_t)(now - last_scan) >= 5u) {
            uint8_t key = new_press(&keypad, ScanKey(), now);
            uint8_t send = new_press(&send_button, PB15 == 0u, now);
            last_scan = now;

            if (key != 0u) {
                if (count == GUESS_LENGTH) {
                    count = 0u;
                    memset(input_line + 7, '-', GUESS_LENGTH);
                }
                guess[count] = (uint8_t)('0' + key);
                input_line[7u + count] = (char)guess[count];
                ++count;
                memcpy(input_line + 12, count == GUESS_LENGTH ? "PB15" : "    ", 4u);
                lcd_line(2u, input_line);
            }

            if (send) {
                if (count != GUESS_LENGTH) {
                    memcpy(input_line + 12, "4?  ", 4u);
                } else if (UART_Write(UART0, guess, GUESS_LENGTH) == GUESS_LENGTH) {
                    memcpy(input_line + 12, "Sent", 4u);
                } else {
                    memcpy(input_line + 12, "Err ", 4u);
                }
                lcd_line(2u, input_line);
            }
        }

        while (take_guess(incoming)) {
            GuessScore score = Game_Score(secret, incoming);
            memcpy(result_line + 4, incoming, GUESS_LENGTH);
            result_line[9] = (char)('0' + score.exact);
            result_line[11] = (char)('0' + score.misplaced);
            memcpy(history[0], history[1], sizeof(history[0]));
            memcpy(history[1], history[2], sizeof(history[1]));
            memcpy(history[2], result_line, sizeof(history[2]));
            lcd_line(0u, history[0]);
            lcd_line(1u, history[1]);
            lcd_line(3u, history[2]);
        }
    }
}
