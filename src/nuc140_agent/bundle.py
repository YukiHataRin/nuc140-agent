"""把 HAL 與使用者程式合成一個可直接貼進 Keil 的單檔 main.c。"""
import re
from dataclasses import dataclass

from .paths import read_data

INCLUDE_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*[<"]nuc140_hal\.h[>"][ \t]*$', re.M)
MAIN_RE = re.compile(r"\bint\s+main\s*\(")
SEPARATOR = "\n/* ===================== 使用者程式 ===================== */\n"


@dataclass
class Bundled:
    text: str
    user_line_offset: int      # 使用者程式第 1 行在合併檔中的行號 - 1


def bundle(app_src: str) -> Bundled:
    if not MAIN_RE.search(app_src):
        raise ValueError("程式裡找不到 int main(void)")
    hal = read_data("nuc140_hal.h")
    # 只清掉 include 那一行的內容、保留換行，這樣使用者程式的行號不會改變（錯誤訊息才對得上）
    app = INCLUDE_RE.sub("", app_src).rstrip("\n")
    head = hal.rstrip("\n") + "\n" + SEPARATOR
    offset = head.count("\n")
    return Bundled(head + app + "\n", offset)


def remap_errors(output: str, offset: int) -> str:
    """把編譯器訊息裡的行號從「合併檔」換成「使用者程式」的行號，方便模型對照。"""
    def fix(m: re.Match) -> str:
        n = int(m.group(2)) - offset
        return f"{m.group(1)}app.c:{n}:" if n > 0 else f"{m.group(1)}nuc140_hal.h(內建，不要改):"
    return re.sub(r"(^|[\s/])main\.c:(\d+):", fix, output)
