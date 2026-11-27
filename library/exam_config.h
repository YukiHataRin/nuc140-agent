/* 板子實測後只改這裡。用 Keil 的 Board_Check 目標確認。 */
#ifndef EXAM_CONFIG_H
#define EXAM_CONFIG_H
/* ScanKey() 原始值 -> 面板數字。若按面板 1 時 Board_Check 顯示 RAW: 3，就把 index 3 改成 1。 */
#define EXAM_KEYMAP {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}
/* 4 顆 LED 實際左右相反時改成 1 */
#define EXAM_LED_REVERSED 0
/* 按鍵消抖毫秒 */
#define EXAM_DEBOUNCE_MS 20
/* 畫面重畫間隔毫秒 */
#define EXAM_FRAME_MS 20
#endif
