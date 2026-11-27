"""圖片轉 LCD 點陣圖：輸出可直接餵給 lcd_bitmap() 的 C 陣列。

格式與 nuc140_hal.h 的 lcd_bitmap 一致：由上到下、由左到右，每列補齊到整數位元組，
MSB 在左，1 = 亮。
"""
import re

from PIL import Image

LCD_W, LCD_H = 128, 64
PER_LINE = 16                      # 每行最多印幾個位元組


def c_name(name: str) -> str:
    """轉成合法的 C 識別字。"""
    name = re.sub(r"\W", "_", name) or "img"
    return "_" + name if name[0].isdigit() else name


def _target_size(w: int, h: int, width: int | None, height: int | None) -> tuple[int, int]:
    """依 width/height 等比縮放；都沒給就只縮小不放大，最後一律限制在 128x64 內。"""
    if width and height:
        scale = min(width / w, height / h)
    elif width:
        scale = width / w
    elif height:
        scale = height / h
    else:
        scale = min(1.0, LCD_W / w, LCD_H / h)
    scale = min(scale, LCD_W / w, LCD_H / h)
    return max(1, round(w * scale)), max(1, round(h * scale))


def _load_gray(path: str) -> Image.Image:
    img = Image.open(path)
    if img.mode in ("RGBA", "LA") or "transparency" in img.info:
        rgba = img.convert("RGBA")
        bg = Image.new("RGBA", rgba.size, (0, 0, 0, 255))   # 透明處當作黑（不亮）
        img = Image.alpha_composite(bg, rgba)
    return img.convert("L")


def image_to_c(path: str, width: int | None = None, height: int | None = None,
               threshold: int = 128, invert: bool = False,
               name: str = "img") -> tuple[str, int, int]:
    gray = _load_gray(path)
    w, h = _target_size(*gray.size, width, height)
    if (w, h) != gray.size:
        gray = gray.resize((w, h), Image.LANCZOS)

    px = gray.load()
    stride = (w + 7) // 8
    data = bytearray()
    for y in range(h):
        for bx in range(stride):
            b = 0
            for bit in range(8):
                x = bx * 8 + bit
                on = x < w and (px[x, y] >= threshold) != invert
                b = (b << 1) | int(on)
            data.append(b)

    ident = c_name(name)
    macro = ident.upper()
    lines = [f"/* {w}x{h} 單色點陣圖，用法：lcd_bitmap(x, y, {macro}_W, {macro}_H, {ident}); */",
             f"#define {macro}_W {w}",
             f"#define {macro}_H {h}",
             f"static const uint8_t {ident}[] = {{"]
    for i in range(0, len(data), PER_LINE):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in data[i:i + PER_LINE]) + ",")
    lines.append("};")
    return "\n".join(lines) + "\n", w, h
