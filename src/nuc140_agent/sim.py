"""假 HAL 模擬器：把使用者程式連同「假硬體層」編成主機程式實際執行，產出事件軌跡與快照。

流程：build_sim_source() 把 nuc140_hal.h 裡的 `@@HW:<name>` 區塊換成 nuc140_sim.h 的同名
`@@SIM:<name>` 區塊（可攜的繪圖、字型、key_get 等沿用真實 HAL 的原始碼），接上使用者程式與
模擬執行期，再用主機的 C 編譯器編譯、執行；執行期輸出一個 JSON 物件，由 SimResult 解析。
虛擬時間不會真的睡眠，所以幾秒鐘的程式在毫秒內就跑完。

輸出 JSON 的結構：
  events    事件軌跡（依時間排序），每筆 {"t": 毫秒, "type": ...}：
              led {mask}、seg {text}、lcd {hash, lit}（螢幕實際顯示內容變了）、
              lcd_update {rows}、key {key}、warn {msg}。
            總數上限 2000；led／seg／key／warn 優先保留，lcd 與 lcd_update 這類高頻事件有各自的配額，
            超過後只改寫該類最後一筆（保住最後一次的時間），不會把後面的狀態變化擠掉。
  snapshots 指定時間點（以及結束時間）的畫面快照，不受事件上限影響，每筆：
              t、leds（4 位元遮罩）、seg（七段文字，例如 "  12"、"1.5"）、
              lcd（8 個 21 字元的字串，由 5x7 字型還原，無法辨認的格子是 '#'）、
              lcd_lit（亮點數）、lcd_hash（畫面雜湊）、lcd_pending（hal_fb 有尚未 lcd_update 的內容）、
              lcd_bbox（shown 緩衝所有亮點的外框 [x0, y0, x1, y1]，含端點；沒有亮點為 null）、
              lcd_cx／lcd_cy（亮點重心，小數 1 位；沒有亮點為 null）。
            lcd_bbox／lcd_cx／lcd_cy 只看螢幕實際顯示的亮點，文字產生的亮點也算在內。
            lcd_gfx_lit／lcd_gfx_cx／lcd_gfx_cy 與上面相同，但排除「內容能比對成字型字元」的文字格，
            只統計圖形亮點（沒有圖形亮點時 lcd_gfx_lit 為 0、cx／cy 為 null），驗證方塊與動畫用這組。
"""
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

from .paths import read_data

COMPILE_TIMEOUT = 60
STDERR_KEEP = 2000
WALL_IDLE_S = 1.0          # 使用者程式空轉超過這麼多秒（真實時間）：結尾的 for(;;); 視為停在原地，完全沒碰 HAL 的才算卡死

SNAP_OPTIONAL = ("lcd_bbox", "lcd_cx", "lcd_cy", "lcd_gfx_lit", "lcd_gfx_cx", "lcd_gfx_cy")   # 後來新增的快照欄位，舊格式沒有

HW_RE = re.compile(r"/\* @@HW:(\w+) \*/\n.*?/\* @@END \*/\n", re.S)
SIM_RE = re.compile(r"/\* @@SIM:(\w+) \*/\n(.*?)/\* @@END \*/\n", re.S)
INCLUDE_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*[<"]nuc140_hal\.h[>"][ \t]*$', re.M)


class SimUnavailable(Exception):
    """這台機器上找不到主機 C 編譯器，無法執行模擬。"""


def find_host_cc() -> list[str] | None:
    """找主機 C 編譯器：環境變數 NUC140_HOST_CC 優先，再找 cc、gcc、clang、tcc、zig cc。"""
    env = os.environ.get("NUC140_HOST_CC")
    if env and env.strip():
        return shlex.split(env)
    for name in ("cc", "gcc", "clang", "tcc"):
        path = shutil.which(name)
        if path:
            return [path]
    zig = shutil.which("zig")
    if zig:
        return [zig, "cc"]
    return None


