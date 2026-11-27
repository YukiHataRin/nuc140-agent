#ifndef EXAM_BOARD_CONFIG_H
#define EXAM_BOARD_CONFIG_H
/* Change the raw positions after running the Board_Check target.
 * These are initial guesses based on the keypad's printed number layout,
 * NOT guaranteed for this course's ScanKey() implementation. */
#define EX_RAW_UP     2u
#define EX_RAW_LEFT   4u
#define EX_RAW_CENTER 5u
#define EX_RAW_RIGHT  6u
#define EX_RAW_DOWN   8u
#define EX_RAW_1      1u
#define EX_RAW_3      3u
#define EX_RAW_7      7u
#define EX_RAW_9      9u
/* Set 1 if PB15 is low when pressed (typical pull-up wiring). */
#define EX_PB15_ACTIVE_LOW 1
/* The integrated Keil project gets Timer0, Timer1 and LEDs from lab_support.c. */
#endif
