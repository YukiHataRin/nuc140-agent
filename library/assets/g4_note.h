#ifndef ASSET_IMG_NOTE_H
#define ASSET_IMG_NOTE_H
#include "core/exam_gfx.h"

static const uint8_t img_note_bits[] = {
    0x7f, 0x47, 0x47, 0x49, 0x41, 0x41, 0x51, 0x41, 0x7f,
};
typedef char img_note_size_check[(sizeof(img_note_bits) == EX_BITMAP_BYTES(9u, 7u)) ? 1 : -1];
static const ExBitmap img_note = {9u, 7u, img_note_bits};
#define ASSET_IMG_NOTE_X (0)
#define ASSET_IMG_NOTE_Y (0)
#define ASSET_IMG_NOTE_TIP_X (0)
#define ASSET_IMG_NOTE_TIP_Y (0)

#endif
