"""需求驗證：模型只填一份「固定欄位的行為規格」，預期的檢查項目全部由我們的程式推導。

為什麼不讓模型自己寫檢查清單：小模型會憑空想像預期值（例如把倒數想成每秒減 5）、
漏掉關鍵檢查（方塊題只檢查「LCD 有變化」），結果把正確的程式判成失敗。
所以模型只負責「選類型、填參數」，期望值一律由 derive_plan() 依規則算出來。

流程：plan_messages(task) -> 模型輸出 JSON -> parse_spec() 容錯解析 -> derive_plan() 推導 Plan
      -> plan_times() 交給模擬器 -> 模擬結果 SimResult -> evaluate() 回傳失敗訊息（繁體中文）。
"""
import json
import math
import re
from dataclasses import dataclass, field

DEFAULT_DURATION_MS = 3000
MIN_DURATION_MS = 500
MAX_DURATION_MS = 180000          # 模擬器用虛擬時間，長倒數也很快
MAX_KEYS = 12
MAX_CHECKS = 24
LCD_ROWS = 8
LCD_COLS = 21

# 推導檢查用的時間常數（毫秒）
KEY_FIRST_MS = 500                # 第一次按鍵
KEY_GAP_MS = 1000                 # 之後每次按鍵的間隔
AFTER_KEY_MS = 300                # 按鍵後多久做檢查
STATIC_CHECK_MS = 300             # 固定文字的第一次檢查
COUNTER_PRESSES = 3               # counter 按幾次
COUNTDOWN_STEPS = 4               # countdown 逐步檢查幾步
ANIM_DURATION_MS = 12000
MOVE_SAMPLE_MS = 250              # 動畫快照間隔
MAX_SNAPSHOTS = 240               # 單次模擬最多拍幾張（模擬器上限 256）
MOVE_MIN_RANGE_PX = {"horizontal": 30, "vertical": 15}

BEHAVIORS = ("counter", "countdown", "key_display", "animation", "blink", "static", "led_chase", "toggle")
SEG_MODES = ("none", "value")
SHAPES = ("none", "dot", "block", "line")
MOTIONS = ("none", "horizontal", "vertical", "bounce_horizontal", "bounce_vertical")
SHAPE_MIN_LIT = {"dot": 1, "line": 8, "block": 9}
SHAPE_NAME = {"dot": "點", "line": "線", "block": "方塊"}

LCD_TEXT_KINDS = ("lcd_text_contains", "lcd_text_anywhere", "lcd_text_absent", "lcd_text_equals", "lcd_row_number")
SEG_KINDS = ("seg_equals", "seg_not_equals", "seg_in_range")
LED_KINDS = ("led_equals", "led_on", "led_off")
LCD_BLANK_KINDS = ("lcd_blank", "lcd_not_blank", "lcd_lit_at_least")
RANGE_KINDS = ("lcd_changed", "lcd_unchanged", "seg_changed", "seg_unchanged", "led_toggles", "lcd_moves",
               "led_chase")
CHECK_KINDS = LCD_TEXT_KINDS + SEG_KINDS + LED_KINDS + LCD_BLANK_KINDS + RANGE_KINDS
KINDS = CHECK_KINDS               # 舊名稱


# 模型輸出的規格 schema（保持簡單：只用 type/properties/required/enum/items/minimum/maximum/maxItems）。
# 欄位順序有意義：analysis 放最前面，讓模型先想再填。
PLAN_SCHEMA = {
    "type": "object",
    "properties": {
        "analysis": {"type": "string"},
        "behavior": {"type": "string", "enum": list(BEHAVIORS)},
        "trigger_key": {"type": "integer", "minimum": 0, "maximum": 9},
        "seg": {"type": "string", "enum": list(SEG_MODES)},
        "lcd_value_row": {"type": "integer", "minimum": -1, "maximum": LCD_ROWS - 1},
        "lcd_value_template": {"type": "string"},
        "led_toggle": {"type": "integer", "minimum": -1, "maximum": 3},
        "start_value": {"type": "integer", "minimum": 0, "maximum": 9999},
        "step_ms": {"type": "integer", "minimum": 100, "maximum": 10000},
        "end_led_flash": {"type": "boolean"},
        "keys": {"type": "array", "maxItems": 9, "items": {"type": "integer", "minimum": 1, "maximum": 9}},
        "shape": {"type": "string", "enum": list(SHAPES)},
        "motion": {"type": "string", "enum": list(MOTIONS)},
        "down_key": {"type": "integer", "minimum": 0, "maximum": 9},
        "on_text": {"type": "string"},
        "off_text": {"type": "string"},
        "static_texts": {
            "type": "array",
            "maxItems": 6,
            "items": {
                "type": "object",
                "properties": {
                    "row": {"type": "integer", "minimum": 0, "maximum": LCD_ROWS - 1},
                    "text": {"type": "string"},
                },
                "required": ["row", "text"],
            },
        },
    },
    "required": ["analysis", "behavior", "trigger_key", "seg", "lcd_value_row", "lcd_value_template",
                 "led_toggle", "start_value", "step_ms", "end_led_flash", "keys", "shape", "motion",
                 "down_key", "on_text", "off_text", "static_texts"],
}

# 直接塞進 llama-server /v1/chat/completions 的 response_format
PLAN_RESPONSE_FORMAT = {
    "type": "json_schema",
    "json_schema": {"name": "spec", "strict": True, "schema": PLAN_SCHEMA},
}
SPEC_SCHEMA = PLAN_SCHEMA


class PlanError(ValueError):
    """模型輸出無法解析成行為規格。"""


# ---------------------------------------------------------------- 規格與計畫的資料結構

@dataclass
class Spec:
    """模型填的行為規格（已清洗：欄位齊全、數值在範圍內、enum 合法）。"""
    analysis: str = ""
    behavior: str = "static"
    trigger_key: int = 0
    seg: str = "none"
    lcd_value_row: int = -1
    lcd_value_template: str = ""
    led_toggle: int = -1
    start_value: int = 0
    step_ms: int = 1000
    end_led_flash: bool = False
    keys: list[int] = field(default_factory=list)
    shape: str = "none"
    motion: str = "none"
    static_texts: list[dict] = field(default_factory=list)
    down_key: int = 0                                  # 減一的按鍵（0＝沒有）
    on_text: str = ""                                  # toggle：LED 亮時 LCD 要顯示的文字
    off_text: str = ""
    end_texts: list[dict] = field(default_factory=list)    # 倒數到 0 之後才出現的文字（不是模型填的，由 reconcile_spec 從題目抽出）
    value_min: int = -1                                # 加減鍵的數值範圍（-1＝沒限制，由題目抽出）
    value_max: int = -1

    def to_dict(self) -> dict:
        return {
            "analysis": self.analysis, "behavior": self.behavior, "trigger_key": self.trigger_key,
            "seg": self.seg, "lcd_value_row": self.lcd_value_row,
            "lcd_value_template": self.lcd_value_template, "led_toggle": self.led_toggle,
            "start_value": self.start_value, "step_ms": self.step_ms, "end_led_flash": self.end_led_flash,
            "keys": list(self.keys), "shape": self.shape, "motion": self.motion,
            "static_texts": [dict(t) for t in self.static_texts],
            "down_key": self.down_key, "on_text": self.on_text, "off_text": self.off_text,
            "end_texts": [dict(t) for t in self.end_texts],
            "value_min": self.value_min, "value_max": self.value_max,
        }


@dataclass
class Check:
    at_ms: int
    kind: str
    row: int | None = None
    text: str | None = None
    value: str | None = None
    mask: int | None = None
    led: int | None = None
    from_ms: int | None = None
    to_ms: int | None = None
    min_changes: int | None = None
    lo: int | None = None                 # seg_in_range／lcd_row_number 的數值範圍
    hi: int | None = None
    axis: str | None = None               # lcd_moves："horizontal" | "vertical"
    min_range_px: int | None = None
    reverses: bool | None = None
    min_lit: int | None = None
    step_ms: int | None = None            # led_chase：每一步的間隔

    def to_dict(self) -> dict:
        return {k: v for k, v in self.__dict__.items() if v is not None}

    @classmethod
    def from_dict(cls, d: dict) -> "Check":
        names = set(cls.__dataclass_fields__)
        return cls(**{k: v for k, v in d.items() if k in names})


@dataclass
class Plan:
    analysis: str = ""
    duration_ms: int = DEFAULT_DURATION_MS
    keys: list[tuple[int, int]] = field(default_factory=list)     # [(at_ms, key)]，依時間排序
    checks: list[Check] = field(default_factory=list)
    spec: dict | None = None                                      # 模型填的原始規格（清洗後），輸出 plan.json 用
    gaps: list[str] = field(default_factory=list)                 # 題目有要求、但目前沒有任何檢查涵蓋的項目
    adjustments: list[str] = field(default_factory=list)          # 依題目文字修正過模型規格的說明

    def to_dict(self) -> dict:
        d = {
            "analysis": self.analysis,
            "scenario": {"duration_ms": self.duration_ms,
                         "keys": [{"at_ms": t, "key": k} for t, k in self.keys]},
            "checks": [c.to_dict() for c in self.checks],
        }
        if self.spec is not None:
            d = {"analysis": d["analysis"], "spec": self.spec, "scenario": d["scenario"], "checks": d["checks"]}
        if self.gaps:
            d["gaps"] = list(self.gaps)
        if self.adjustments:
            d["adjustments"] = list(self.adjustments)
        return d