def sim_blocks(sim_h: str | None = None) -> dict[str, str]:
    """nuc140_sim.h 裡每個 @@SIM 區塊的內容（不含標記行）。"""
    sim_h = read_data("nuc140_sim.h") if sim_h is None else sim_h
    return {m.group(1): m.group(2) for m in SIM_RE.finditer(sim_h)}


def _build(app_src: str) -> tuple[str, int]:
    """回傳 (模擬用單檔原始碼, 使用者程式第 1 行在其中的行號 - 1)。"""
    blocks = sim_blocks()
    hal = read_data("nuc140_hal.h")

    def swap(m: re.Match) -> str:
        name = m.group(1)
        if name not in blocks:
            raise ValueError(f"nuc140_sim.h 沒有對應 @@HW:{name} 的 @@SIM:{name} 區塊")
        return blocks[name]

    hal_sim = HW_RE.sub(swap, hal)
    if "runtime" not in blocks:
        raise ValueError("nuc140_sim.h 沒有 @@SIM:runtime 區塊")
    # 只清掉 include 那一行的內容、保留換行，使用者程式的行號才不會改變
    app = INCLUDE_RE.sub("", app_src).rstrip("\n")
    # 記錄「是使用者程式第幾行呼叫了 LCD 文字函式」：用巨集在呼叫前先設 sim_cur_line。
    # __LINE__ 是合併檔的行號，要扣掉使用者程式前面的行數（@@OFF@@ 於下面代入），才會等於 app.c 的行號。
    head = (hal_sim.rstrip("\n") + "\n\n#define main sim_user_main\n"
            "#define SIM_USER_LINE_OFFSET @@OFF@@\n"
            "#define SIM_AT (sim_cur_line = __LINE__ - SIM_USER_LINE_OFFSET)\n"
            "#define lcd_text(r, c, s) (SIM_AT, lcd_text((r), (c), (s)))\n"
            "#define lcd_text_px(r, x, s) (SIM_AT, lcd_text_px((r), (x), (s)))\n"
            "#define lcd_printf(r, c, ...) (SIM_AT, lcd_printf((r), (c), __VA_ARGS__))\n")
    head = head.replace("@@OFF@@", str(head.count("\n")))
    text = head + app + "\n\n" + blocks["runtime"]
    return text, head.count("\n")


def build_sim_source(app_src: str) -> str:
    """把真實 HAL 的硬體區塊換成模擬版，接上使用者程式與模擬執行期，回傳可由主機編譯器編譯的單檔。"""
    return _build(app_src)[0]


@dataclass
class SimResult:
    exit: str                      # "ok" | "hang" | "crash" | "compile_error"
    duration_ms: int
    events: list[dict] = field(default_factory=list)
    snapshots: list[dict] = field(default_factory=list)   # 欄位見模組說明；lcd_bbox／lcd_cx／lcd_cy 缺少時補 None
    stderr: str = ""
    compile_error: str | None = None
    # 每個 LCD 文字呼叫（依原始碼行號、列、x 彙整）：{"line","row","x","text"（最後一次內容）,"count","distinct"（不同內容個數）}
    text_writes: list[dict] = field(default_factory=list)

    def snap_at(self, t: int) -> dict | None:
        """取 t（含）之前最近的快照；沒有就回傳 None。"""
        best = None
        for s in self.snapshots:
            if s["t"] <= t and (best is None or s["t"] >= best["t"]):
                best = s
        return best

    def events_of(self, type: str) -> list[dict]:
        return [e for e in self.events if e.get("type") == type]

    @classmethod
    def from_dict(cls, d: dict) -> "SimResult":
        snaps = []
        for s in d.get("snapshots") or []:
            if isinstance(s, dict):
                s = dict(s)
                for k in SNAP_OPTIONAL:                # 舊格式沒有這些欄位：補 None，多出來的未知欄位照單全收
                    s.setdefault(k, None)
            snaps.append(s)
        return cls(
            exit=d.get("exit", "ok"),
            duration_ms=int(d.get("duration_ms", 0)),
            events=list(d.get("events") or []),
            snapshots=snaps,
            stderr=d.get("stderr", ""),
            compile_error=d.get("compile_error"),
            text_writes=list(d.get("text_writes") or []),
        )


