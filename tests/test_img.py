import re

from PIL import Image

from nuc140_agent.img import image_to_c


def decode(text: str, w: int, h: int) -> list[list[int]]:
    """照 nuc140_hal.h 的 lcd_bitmap 規則，把輸出的 C 陣列還原成像素。"""
    body = text[text.index("{", text.index("static const")):]
    data = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", body)]
    stride = (w + 7) // 8
    assert len(data) == stride * h
    return [[(data[j * stride + (i >> 3)] >> (7 - (i & 7))) & 1 for i in range(w)] for j in range(h)]


def make(tmp_path, pixels, mode="L", name="t.png"):
    h, w = len(pixels), len(pixels[0])
    img = Image.new(mode, (w, h))
    for y, row in enumerate(pixels):
        for x, v in enumerate(row):
            img.putpixel((x, y), v)
    p = tmp_path / name
    img.save(p)
    return str(p)


def test_8x2_exact_bytes(tmp_path):
    rows = [[255, 0, 255, 0, 255, 0, 255, 255],
            [0, 0, 0, 0, 255, 255, 255, 255]]
    text, w, h = image_to_c(make(tmp_path, rows))
    assert (w, h) == (8, 2)
    assert "0xAB" in text and "0x0F" in text           # MSB 在左
    assert decode(text, 8, 2) == [[int(v > 0) for v in r] for r in rows]
    assert "#define IMG_W 8" in text and "#define IMG_H 2" in text


def test_width_not_multiple_of_8_is_padded_with_zero(tmp_path):
    rows = [[255] * 10 for _ in range(3)]
    text, w, h = image_to_c(make(tmp_path, rows))
    assert (w, h) == (10, 3)
    got = decode(text, 10, 3)
    assert got == [[1] * 10] * 3
    assert "0xFF, 0xC0" in text                        # 後面 6 個補齊位元必須是 0


def test_threshold_and_invert(tmp_path):
    rows = [[0, 100, 127, 128, 200, 255]]
    path = make(tmp_path, rows)
    assert decode(image_to_c(path, threshold=128)[0], 6, 1) == [[0, 0, 0, 1, 1, 1]]
    assert decode(image_to_c(path, threshold=100)[0], 6, 1) == [[0, 1, 1, 1, 1, 1]]
    assert decode(image_to_c(path, invert=True)[0], 6, 1) == [[1, 1, 1, 0, 0, 0]]


def test_resize_rules(tmp_path):
    big = tmp_path / "big.png"
    Image.new("L", (256, 128), 255).save(big)
    assert image_to_c(str(big))[1:] == (128, 64)                    # 沒指定：縮進 128x64
    assert image_to_c(str(big), width=64)[1:] == (64, 32)           # 只給寬：等比
    assert image_to_c(str(big), height=16)[1:] == (32, 16)          # 只給高：等比
    assert image_to_c(str(big), width=100, height=10)[1:] == (20, 10)   # 兩者：塞進框內
    tall = tmp_path / "tall.png"
    Image.new("L", (50, 200), 255).save(tall)
    assert image_to_c(str(tall))[1:] == (16, 64)
    small = tmp_path / "small.png"
    Image.new("L", (20, 10), 255).save(small)
    assert image_to_c(str(small))[1:] == (20, 10)                   # 不放大
    assert image_to_c(str(small), width=500)[1:] == (128, 64)       # 明確放大也不超過螢幕


def test_name_is_sanitized(tmp_path):
    path = make(tmp_path, [[255] * 8])
    text, _, _ = image_to_c(path, name="my logo")
    assert "static const uint8_t my_logo[]" in text and "MY_LOGO_W" in text
    text, _, _ = image_to_c(path, name="1st")
    assert "_1st[]" in text


def test_transparent_pixels_are_off(tmp_path):
    img = Image.new("RGBA", (8, 1), (255, 255, 255, 0))             # 全透明的白
    img.putpixel((0, 0), (255, 255, 255, 255))
    p = tmp_path / "a.png"
    img.save(p)
    assert decode(image_to_c(str(p))[0], 8, 1) == [[1, 0, 0, 0, 0, 0, 0, 0]]