# ---------------------------------------------------------------- 解析與清洗

def _to_int(v) -> int | None:
    if isinstance(v, bool):
        return None
    if isinstance(v, int):
        return v
    if isinstance(v, float) and v == v and abs(v) != float("inf"):
        return int(round(v))
    if isinstance(v, str):
        m = re.fullmatch(r"\s*(-?\d+)(?:\.\d+)?\s*", v)
        if m:
            return int(m.group(1))
    return None


def _clamp(v: int, lo: int, hi: int) -> int:
    return max(lo, min(hi, v))


def _to_str(v) -> str | None:
    if isinstance(v, bool) or v is None:
        return None
    if isinstance(v, (str, int, float)):
        s = str(v).strip()
        return s or None
    return None


def _to_bool(v) -> bool:
    if isinstance(v, bool):
        return v
    if isinstance(v, (int, float)):
        return v != 0
    if isinstance(v, str):
        return v.strip().lower() in ("true", "yes", "1", "是")
    return False


def _enum(v, choices: tuple, default: str) -> str:
    if isinstance(v, str):
        s = v.strip().lower()
        if s in choices:
            return s
    return default


def _int_field(raw: dict, name: str, lo: int, hi: int, default: int) -> int:
    v = _to_int(raw.get(name))
    return default if v is None else _clamp(v, lo, hi)


SPEC_KEYS = ("behavior", "trigger_key", "static_texts", "lcd_value_row", "analysis")


def _extract_json_object(text: str) -> dict:
    """抽出文字中第一個能完整解析、且長得像行為規格的 JSON 物件。"""
    if not isinstance(text, str):
        raise PlanError("模型沒有回覆文字")
    decoder = json.JSONDecoder()
    first_dict = None
    pos = text.find("{")
    while pos != -1:
        try:
            obj, end = decoder.raw_decode(text, pos)
        except ValueError:
            pos = text.find("{", pos + 1)
            continue
        if isinstance(obj, dict):
            if any(k in obj for k in SPEC_KEYS):
                return obj
            first_dict = first_dict or obj
        pos = text.find("{", end)
    if first_dict is not None:
        raise PlanError("JSON 物件裡沒有 analysis／behavior 等規格欄位")
    raise PlanError("回覆裡找不到可解析的 JSON 物件")


def _clean_texts(raw) -> list[dict]:
    out: list[dict] = []
    for item in raw if isinstance(raw, list) else []:
        if not isinstance(item, dict):
            continue
        row, text = _to_int(item.get("row")), _to_str(item.get("text"))
        if row is None or text is None:
            continue
        entry = {"row": _clamp(row, 0, LCD_ROWS - 1), "text": text[:LCD_COLS]}
        if entry not in out and len(out) < 6:
            out.append(entry)
    return out


def clean_spec(data: dict) -> Spec:
    """容錯清洗：缺欄位用預設、數值夾範圍、未知 enum 退回預設。"""
    analysis = data.get("analysis")
    analysis = analysis.strip() if isinstance(analysis, str) else ""

    tpl = data.get("lcd_value_template")
    tpl = tpl.strip() if isinstance(tpl, str) else ""
    tpl = re.sub(r"\{\s*n\s*\}", "{n}", tpl, flags=re.I)
    if "{n}" not in tpl or not tpl.isascii():
        tpl = ""   # 沒有 {n} 的樣板沒有意義；含中文等非 ASCII 的樣板 LCD 字型顯示不出來（只有 ASCII），也視同沒指定

    keys: list[int] = []
    raw_keys = data.get("keys")
    for k in raw_keys if isinstance(raw_keys, list) else []:
        n = _to_int(k)
        if n is not None and 1 <= n <= 9 and len(keys) < 9:
            keys.append(n)                             # 0 或超出 1~9 的不是有效按鍵，直接丟掉

    texts: list[dict] = []
    raw_texts = data.get("static_texts")
    for item in raw_texts if isinstance(raw_texts, list) else []:
        if not isinstance(item, dict):
            continue
        row, text = _to_int(item.get("row")), _to_str(item.get("text"))
        if row is None or text is None:
            continue
        entry = {"row": _clamp(row, 0, LCD_ROWS - 1), "text": text[:LCD_COLS]}
        if entry not in texts and len(texts) < 6:
            texts.append(entry)

    return Spec(
        analysis=analysis,
        behavior=_enum(data.get("behavior"), BEHAVIORS, "static"),
        trigger_key=_int_field(data, "trigger_key", 0, 9, 0),
        seg=_enum(data.get("seg"), SEG_MODES, "none"),
        lcd_value_row=_int_field(data, "lcd_value_row", -1, LCD_ROWS - 1, -1),
        lcd_value_template=tpl,
        led_toggle=_int_field(data, "led_toggle", -1, 3, -1),
        start_value=_int_field(data, "start_value", 0, 9999, 0),
        step_ms=_int_field(data, "step_ms", 100, 10000, 1000),
        end_led_flash=_to_bool(data.get("end_led_flash")),
        keys=keys,
        shape=_enum(data.get("shape"), SHAPES, "none"),
        motion=_enum(data.get("motion"), MOTIONS, "none"),
        static_texts=texts,
        down_key=_int_field(data, "down_key", 0, 9, 0),
        on_text=(_to_str(data.get("on_text")) or "")[:LCD_COLS],
        off_text=(_to_str(data.get("off_text")) or "")[:LCD_COLS],
        end_texts=_clean_texts(data.get("end_texts")),
        value_min=_int_field(data, "value_min", -1, 9999, -1),
        value_max=_int_field(data, "value_max", -1, 9999, -1),
    )


def parse_spec(text: str) -> Spec:
    """把模型輸出解析並清洗成 Spec；無法解析就丟 PlanError。"""
    return clean_spec(_extract_json_object(text))


# ---------------------------------------------------------------- 由規格推導檢查

def _sig(c: Check):
    return tuple(sorted(c.to_dict().items()))


def _lcd_value_check(s: Spec, at: int, lo: int, hi: int) -> Check | None:
    """LCD 數值列的檢查：有樣板就比對樣板，否則該列只能有一個整數。"""
    if s.lcd_value_row < 0:
        return None
    if s.lcd_value_template and lo == hi:
        return Check(at_ms=at, kind="lcd_text_equals", row=s.lcd_value_row,
                     text=s.lcd_value_template.replace("{n}", str(lo)))
    return Check(at_ms=at, kind="lcd_row_number", row=s.lcd_value_row, lo=lo, hi=hi,
                 text=s.lcd_value_template or None)


def _exact_value_checks(s: Spec, at: int, value: int) -> list[Check]:
    out: list[Check] = []
    if s.seg == "value":
        out.append(Check(at_ms=at, kind="seg_equals", value=str(value)))
    c = _lcd_value_check(s, at, value, value)
    if c:
        out.append(c)
    return out


def _range_value_checks(s: Spec, at: int, lo: int, hi: int) -> list[Check]:
    out: list[Check] = []
    if s.seg == "value":
        out.append(Check(at_ms=at, kind="seg_in_range", lo=lo, hi=hi))
    c = _lcd_value_check(s, at, lo, hi)
    if c:
        out.append(c)
    return out


def _derive_updown(s: Spec):
    """加鍵＋減鍵：（有下限且從下限開始時，先按減鍵確認不會低於下限）加、加、加、減。"""
    seq: list[tuple[int, int]] = []                    # (按鍵, 按完預期的數值)
    v = s.start_value
    if s.value_min >= 0 and v <= s.value_min:
        seq.append((s.down_key, s.value_min))
        v = s.value_min
    for _ in range(3):
        v += 1
        seq.append((s.trigger_key, v))
    v -= 1
    seq.append((s.down_key, v))
    keys = [(KEY_FIRST_MS + i * KEY_GAP_MS, k) for i, (k, _) in enumerate(seq)]
    checks: list[Check] = []
    for (t, _), (_, val) in zip(keys, seq):
        checks += _exact_value_checks(s, t + AFTER_KEY_MS, val)
    return keys, keys[-1][0] + 1500, checks