def _tail(text: str, limit: int = STDERR_KEEP) -> str:
    text = text.strip()
    return text if len(text) <= limit else "…" + text[-limit:]


def _remap_errors(output: str, offset: int) -> str:
    """把編譯器訊息裡的行號從模擬用單檔換成使用者程式的行號。"""
    def fix(m: re.Match) -> str:
        n = int(m.group(2)) - offset
        return f"{m.group(1)}app.c:{n}:" if n > 0 else f"{m.group(1)}nuc140_hal.h(內建，不要改):"
    return re.sub(r"(^|[\s/])sim\.c:(\d+):", fix, output)


def run_sim(app_src: str, keys=(), duration_ms: int = 5000, snapshots=(), timeout: float = 15,
            cc: list[str] | str | None = None) -> SimResult:
    """編譯並執行使用者程式。keys 是 (毫秒, 鍵號) 的清單，snapshots 是要取快照的毫秒時間點。

    沒有主機編譯器 → raise SimUnavailable；編譯失敗 → exit="compile_error"；
    執行逾時 → exit="hang"；崩潰 → exit="crash"。
    """
    if isinstance(cc, str):
        cc = shlex.split(cc)
    cc = cc or find_host_cc()
    if not cc:
        raise SimUnavailable("找不到主機 C 編譯器（cc／gcc／clang／tcc／zig cc），無法模擬；"
                             "可用環境變數 NUC140_HOST_CC 指定")
    text, offset = _build(app_src)

    args = ["--duration", str(int(duration_ms)), "--wall", f"{min(WALL_IDLE_S, max(0.2, timeout * 0.5)):.3f}"]
    if keys:
        args += ["--keys", ",".join(f"{int(t)}:{int(k)}" for t, k in keys)]
    if snapshots:
        args += ["--snap", ",".join(str(int(t)) for t in snapshots)]

    with tempfile.TemporaryDirectory(prefix="nuc140sim_") as d:
        src = Path(d) / "sim.c"
        exe = Path(d) / ("sim.exe" if os.name == "nt" else "sim")
        src.write_text(text, encoding="utf-8")
        try:
            p = subprocess.run([*cc, "-std=gnu11", "-O0", "-w", "sim.c", "-o", exe.name],
                               cwd=d, capture_output=True, text=True, errors="replace",
                               timeout=COMPILE_TIMEOUT)
        except subprocess.TimeoutExpired:
            return SimResult("compile_error", int(duration_ms), compile_error="主機編譯器執行逾時")
        except OSError as e:
            raise SimUnavailable(f"無法執行主機 C 編譯器 {cc}：{e}") from e
        if p.returncode != 0:
            return SimResult("compile_error", int(duration_ms),
                             compile_error=_tail(_remap_errors(p.stdout + p.stderr, offset), 1500))

        try:
            r = subprocess.run([str(exe), *args], cwd=d, capture_output=True, timeout=timeout)
        except subprocess.TimeoutExpired as e:
            err = _tail((e.stderr or b"").decode("utf-8", "replace"))
            note = f"執行超過 {timeout} 秒仍未結束，已強制終止（程式沒有讓時間前進）"
            return SimResult("hang", int(duration_ms), stderr=f"{err}\n{note}".strip())

    out = r.stdout.decode("utf-8", "replace")
    err = _tail(r.stderr.decode("utf-8", "replace"))
    if r.returncode != 0:
        why = f"被訊號 {-r.returncode} 終止" if r.returncode < 0 else f"結束碼 {r.returncode}"
        return SimResult("crash", int(duration_ms), stderr=f"{err}\n程式崩潰（{why}）".strip())
    try:
        res = SimResult.from_dict(json.loads(out))
    except (ValueError, TypeError, KeyError):
        return SimResult("crash", int(duration_ms),
                         stderr=f"{err}\n模擬器輸出無法解析：{_tail(out, 300)}".strip())
    res.stderr = err
    if res.exit == "hang":
        res.stderr = f"{err}\n程式空轉卡住：從頭到尾沒有呼叫任何會讓時間前進的 HAL 函式".strip()
    return res
