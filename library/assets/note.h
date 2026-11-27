/* 由 note.bmp 自動轉換：8x8，黑點=1，閾值 128 */
#ifndef ASSET_AUTO_NOTE_H
#define ASSET_AUTO_NOTE_H
static const uint8_t img_note_bits[] = {
    0x3c, 0x7e, 0xff, 0xe7, 0xe7, 0xff, 0x7e, 0x3c,
};
static const ExBitmap img_note = {8u, 8u, img_note_bits};
#endif