def _derive_counter(s: Spec):
    if s.trigger_key > 0 and s.down_key > 0 and s.down_key != s.trigger_key:
        return _derive_updown(s)
    n = COUNTER_PRESSES
    if s.trigger_key > 0:
        press = [KEY_FIRST_MS + i * KEY_GAP_MS for i in range(n)]
        keys = [(t, s.trigger_key) for t in press]
        times = [t + AFTER_KEY_MS for t in press]
        duration = press[-1] + 1500
    else:                                              # 沒有按鍵：依 step_ms 自動遞增
        off = min(AFTER_KEY_MS, s.step_ms // 2)
        keys = []
        times = [(i + 1) * s.step_ms + off for i in range(n)]
        duration = n * s.step_ms + 1000
    checks: list[Check] = []
    for i, t in enumerate(times, 1):
        checks += _exact_value_checks(s, t, s.start_value + i)
        if s.led_toggle >= 0:
            checks.append(Check(at_ms=t, kind="led_on" if i % 2 else "led_off", led=s.led_toggle))
    return keys, duration, checks


def _derive_countdown(s: Spec):
    step, start = s.step_ms, s.start_value
    off = min(AFTER_KEY_MS, step // 2)
    checks: list[Check] = []
    keys: list[tuple[int, int]] = []
    kt = 0
    if s.trigger_key > 0:
        kt = KEY_FIRST_MS
        keys = [(kt, s.trigger_key)]
        if s.seg == "value":                           # 按鍵前不應該已經開始倒數
            checks.append(Check(at_ms=450, kind="seg_unchanged", from_ms=100, to_ms=450))
        elif s.lcd_value_row >= 0:
            checks.append(Check(at_ms=450, kind="lcd_unchanged", from_ms=100, to_ms=450))
    full = kt + start * step + 6500
    truncated = full > MAX_DURATION_MS
    for k in range(1, min(COUNTDOWN_STEPS, start) + 1):
        checks += _range_value_checks(s, kt + k * step + off, max(0, start - k - 1), start - k)
    if truncated:
        duration = min(MAX_DURATION_MS, kt + COUNTDOWN_STEPS * step + 1500)
    else:
        duration = full
        checks += _range_value_checks(s, kt + start * step + 1500, 0, 0)
        for t in s.end_texts:                          # 倒數結束才出現的文字：之前不該有、到 0 之後要有
            if start >= 2:
                checks.append(Check(at_ms=kt + step + off, kind="lcd_text_absent", text=t["text"]))
            checks.append(Check(at_ms=kt + start * step + 1500, kind="lcd_text_contains",
                                row=t["row"], text=t["text"]))
        if s.end_led_flash:
            zero = kt + start * step
            # 「閃爍」要重複亮滅：5 秒內 LED 至少變化 3 次（亮、滅、再亮）；只亮一下或亮了不滅都不算
            checks.append(Check(at_ms=zero + 5000, kind="led_toggles", from_ms=zero, to_ms=zero + 5000,
                                min_changes=3))
    return keys, duration, checks


def _derive_key_display(s: Spec):
    ks = s.keys or [1, 2, 3]
    keys = [(KEY_FIRST_MS + i * KEY_GAP_MS, k) for i, k in enumerate(ks)]
    checks: list[Check] = []
    for t, k in keys:
        checks += _exact_value_checks(s, t + AFTER_KEY_MS, k)
    return keys, keys[-1][0] + 1500, checks


def _derive_animation(s: Spec):
    keys, base = ([(KEY_FIRST_MS, s.trigger_key)], KEY_FIRST_MS) if s.trigger_key > 0 else ([], 0)
    duration = min(MAX_DURATION_MS, base + ANIM_DURATION_MS)
    checks: list[Check] = []
    if s.shape != "none":
        checks.append(Check(at_ms=base + 500, kind="lcd_lit_at_least", min_lit=SHAPE_MIN_LIT[s.shape],
                            text=SHAPE_NAME[s.shape]))
    if s.motion != "none":
        a, b = base + 1000, duration - 500
        checks.append(Check(at_ms=b, kind="lcd_changed", from_ms=a, to_ms=b))
        axis = "vertical" if s.motion in ("vertical", "bounce_vertical") else "horizontal"
        checks.append(Check(at_ms=b, kind="lcd_moves", from_ms=a, to_ms=b, axis=axis,
                            min_range_px=MOVE_MIN_RANGE_PX[axis],
                            reverses=s.motion in ("bounce_horizontal", "bounce_vertical")))
    return keys, duration, checks


def _derive_blink(s: Spec):
    keys, base = ([(KEY_FIRST_MS, s.trigger_key)], KEY_FIRST_MS) if s.trigger_key > 0 else ([], 0)
    a, b = base + 1000, base + 5000
    checks: list[Check] = []
    if s.led_toggle >= 0:
        checks.append(Check(at_ms=b, kind="led_toggles", from_ms=a, to_ms=b, min_changes=4))
    elif s.shape != "none":
        checks.append(Check(at_ms=b, kind="lcd_changed", from_ms=a, to_ms=b))
    return keys, base + 5500, checks


def _derive_static(s: Spec):
    if s.trigger_key > 0:
        return [(KEY_FIRST_MS, s.trigger_key)], KEY_FIRST_MS + 1500, []
    return [], 1000, []


CHASE_WINDOW_MAX_MS = 6000


def _derive_led_chase(s: Spec):
    """跑馬燈：LED 依序亮，每 step_ms 換一顆。看 LED 事件：換了幾次、用到幾顆、間隔是否接近 step_ms。"""
    keys, base = ([(KEY_FIRST_MS, s.trigger_key)], KEY_FIRST_MS) if s.trigger_key > 0 else ([], 0)
    step = s.step_ms
    window = min(CHASE_WINDOW_MAX_MS, max(4 * step, 2500))
    a, b = base + 200, base + 200 + window
    changes = max(3, min(window // step - 2, 12))
    checks = [Check(at_ms=b, kind="led_chase", from_ms=a, to_ms=b, min_changes=changes, step_ms=step)]
    return keys, b + 500, checks


def _derive_toggle(s: Spec):
    """按鍵切換 LED：奇數次按下 LED 亮、偶數次滅；有指定 LCD 文字就要跟 LED 狀態一致。"""
    if s.trigger_key <= 0:
        return [], 1000, []
    keys = [(KEY_FIRST_MS + i * KEY_GAP_MS, s.trigger_key) for i in range(3)]
    checks: list[Check] = []
    for i, (t, _) in enumerate(keys, 1):
        at = t + AFTER_KEY_MS
        on = i % 2 == 1
        if s.led_toggle >= 0:
            checks.append(Check(at_ms=at, kind="led_on" if on else "led_off", led=s.led_toggle))
        text = s.on_text if on else s.off_text
        if text:
            if s.lcd_value_row >= 0:                   # 整行比對：短字蓋在長字上留下的殘字（「LED1 ONFOFF」）也要抓到
                checks.append(Check(at_ms=at, kind="lcd_text_equals", row=s.lcd_value_row, text=text))
            else:
                checks.append(Check(at_ms=at, kind="lcd_text_anywhere", text=text))
    return keys, keys[-1][0] + 1500, checks


_DERIVE = {
    "counter": _derive_counter, "countdown": _derive_countdown, "key_display": _derive_key_display,
    "animation": _derive_animation, "blink": _derive_blink, "static": _derive_static,
    "led_chase": _derive_led_chase, "toggle": _derive_toggle,
}


def derive_plan(spec: "Spec | dict") -> Plan:
    """由行為規格推導 scenario 與檢查項目。預期值全部在這裡算，不靠模型。"""
    s = spec if isinstance(spec, Spec) else clean_spec(spec if isinstance(spec, dict) else {})
    keys, duration, checks = _DERIVE[s.behavior](s)

    # 固定文字：開機後檢查一次；有按鍵就在最後一次按鍵之後再檢查一次
    statics = [Check(at_ms=STATIC_CHECK_MS, kind="lcd_text_contains", row=t["row"], text=t["text"])
               for t in s.static_texts]
    rechecks: list[Check] = []
    if keys:
        last = keys[-1][0] + AFTER_KEY_MS
        rechecks = [Check(at_ms=last, kind="lcd_text_contains", row=t["row"], text=t["text"])
                    for t in s.static_texts]
    duration = _clamp(max([duration] + [c.at_ms + 200 for c in statics + rechecks]),
                      MIN_DURATION_MS, MAX_DURATION_MS)

    def finish(items: list[Check]) -> list[Check]:
        seen: set = set()
        out = []
        for c in sorted(items, key=lambda c: c.at_ms):             # 穩定排序，同時間保持產生順序
            if _sig(c) in seen:
                continue
            seen.add(_sig(c))
            out.append(c)
        return out

    all_checks = finish(statics + checks + rechecks)
    if len(all_checks) > MAX_CHECKS:                               # 太多：先丟掉固定文字的重複檢查
        all_checks = finish(statics + checks)
    return Plan(analysis=s.analysis, duration_ms=duration, keys=keys,
                checks=all_checks[:MAX_CHECKS], spec=s.to_dict())


def plan_times(plan: Plan) -> tuple[list[tuple[int, int]], int, list[int]]:
    """給模擬器用：(按鍵清單, 模擬長度 ms, 需要拍快照的時間點)。動畫的 lcd_moves 會依間隔拍密集快照。"""
    base: set[int] = set()
    moves: list[Check] = []
    for c in plan.checks:
        if c.kind in ("led_toggles", "led_chase"):
            continue                                       # 用事件計數，不需要快照
        if c.kind == "lcd_moves":
            moves.append(c)
            base.update((c.from_ms, c.to_ms))
        elif c.kind in RANGE_KINDS:
            base.update((c.from_ms, c.to_ms))
        else:
            base.add(c.at_ms)
    times = set(base)
    for c in moves:
        span = max(1, c.to_ms - c.from_ms)
        room = max(2, MAX_SNAPSHOTS - len(base))
        step = max(MOVE_SAMPLE_MS, math.ceil(span / (room - 1)))   # 長時間就拉大間隔，不超過快照上限
        times.update(range(c.from_ms, c.to_ms + 1, step))
        times.add(c.to_ms)
    return list(plan.keys), plan.duration_ms, sorted(times)


# ---------------------------------------------------------------- 依題目文字修正規格、找出沒被涵蓋的需求

_CN_NUM = {"一": 1, "二": 2, "兩": 2, "三": 3, "四": 4, "五": 5, "六": 6, "七": 7, "八": 8, "九": 9}
_ROW = r"第\s*([一二兩三四五六七八九1-8])\s*行"
_TEXT = r"[A-Za-z0-9][A-Za-z0-9 :!.\-]*[A-Za-z0-9!.:]|[A-Za-z0-9]"
_STATIC_RE = re.compile(_ROW + r"\s*(?:固定)?(?:顯示|寫上?|印出)\s*[「\"']?(" + _TEXT + ")")
_END_MARK_RE = re.compile(r"到\s*(?:0|零)\s*時|時間到|倒數(?:結束|完畢|完成)|結束(?:時|後)|歸零|計時結束")
_CLAUSE_SPLIT_RE = re.compile(r"[，,。；;\n]")


def _row_of(token: str) -> int:
    return (_CN_NUM[token] if token in _CN_NUM else int(token)) - 1


def _extract_texts(task: str) -> tuple[list[dict], list[dict]]:
    """從題目抽出「第 N 行顯示 XXX」。回傳 (一般固定文字, 倒數結束後才出現的文字)。只認 ASCII 文字（LCD 字型沒有中文）。"""
    plain: list[dict] = []
    ending: list[dict] = []
    for clause in _CLAUSE_SPLIT_RE.split(task):
        m = _STATIC_RE.search(clause)
        if not m:
            continue
        item = {"row": _row_of(m.group(1)), "text": m.group(2).strip()[:LCD_COLS]}
        if re.match(r"\s*(?:或|/|、)\s*[A-Za-z0-9]", clause[m.end():]):
            continue                                           # 「A 或 B」兩種文字：交給 toggle 規則處理
        (ending if _END_MARK_RE.search(clause) else plain).append(item)
    return plain, ending


def _step_ms_of(task: str) -> int | None:
    m = re.search(r"每\s*(\d+(?:\.\d+)?)\s*(毫秒|ms|秒)", task, re.I)
    if not m:
        return None
    v = float(m.group(1)) * (1 if m.group(2) != "秒" else 1000)
    return _clamp(int(round(v)), 100, 10000)


def _key_of(task: str, after: str = "") -> int | None:
    m = re.search(after + r"按(?:一下)?\s*(?:按鍵|鍵)\s*([1-9])", task)
    return int(m.group(1)) if m else None


def reconcile_spec(task: str, spec: Spec) -> tuple[Spec, list[str]]:
    """用題目文字修正模型填錯的規格欄位（小模型常把「上下」填成水平、漏掉 LED／文字）。

    只在題目有非常明確的字眼時才改；每一項修正都回傳一句說明，顯示給使用者看。
    """
    s = Spec(**{k: (list(v) if isinstance(v, list) else v) for k, v in spec.__dict__.items()})
    notes: list[str] = []
    t = task

    # --- 跑馬燈：LED 依序輪流亮
    if re.search(r"跑馬燈|流水燈|依序(?:點)?亮|輪流亮|依序點亮", t) and re.search(r"LED|燈", t, re.I) \
            and s.behavior != "led_chase":
        s.behavior, s.seg, s.shape, s.motion = "led_chase", "none", "none", "none"
        s.lcd_value_row, s.lcd_value_template, s.led_toggle = -1, "", -1
        s.trigger_key = _key_of(t) or 0
        s.step_ms = _step_ms_of(t) or s.step_ms
        notes.append("題目是 LED 跑馬燈，規格改為 led_chase（檢查 LED 依序輪流亮）")
    elif s.behavior == "led_chase" and _step_ms_of(t):
        s.step_ms = _step_ms_of(t)

    # --- 按鍵切換 LED，LCD 顯示「XXX ON 或 XXX OFF」
    m = re.search(r"([A-Za-z0-9]+(?: [A-Za-z0-9]+)*?\s+ON)\s*(?:或|/|、)\s*([A-Za-z0-9]+(?: [A-Za-z0-9]+)*?\s+OFF)", t, re.I)
    led = re.search(r"LED\s*([0-3])", t, re.I)
    if m and led and "切換" in t:
        s.behavior, s.seg, s.shape, s.motion = "toggle", "none", "none", "none"
        s.on_text, s.off_text = m.group(1).strip(), m.group(2).strip()
        s.led_toggle = int(led.group(1))
        s.trigger_key = _key_of(t) or s.trigger_key or 1
        row = re.search(r"LCD\s*" + _ROW, t, re.I)
        s.lcd_value_row = _row_of(row.group(1)) if row else -1
        s.lcd_value_template = ""
        notes.append(f"題目是按鍵切換 LED{s.led_toggle} 並在 LCD 顯示「{s.on_text}／{s.off_text}」，規格改為 toggle")

    # --- 加鍵與減鍵
    up = re.search(r"按鍵\s*([1-9])\s*(?:是|為|=|：|:)?\s*(?:加|\+|增加)", t)
    down = re.search(r"按鍵\s*([1-9])\s*(?:是|為|=|：|:)?\s*(?:減|-|減少)", t)
    if up and down and up.group(1) != down.group(1):
        s.behavior, s.trigger_key, s.down_key = "counter", int(up.group(1)), int(down.group(1))
        s.lcd_value_row, s.lcd_value_template, s.led_toggle = -1, "", -1
        if re.search(r"七段", t):
            s.seg = "value"
        rng = re.search(r"(\d+)\s*(?:到|~|～|至|-)\s*(\d+)", t)
        if rng and int(rng.group(1)) < int(rng.group(2)):
            s.value_min, s.value_max = int(rng.group(1)), int(rng.group(2))
            s.start_value = s.value_min
        else:
            s.start_value = 0
        notes.append(f"題目有加鍵（按鍵 {s.trigger_key}）與減鍵（按鍵 {s.down_key}），規格改為雙鍵計數")

    # --- 動畫方向
    has_ud = bool(re.search(r"上下|垂直|縱向", t))
    has_lr = bool(re.search(r"左右|水平|橫向", t))
    bounce = bool(re.search(r"來回|彈|反向|碰到", t))
    if s.behavior in ("animation", "blink") or s.motion != "none":
        want = None
        if has_ud and not has_lr:
            want = "bounce_vertical" if bounce else "vertical"
        elif has_lr and not has_ud and s.motion in ("vertical", "bounce_vertical"):
            want = "bounce_horizontal" if bounce else "horizontal"
        if want and s.motion != want:
            notes.append(f"題目的移動方向與規格不同，motion 由 {s.motion} 改為 {want}")
            s.motion = want
            if s.behavior != "animation":
                s.behavior = "animation"
        if s.behavior == "animation" and s.shape == "none" and re.search(r"方塊|方形|方格", t):
            s.shape = "block"
            notes.append("題目有方塊，shape 改為 block")

    # --- 固定文字：以題目為準；倒數結束才出現的文字另外處理
    plain, ending = _extract_texts(t)
    if s.behavior == "toggle":
        plain = [p for p in plain if p["text"].lower() not in (s.on_text.lower(), s.off_text.lower())]
    if ending and s.behavior != "countdown":
        ending = []                                            # 只有倒數題支援「結束才出現」；其他情況留給涵蓋檢查提醒
    ends_lower = {e["text"].lower() for e in ending}
    kept = [x for x in s.static_texts if x["text"].lower() not in ends_lower]
    if len(kept) != len(s.static_texts):
        notes.append("倒數結束才出現的文字不是固定文字，已從固定文字移除，改成「到 0 才要出現」")
    for p in plain:
        same_text = [x for x in kept if x["text"].lower() == p["text"].lower() and x["row"] != p["row"]]
        same_row = [x for x in kept if x["row"] == p["row"] and x["text"].lower() != p["text"].lower()]
        for x in same_text + same_row:
            kept.remove(x)
        if p not in kept:
            kept.append(p)
            if same_text or same_row or not any(x["text"].lower() == p["text"].lower() for x in spec.static_texts):
                notes.append(f"依題目補上第 {p['row'] + 1} 行固定文字「{p['text']}」")
    s.static_texts = kept[:6]
    if ending:
        s.end_texts = ending[:6]
        notes.append("倒數到 0 之後第 " + "、".join(str(e["row"] + 1) for e in ending) + " 行才顯示：" +
                     "、".join(f"「{e['text']}」" for e in ending))
    return s, notes


_UNSUPPORTED = (("蜂鳴|buzzer|喇叭|PB15|ADC|UART|I2C|PWM", "題目用到蜂鳴器／PB15／ADC／UART 等，HAL 目前沒有支援，這部分沒有被驗證"),)


def coverage_gaps(task: str, plan: Plan) -> list[str]:
    """題目有要求、但目前所有檢查都沒涵蓋的項目（通過驗證也不代表這些是對的）。"""
    sp = plan.spec or {}
    kinds = {c.kind for c in plan.checks}
    gaps: list[str] = []
    if re.search(r"LED|燈", task, re.I) and not kinds & {"led_on", "led_off", "led_equals", "led_toggles", "led_chase"}:
        gaps.append("題目提到 LED，但沒有任何 LED 檢查")
    if re.search(r"七段", task) and not (kinds & set(SEG_KINDS) or "seg_changed" in kinds):
        gaps.append("題目提到七段顯示器，但沒有任何七段檢查")
    covered = " ".join(
        [str(c.text or "") for c in plan.checks] + [str(sp.get("lcd_value_template") or "")]
        + [x.get("text", "") for x in (sp.get("static_texts") or []) + (sp.get("end_texts") or [])]
        + [str(sp.get("on_text") or ""), str(sp.get("off_text") or "")]).lower()
    for m in re.finditer(r"[A-Z][A-Z0-9]*(?: [A-Z0-9]+)*", task):
        word = m.group(0).strip()
        if len(word) >= 4 and word.lower() not in covered and not re.fullmatch(r"LED\d?|LCD", word):
            gaps.append(f"題目要求的文字「{word}」沒有被檢查")
    if re.search(r"回到|重新開始|歸零|重頭|循環", task) and sp.get("behavior") != "countdown":
        gaps.append("題目有「到上限後回到起點／重新開始」的要求，這部分沒有被檢查")
    for pat, msg in _UNSUPPORTED:
        if re.search(pat, task, re.I):
            gaps.append(msg)
    out: list[str] = []
    for g in gaps:
        if g not in out:
            out.append(g)
    return out


# ---------------------------------------------------------------- 顯示用文字

def _blank(s: str) -> str:
    return s if s else "（空白）"


def _rng(lo: int, hi: int) -> str:
    return str(lo) if lo == hi else f"{lo}~{hi}"


def describe_check(c: Check) -> str:
    """一行摘要，給終端機與日誌看。"""
    k = c.kind
    when = f"{c.from_ms}~{c.to_ms}ms" if k in RANGE_KINDS else f"{c.at_ms}ms"
    axis_name = "水平" if c.axis == "horizontal" else "垂直"

    def number_row() -> str:
        base = f"LCD 第 {c.row + 1} 行只含數字 {_rng(c.lo, c.hi)}"
        return f"LCD 第 {c.row + 1} 行符合「{c.text}」且數字為 {_rng(c.lo, c.hi)}" if c.text else base

    what = {
        "lcd_text_contains": lambda: f"LCD 第 {c.row + 1} 行包含「{c.text}」",
        "lcd_text_anywhere": lambda: f"LCD 任一行包含「{c.text}」",
        "lcd_text_absent": lambda: f"LCD 不含「{c.text}」",
        "lcd_text_equals": lambda: f"LCD 第 {c.row + 1} 行內容為「{c.text}」",
        "lcd_row_number": number_row,
        "seg_equals": lambda: f"七段顯示 {c.value}",
        "seg_not_equals": lambda: f"七段不顯示 {c.value}",
        "seg_in_range": lambda: (f"七段顯示 {c.lo}" if c.lo == c.hi else f"七段顯示在 {c.lo}~{c.hi} 之間"),
        "led_equals": lambda: f"LED 為 {led_desc(c.mask)}",
        "led_on": lambda: f"LED{c.led} 亮",
        "led_off": lambda: f"LED{c.led} 滅",
        "lcd_blank": lambda: "LCD 全空白",
        "lcd_not_blank": lambda: "LCD 有內容",
        "lcd_lit_at_least": lambda: f"LCD 至少 {c.min_lit} 個亮點" + (f"（{c.text}）" if c.text else ""),
        "lcd_changed": lambda: "LCD 內容有變化",
        "lcd_unchanged": lambda: "LCD 內容不變",
        "seg_changed": lambda: "七段顯示有變化",
        "seg_unchanged": lambda: "七段顯示保持不變",
        "led_toggles": lambda: f"LED 至少變化 {c.min_changes} 次",
        "led_chase": lambda: f"LED 依序輪流亮（至少換 {c.min_changes} 次、用到 3 顆以上、每約 {c.step_ms}ms 換一顆）",
        "lcd_moves": lambda: (f"亮點在{axis_name}方向{'來回' if c.reverses else ''}移動"
                              f"（範圍至少 {c.min_range_px}px{' 並轉向' if c.reverses else ''}）"),
    }[k]()
    return f"{when}：{what}"


def spec_highlights(spec: dict | None) -> str:
    """規格重點，一行。"""
    if not spec:
        return "（沒有規格）"
    b = spec.get("behavior", "static")
    parts = [f"behavior={b}", f"trigger_key={spec.get('trigger_key', 0)}"]
    if b in ("counter", "countdown", "key_display"):
        if spec.get("seg") == "value":
            parts.append("七段顯示數值")
        if spec.get("lcd_value_row", -1) >= 0:
            tpl = spec.get("lcd_value_template") or ""
            parts.append(f"LCD 第 {spec['lcd_value_row'] + 1} 行顯示數值" + (f"（樣板「{tpl}」）" if tpl else ""))
    if b == "countdown":
        parts.append(f"start_value={spec.get('start_value')}")
        parts.append(f"step_ms={spec.get('step_ms')}")
        if spec.get("end_led_flash"):
            parts.append("結束 LED 閃爍")
    if b == "counter" and spec.get("trigger_key", 0) == 0:
        parts.append(f"step_ms={spec.get('step_ms')}")
    if b == "counter" and spec.get("down_key", 0) > 0:
        parts.append(f"減一鍵={spec['down_key']}")
        if spec.get("value_min", -1) >= 0 or spec.get("value_max", -1) >= 0:
            parts.append(f"範圍 {spec.get('value_min', -1)}~{spec.get('value_max', -1)}")
    if b == "led_chase":
        parts.append(f"LED 輪流亮、step_ms={spec.get('step_ms')}")
    if b == "toggle":
        parts.append(f"LED{spec.get('led_toggle')} 切換")
        if spec.get("on_text") or spec.get("off_text"):
            parts.append(f"LCD 第 {spec.get('lcd_value_row', -1) + 1} 行顯示「{spec.get('on_text')}」／「{spec.get('off_text')}」")
    for t in spec.get("end_texts") or []:
        parts.append(f"倒數結束後第 {t['row'] + 1} 行顯示「{t['text']}」")
    if b in ("counter", "blink") and spec.get("led_toggle", -1) >= 0:
        parts.append(f"LED{spec['led_toggle']}")
    if b == "key_display" and spec.get("keys"):
        parts.append("keys=" + ",".join(map(str, spec["keys"])))
    if b in ("animation", "blink") and spec.get("shape", "none") != "none":
        parts.append(f"shape={spec['shape']}")
    if b == "animation" and spec.get("motion", "none") != "none":
        parts.append(f"motion={spec['motion']}")
    for t in spec.get("static_texts") or []:
        parts.append(f"第 {t['row'] + 1} 行固定文字「{t['text']}」")
    return "、".join(parts)


def plan_summary_lines(plan: Plan) -> list[str]:
    lines = [f"需求分析：{plan.analysis or '（無）'}"]
    if plan.spec:
        lines.append(f"行為規格：{spec_highlights(plan.spec)}")
    if plan.keys:
        lines.append("模擬按鍵：" + "、".join(f"{t}ms 按 {k}" for t, k in plan.keys))
    lines.append(f"模擬長度：{plan.duration_ms}ms，檢查 {len(plan.checks)} 項")
    lines += [f"  {i}. {describe_check(c)}" for i, c in enumerate(plan.checks, 1)]
    return lines


def plan_dict_summary_lines(plan: dict) -> list[str]:
    """給 cli 用：由 plan.json 的內容（Plan.to_dict()）重建摘要。"""
    scen = plan.get("scenario") or {}
    p = Plan(analysis=plan.get("analysis", ""), duration_ms=int(scen.get("duration_ms", DEFAULT_DURATION_MS)),
             keys=[(int(k["at_ms"]), int(k["key"])) for k in scen.get("keys", [])],
             checks=[Check.from_dict(c) for c in plan.get("checks", [])], spec=plan.get("spec"))
    return plan_summary_lines(p)


def led_desc(mask: int) -> str:
    on = [f"LED{i}" for i in range(4) if mask >> i & 1]
    return f"{'、'.join(on)} 亮" if on else "全滅"


def _snap_rows(snap: dict) -> list[str]:
    rows = [str(r) for r in (snap.get("lcd") or [])][:LCD_ROWS]
    return rows + [""] * (LCD_ROWS - len(rows))


def _seg_text(snap: dict) -> str:
    return re.sub(r"\s+", "", str(snap.get("seg") or ""))


def snapshot_summary(snap: dict | None) -> list[str]:
    """畫面摘要（回饋給模型用）：LCD 非空白行、七段、LED。"""
    if not snap:
        return ["（沒有畫面快照）"]
    rows = [(i, r.rstrip()) for i, r in enumerate(_snap_rows(snap)) if r.strip()]
    lines = [f"LCD 第 {i + 1} 行：「{r}」" for i, r in rows] or ["LCD：全空白"]
    lines.append(f"七段：{_seg_text(snap) or '（全滅）'}")
    lines.append(f"LED：{led_desc(int(snap.get('leds') or 0))}")
    return lines


# ---------------------------------------------------------------- 評估

def _norm(s) -> str:
    """比對用：去頭尾空白、不分大小寫、連續空白視為一個（lcd_printf 補空白不影響比對）。"""
    return re.sub(r"\s+", " ", str(s or "").strip().lower())


def _norm_digits(s) -> str:
    return re.sub(r"\d+", lambda m: str(int(m.group())), _norm(s))


def _seg_equal(expected: str, actual: str) -> bool:
    e, a = re.sub(r"\s+", "", expected).lower(), re.sub(r"\s+", "", actual).lower()
    if e.isdigit() and a.isdigit():
        return int(e) == int(a)
    return e == a


def _seg_int(snap: dict) -> int | None:
    t = _seg_text(snap)
    return int(t) if re.fullmatch(r"\d+", t) else None


def _find_rows(rows: list[str], needle: str) -> list[int]:
    return [i for i, r in enumerate(rows) if needle in _norm(r)]


def _row_numbers(text: str, template: str | None = None) -> list[int] | None:
    """該列的數字。有樣板就要整列符合樣板（回傳 {n} 位置的數字，不符回傳 None）；沒樣板回傳列中所有整數。"""
    if template:
        pat = r"(\d+)".join(re.escape(p) for p in _norm(template).split("{n}"))
        m = re.fullmatch(pat, _norm(text))
        return [int(g) for g in m.groups()] if m else None
    return [int(x) for x in re.findall(r"\d+", text)]


def _led_transitions(events: list[dict], start: int, end: int) -> int:
    """從 start 到 end（含）之間 LED 遮罩實際改變的次數（開機時預設為全滅）。"""
    prev = 0
    count = 0
    for e in sorted(events, key=lambda e: e.get("t", 0)):
        mask = int(e.get("mask") or 0)
        if e.get("t", 0) > end:
            break
        if mask != prev and e.get("t", 0) >= start:
            count += 1
        prev = mask
    return count


def _led_series(events: list[dict]) -> list[tuple[int, int]]:
    """LED 事件整理成 [(時間, 遮罩)]：同一毫秒內的多次寫入只留最後一次，連續相同遮罩合併。"""
    last: dict[int, int] = {}
    for e in sorted(events, key=lambda e: e.get("t", 0)):
        last[int(e.get("t", 0))] = int(e.get("mask") or 0)
    out: list[tuple[int, int]] = []
    for t in sorted(last):
        if not out or out[-1][1] != last[t]:
            out.append((t, last[t]))
    return out


def _check_chase(c: Check, result) -> str | None:
    when = f"第 {c.from_ms}~{c.to_ms}ms"
    series = _led_series(result.events_of("led"))
    inside = [(t, m) for t, m in series if c.from_ms <= t <= c.to_ms]
    changes = len(inside)
    used = {i for _, m in inside for i in range(4) if m >> i & 1}
    if changes < c.min_changes:
        return f"{when}：預期 LED 依序輪流亮、至少換 {c.min_changes} 次，實際只變化 {changes} 次"
    if len(used) < 3:
        shown = "、".join(f"LED{i}" for i in sorted(used)) or "沒有任何 LED"
        return f"{when}：預期 LED 依序輪流亮（4 顆都要輪到），實際只用到 {shown}"
    gaps = sorted(b[0] - a[0] for a, b in zip(inside, inside[1:]))
    if gaps:
        med = gaps[len(gaps) // 2]
        if not (0.6 * c.step_ms <= med <= 1.6 * c.step_ms):
            return f"{when}：預期每約 {c.step_ms}ms 換一顆 LED，實際大約每 {med}ms 換一次"
    return None


def _row_number_failure(c: Check, rows: list[str], when: str) -> str | None:
    row = rows[c.row]
    nums = _row_numbers(row, c.text)
    want = _rng(c.lo, c.hi)
    shown = f"「{row.strip()}」" if row.strip() else "空白"
    ok = nums is not None and len(nums) >= 1 and all(c.lo <= n <= c.hi for n in nums) \
        and (c.text or len(nums) == 1)
    if ok:
        return None
    hint = ""
    others = [i + 1 for i, r in enumerate(rows) if i != c.row and r.strip()
              and (n := _row_numbers(r, c.text)) is not None and len(n) == 1 and c.lo <= n[0] <= c.hi]
    if others:
        hint = f"（第 {'、'.join(map(str, others))} 行有這個數字，列號可能放錯）"
    if c.text:
        return (f"{when}：預期 LCD 第 {c.row + 1} 行符合「{c.text}」（{{n}} 為 {want}），"
                f"實際第 {c.row + 1} 行是{shown}{hint}")
    if nums is not None and len(nums) > 1:
        return f"{when}：預期 LCD 第 {c.row + 1} 行只含數字 {want}，實際第 {c.row + 1} 行是{shown}{hint}"
    if not nums:
        return f"{when}：預期 LCD 第 {c.row + 1} 行含數字 {want}，實際第 {c.row + 1} 行是{shown}（沒有數字）{hint}"
    return f"{when}：預期 LCD 第 {c.row + 1} 行的數字是 {want}，實際第 {c.row + 1} 行是{shown}{hint}"


def _check_snapshot(c: Check, snap: dict, when: str) -> str | None:
    k = c.kind
    rows = _snap_rows(snap)
    if k == "lcd_text_contains":
        needle = _norm(c.text)
        if needle in _norm(rows[c.row]):
            return None
        msg = (f"{when}：預期 LCD 第 {c.row + 1} 行包含「{c.text}」，"
               f"實際第 {c.row + 1} 行是「{rows[c.row].strip()}」" if rows[c.row].strip()
               else f"{when}：預期 LCD 第 {c.row + 1} 行包含「{c.text}」，實際第 {c.row + 1} 行是空白")
        other = [i + 1 for i in _find_rows(rows, needle) if i != c.row]
        if other:
            msg += f"（「{c.text}」出現在第 {'、'.join(map(str, other))} 行，列號可能放錯）"
        return msg
    if k == "lcd_text_equals":
        if _norm_digits(rows[c.row]) == _norm_digits(c.text):       # 數字補零（「01」與「1」）視為相同
            return None
        actual = f"「{rows[c.row].strip()}」" if rows[c.row].strip() else "空白"
        msg = f"{when}：預期 LCD 第 {c.row + 1} 行是「{c.text}」，實際第 {c.row + 1} 行是{actual}"
        other = [i + 1 for i in range(LCD_ROWS) if i != c.row and _norm(rows[i]) == _norm(c.text)]
        if other:
            msg += f"（第 {'、'.join(map(str, other))} 行才是「{c.text}」，列號可能放錯）"
        return msg
    if k == "lcd_row_number":
        return _row_number_failure(c, rows, when)
    if k == "lcd_text_anywhere":
        if _find_rows(rows, _norm(c.text)):
            return None
        shown = "；".join(f"第 {i + 1} 行「{r.strip()}」" for i, r in enumerate(rows) if r.strip())
        return f"{when}：預期 LCD 任一行包含「{c.text}」，實際{('畫面是：' + shown) if shown else 'LCD 全空白'}"
    if k == "lcd_text_absent":
        hit = _find_rows(rows, _norm(c.text))
        if not hit:
            return None
        i = hit[0]
        return f"{when}：預期 LCD 不含「{c.text}」，但第 {i + 1} 行是「{rows[i].strip()}」"
    if k == "seg_equals":
        if _seg_equal(c.value, str(snap.get("seg") or "")):
            return None
        return f"{when}：預期七段顯示 {c.value}，實際顯示 {_seg_text(snap) or '（全滅）'}"
    if k == "seg_not_equals":
        if not _seg_equal(c.value, str(snap.get("seg") or "")):
            return None
        return f"{when}：預期七段不顯示 {c.value}，但實際顯示 {_seg_text(snap)}"
    if k == "seg_in_range":
        v = _seg_int(snap)
        if v is not None and c.lo <= v <= c.hi:
            return None
        want = f"顯示 {c.lo}" if c.lo == c.hi else f"顯示在 {c.lo}~{c.hi} 之間"
        return f"{when}：預期七段{want}，實際顯示 {_seg_text(snap) or '（全滅）'}"
    leds = int(snap.get("leds") or 0)
    if k == "led_equals":
        if leds == c.mask:
            return None
        return (f"{when}：預期 LED 為 {led_desc(c.mask)}（mask={c.mask}），"
                f"實際為 {led_desc(leds)}（mask={leds}）")
    if k == "led_on":
        if leds >> c.led & 1:
            return None
        return f"{when}：預期 LED{c.led} 亮，實際 LED 為 {led_desc(leds)}"
    if k == "led_off":
        if not leds >> c.led & 1:
            return None
        return f"{when}：預期 LED{c.led} 滅，實際 LED 為 {led_desc(leds)}"
    lit = int(snap.get("lcd_lit") or 0)
    if k == "lcd_blank":
        if lit == 0:
            return None
        shown = "；".join(f"第 {i + 1} 行「{r.strip()}」" for i, r in enumerate(rows) if r.strip())
        return f"{when}：預期 LCD 全空白，實際有 {lit} 個亮點{('（' + shown + '）') if shown else ''}"
    if k == "lcd_not_blank":
        if lit > 0:
            return None
        return f"{when}：預期 LCD 有內容，實際全空白（是不是忘了呼叫 lcd_update()？）"
    if k == "lcd_lit_at_least":
        # 優先用「只含圖形」的亮點數（排除文字格），避免標題文字的亮點讓單像素的「方塊」過關
        glit = int(snap["lcd_gfx_lit"]) if snap.get("lcd_gfx_lit") is not None else lit
        if glit >= c.min_lit:
            return None
        what = f"（{c.text}）" if c.text else ""
        return (f"{when}：預期畫面上有至少 {c.min_lit} 個圖形亮點{what}，實際只有 {glit} 個"
                + ("（沒畫出來？或沒呼叫 lcd_update()？）" if glit == 0 else ""))
    return None


def _lcd_signature(snap: dict):
    h = snap.get("lcd_hash")
    return h if h else tuple(_snap_rows(snap))


def _reverses(vals: list[float]) -> bool:
    """連續位置序列是否有「先增後減或先減後增」的轉向。瞬間跳回另一端（鋸齒、環繞）不算轉向。"""
    rng = max(vals) - min(vals)
    prev = 0
    for a, b in zip(vals, vals[1:]):
        d = b - a
        if abs(d) < 1:
            continue
        if rng > 0 and abs(d) > 0.8 * rng:
            prev = 0
            continue
        s = 1 if d > 0 else -1
        if prev and s != prev:
            return True
        prev = s
    return False


def _check_moves(c: Check, result) -> str | None:
    """亮點重心是否在視窗內移動。快照沒有 lcd_cx／lcd_cy（舊格式）就略過、視為通過。"""
    key, name = ("lcd_cx", "x") if c.axis == "horizontal" else ("lcd_cy", "y")
    way = "水平" if c.axis == "horizontal" else "垂直"
    when = f"第 {c.from_ms}~{c.to_ms}ms"
    all_snaps = getattr(result, "snapshots", None) or []
    gkey = key.replace("lcd_", "lcd_gfx_")                  # 只含圖形的重心（排除文字格）；舊格式沒有就退回 lcd_cx／lcd_cy
    if any(s.get("lcd_gfx_lit") is not None for s in all_snaps):   # 新格式（欄位為整數）才改用圖形重心
        key = gkey
    snaps = [s for s in all_snaps if c.from_ms <= s.get("t", -1) <= c.to_ms and key in s]
    if not snaps:
        return None
    snaps.sort(key=lambda s: s["t"])
    vals = [float(s[key]) for s in snaps if s[key] is not None]
    if not vals:
        return f"{when}：預期亮點在{way}方向移動，但畫面上沒有任何亮點（是不是忘了 lcd_update()？）"
    lo, hi = min(vals), max(vals)
    want = f"範圍至少 {c.min_range_px}px" + (" 並轉向" if c.reverses else "")
    kind = f"{way}方向來回移動" if c.reverses else f"{way}方向移動"
    if hi - lo < c.min_range_px:
        return f"{when}：預期亮點在{kind}（{want}），實際重心 {name} 只在 {round(lo)}~{round(hi)} 之間"
    if c.reverses and not _reverses(vals):
        return (f"{when}：預期亮點在{kind}（{want}），實際重心 {name} 從 {round(vals[0])} 往同一個方向"
                f"變到 {round(vals[-1])}（範圍 {round(lo)}~{round(hi)}），沒有轉向")
    return None


def site_hints(plan: "Plan | None", result, failures: list[str]) -> list[str]:
    """LCD 列號／多餘文字的「指到哪一行程式碼」的修改指示。

    模擬器記錄每個 lcd_text／lcd_printf 呼叫在 app.c 的行號、列號與內容；這裡對照需求規格
    （數值該顯示在哪一列、哪些固定文字在哪一列），指出哪一行呼叫的列號錯了、哪一行放了需求沒要求的文字。
    只有在對應的 LCD 檢查真的失敗時才提示；沒有規格或沒有記錄時回傳空清單。
    """
    writes = [w for w in (getattr(result, "text_writes", None) or []) if isinstance(w, dict)]
    spec = (plan.spec if plan is not None else None) or {}
    if not writes or not spec:
        return []
    fail_text = "\n".join(failures)

    def row_failed(row: int) -> bool:
        return f"LCD 第 {row + 1} 行" in fail_text

    wanted_static = {(int(t["row"]), str(t["text"]).strip().lower()) for t in spec.get("static_texts", [])
                     if isinstance(t, dict) and "row" in t and "text" in t}
    hints: list[str] = []
    used_lines: set[int] = set()

    def say(line: int, msg: str) -> None:
        if line not in used_lines:
            used_lines.add(line)
            hints.append(msg)

    vrow = spec.get("lcd_value_row", -1)
    if isinstance(vrow, int) and vrow >= 0 and row_failed(vrow):
        for w in writes:                                           # 會變動的內容（printf 數值）寫錯列
            if w.get("distinct", 1) >= 2 and w["row"] != vrow:
                say(w["line"], f"app.c 第 {w['line']} 行把會變動的數值（例如「{w['text']}」）寫在第 {w['row'] + 1} 行"
                               f"（row {w['row']}），需求要求顯示在第 {vrow + 1} 行，請把那個呼叫的第一個參數改成 {vrow}。")
        for w in writes:                                           # 數值列被別的固定文字佔走
            if w["row"] == vrow and w.get("distinct", 1) < 2 and (vrow, w["text"].strip().lower()) not in wanted_static:
                say(w["line"], f"app.c 第 {w['line']} 行在第 {vrow + 1} 行（row {vrow}）寫了需求沒有要求的文字"
                               f"「{w['text']}」，這一行只能顯示數值，請刪掉那行呼叫（不要自己加說明文字）。")
    for t in spec.get("static_texts", []):
        if not isinstance(t, dict) or "row" not in t or "text" not in t or not row_failed(int(t["row"])):
            continue
        row, text = int(t["row"]), str(t["text"])
        for w in writes:
            if text.strip().lower() in w["text"].lower() and w["row"] != row:
                say(w["line"], f"app.c 第 {w['line']} 行把「{text}」寫在第 {w['row'] + 1} 行（row {w['row']}），"
                               f"需求要求第 {row + 1} 行，請把第一個參數改成 {row}。")
    if hints:                                                      # 已經有 LCD 問題時，順便列出所有「需求沒要求」的靜態文字
        extra = [w for w in writes if w.get("distinct", 1) < 2 and w["line"] not in used_lines
                 and (w["row"], w["text"].strip().lower()) not in wanted_static
                 and not (isinstance(vrow, int) and w["row"] == vrow)]
        for w in extra[:3]:
            say(w["line"], f"app.c 第 {w['line']} 行的「{w['text']}」是需求沒有要求的提示文字，請刪除；"
                           "需求沒提到的行保持空白，不要加操作說明。")
    return hints


def evaluate(plan: Plan, result) -> list[str]:
    """逐項檢查，回傳失敗訊息（繁體中文）；全過回傳空清單。"""
    if getattr(result, "exit", "ok") == "compile_error":
        return []                                           # 編譯錯誤交給通用檢查回報
    failures: list[str] = []
    for c in plan.checks:
        if c.kind == "led_toggles":
            when = f"第 {c.from_ms}~{c.to_ms}ms"
            n = _led_transitions(result.events_of("led"), c.from_ms, c.to_ms)
            if n < c.min_changes:
                failures.append(f"{when}：預期 LED 至少變化 {c.min_changes} 次，實際只變化 {n} 次")
            continue
        if c.kind == "led_chase":
            msg = _check_chase(c, result)
            if msg:
                failures.append(msg)
            continue
        if c.kind == "lcd_moves":
            msg = _check_moves(c, result)
            if msg:
                failures.append(msg)
            continue
        if c.kind in ("lcd_changed", "lcd_unchanged", "seg_changed", "seg_unchanged"):
            when = f"第 {c.from_ms}~{c.to_ms}ms"
            a, b = result.snap_at(c.from_ms), result.snap_at(c.to_ms)
            if a is None or b is None:
                failures.append(f"{when}：沒有對應時間點的畫面快照，無法檢查")
                continue
            if c.kind in ("seg_changed", "seg_unchanged"):
                changed = _seg_text(a) != _seg_text(b)
                if c.kind == "seg_changed" and not changed:
                    failures.append(f"{when}：預期七段顯示有變化，實際一直是 {_seg_text(a) or '（全滅）'}")
                elif c.kind == "seg_unchanged" and changed:
                    failures.append(f"{when}：預期七段顯示保持不變（還沒開始），實際從 "
                                    f"{_seg_text(a) or '（全滅）'} 變成 {_seg_text(b) or '（全滅）'}")
                continue
            changed = _lcd_signature(a) != _lcd_signature(b)
            if c.kind == "lcd_changed" and not changed:
                failures.append(f"{when}：預期 LCD 內容有變化，實際畫面都沒變"
                                "（沒更新畫面？或沒呼叫 lcd_update()？）")
            elif c.kind == "lcd_unchanged" and changed:
                failures.append(f"{when}：預期 LCD 內容保持不變，實際畫面變了")
            continue
        when = f"第 {c.at_ms}ms"
        snap = result.snap_at(c.at_ms)
        if snap is None:
            failures.append(f"{when}：沒有這個時間點的畫面快照，無法檢查")
            continue
        msg = _check_snapshot(c, snap, when)
        if msg:
            failures.append(msg)
    return failures


# ---------------------------------------------------------------- 計畫階段提示詞

PLAN_SYSTEM = f"""你是 Nu-LB-NUC140 開發板程式的「需求分類員」。使用者會給你一段中文需求，你只要把它分類並填寫一份固定欄位的行為規格（JSON）。
之後的驗收檢查（預期的數字、文字、時間點）全部由別的程式依你填的規格自動推導，所以：
- 絕對不要自己推算預期值、不要寫檢查項目。
- 不要發明需求：需求沒有說到的欄位，一律填預設值。
- 只輸出一個 JSON 物件，不要寫其他文字。

硬體：LCD 共 {LCD_ROWS} 行（row 0~{LCD_ROWS - 1}），使用者說「第 N 行」就是 row = N-1。按鍵編號 1~9。七段顯示器 4 位數。LED 共 4 顆，編號 0~3。

欄位（全部都要填；沒有就填預設值）：
- analysis：一兩句話說明程式要做什麼（先寫這個再填其他欄位）。
- behavior：程式的主要行為，只能選一個：
  counter＝計數（每按一次 trigger_key 加一；trigger_key 為 0 時依 step_ms 自動遞增）
  countdown＝倒數（從 start_value 每 step_ms 減一）
  key_display＝按下哪個鍵就顯示那個鍵的號碼
  animation＝LCD 上畫圖形或讓圖形移動
  blink＝閃爍
  static＝只有固定畫面，沒有上述動態行為
  led_chase＝LED 跑馬燈（四顆 LED 依序輪流亮）
  toggle＝按一下按鍵就切換某顆 LED 亮滅，LCD 顯示對應的 ON／OFF 文字
- trigger_key：開始或計數用的按鍵 0~9。0＝沒有按鍵，程式一開始就自動執行。預設 0。
- seg：七段顯示器是否顯示數值（計數值／剩餘值／按下的鍵號）："none" 或 "value"。預設 "none"。
- lcd_value_row：LCD 上顯示該數值的那一列（第 N 行填 N-1），-1＝LCD 不顯示數值。預設 -1。
- lcd_value_template：LCD 該列內容的樣板，{{n}} 代表數值，例如 "KEY {{n}}"。需求沒有指定格式就填 ""。預設 ""。
- led_toggle：每次觸發按鍵會切換的 LED 編號 0~3（blink 時是閃爍的那顆），-1＝沒有。預設 -1。
- start_value：起始數值 0~9999。counter 通常 0；countdown 填起始秒數。預設 0。
- step_ms：countdown 或自動計數每一步的間隔毫秒 100~10000，通常 1000。預設 1000。
- end_led_flash：倒數到 0 時需求要求 LED 閃爍才填 true。預設 false。
- keys：key_display 要測試的按鍵清單（最多 9 個）。需求說「按 1~9」就填 [1,2,3,4,5,6,7,8,9]。預設 []。
- shape：animation／blink 的圖形："none"、"dot"（單點）、"block"（方塊）、"line"（線）。預設 "none"。
- motion：圖形的移動方式："none"、"horizontal"（水平單向）、"vertical"（垂直單向）、"bounce_horizontal"（左右來回彈跳）、"bounce_vertical"（上下來回彈跳）。預設 "none"。注意方向：「上下」是 vertical 系列、「左右」是 horizontal 系列。
- down_key：計數要「減一」的按鍵 0~9（需求有加鍵與減鍵時才填，加鍵填在 trigger_key）。預設 0。
- on_text／off_text：toggle 時 LCD 在 LED 亮／滅時顯示的文字，例如 "LED1 ON"、"LED1 OFF"；LCD 那一行填在 lcd_value_row。其他情況填 ""。
- static_texts：需求「明確指定」的固定文字與所在行（最多 6 個），例如「第一行顯示 BUTTON COUNT」填 {{"row":0,"text":"BUTTON COUNT"}}。沒指定就填 []。

範例一
需求：按 1 讓七段顯示器的數字加一，每按一次 LED0 切換亮滅，LCD 第 1 行顯示 BUTTON COUNT。
{{"analysis":"按鍵 1 讓計數加一並顯示在七段，LED0 隨每次按鍵切換，LCD 第 1 行固定顯示標題。","behavior":"counter","trigger_key":1,"seg":"value","lcd_value_row":-1,"lcd_value_template":"","led_toggle":0,"start_value":0,"step_ms":1000,"end_led_flash":false,"keys":[],"shape":"none","motion":"none","down_key":0,"on_text":"","off_text":"","static_texts":[{{"row":0,"text":"BUTTON COUNT"}}]}}

範例二
需求：按 1 開始 60 秒倒數，七段顯示剩餘秒數，倒數到 0 時 LED 閃爍。
{{"analysis":"按鍵 1 啟動 60 秒倒數，七段顯示剩餘秒數，到 0 時 LED 閃爍。","behavior":"countdown","trigger_key":1,"seg":"value","lcd_value_row":-1,"lcd_value_template":"","led_toggle":-1,"start_value":60,"step_ms":1000,"end_led_flash":true,"keys":[],"shape":"none","motion":"none","down_key":0,"on_text":"","off_text":"","static_texts":[]}}

範例三
需求：在 LCD 上畫一個方塊，讓它左右彈跳。
{{"analysis":"LCD 上的方塊在水平方向來回彈跳，不需要按鍵。","behavior":"animation","trigger_key":0,"seg":"none","lcd_value_row":-1,"lcd_value_template":"","led_toggle":-1,"start_value":0,"step_ms":1000,"end_led_flash":false,"keys":[],"shape":"block","motion":"bounce_horizontal","down_key":0,"on_text":"","off_text":"","static_texts":[]}}

範例四
需求：按 3 切換 LED1 亮滅，LCD 第 1 行顯示 LED1 ON 或 LED1 OFF（跟 LED 狀態一致）。
{{"analysis":"按鍵 3 切換 LED1，LCD 第 1 行依 LED 狀態顯示 ON 或 OFF。","behavior":"toggle","trigger_key":3,"seg":"none","lcd_value_row":0,"lcd_value_template":"","led_toggle":1,"start_value":0,"step_ms":1000,"end_led_flash":false,"keys":[],"shape":"none","motion":"none","down_key":0,"on_text":"LED1 ON","off_text":"LED1 OFF","static_texts":[]}}

範例五
需求：LCD 上的點上下來回移動。
{{"analysis":"LCD 上的點在垂直方向來回彈跳。","behavior":"animation","trigger_key":0,"seg":"none","lcd_value_row":-1,"lcd_value_template":"","led_toggle":-1,"start_value":0,"step_ms":1000,"end_led_flash":false,"keys":[],"shape":"dot","motion":"bounce_vertical","down_key":0,"on_text":"","off_text":"","static_texts":[]}}
"""


def plan_messages(task: str) -> list[dict]:
    return [
        {"role": "system", "content": PLAN_SYSTEM},
        {"role": "user", "content": f"需求：{task.strip()}"},
    ]
