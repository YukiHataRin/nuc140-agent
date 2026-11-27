"""資源檔位置：一般執行與 PyInstaller 打包後（sys._MEIPASS）都要找得到 data/。"""
import sys
from pathlib import Path


def data_dir() -> Path:
    base = getattr(sys, "_MEIPASS", None)
    if base:
        return Path(base) / "nuc140_agent" / "data"
    return Path(__file__).parent / "data"


def read_data(name: str) -> str:
    return (data_dir() / name).read_text(encoding="utf-8")
