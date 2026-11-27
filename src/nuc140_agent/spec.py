"""需求檢查清單：模型把需求轉成「小而封閉的檢查清單」，由我們的評估器對照模擬結果逐項比對。

斷言一律由這裡的評估器執行，模型只負責填參數（時間、按鍵、預期文字）。
流程：plan_messages(task) -> 模型輸出 JSON -> parse_plan() 清洗 -> plan_times() 交給模擬器
      -> 模擬結果 SimResult -> evaluate() 回傳失敗訊息（繁體中文）。
"""
import json
import re
from dataclasses import dataclass, field

DEFAULT_DURATION_MS = 3000
MIN_DURATION_MS = 500
MAX_DURATION_MS = 30000
MAX_KEYS = 8
MAX_CHECKS = 10
LCD_ROWS = 8
LCD_COLS = 21

LCD_TEXT_KINDS = ("lcd_text_contains", "lcd_text_anywhere", "lcd_text_absent")
SEG_KINDS = ("seg_equals", "seg_not_equals")
LED_KINDS = ("led_equals", "led_on", "led_off")
LCD_BLANK_KINDS = ("lcd_blank", "lcd_not_blank")
RANGE_KINDS = ("lcd_changed", "lcd_unchanged", "seg_changed", "led_toggles")
KINDS = LCD_TEXT_KINDS + SEG_KINDS + LED_KINDS + LCD_BLANK_KINDS + RANGE_KINDS

# 每種 kind 必須有的欄位（at_ms 另外處理）
REQUIRED = {
    "lcd_text_contains": ("row", "text"),
    "lcd_text_anywhere": ("text",),
    "lcd_text_absent": ("text",),
    "seg_equals": ("value",),
    "seg_not_equals": ("value",),
    "led_equals": ("mask",),
    "led_on": ("led",),
    "led_off": ("led",),
    "lcd_blank": (),
    "lcd_not_blank": (),
    "lcd_changed": ("from_ms", "to_ms"),
    "lcd_unchanged": ("from_ms", "to_ms"),
    "seg_changed": ("from_ms", "to_ms"),
    "led_toggles": ("from_ms", "to_ms"),
}
# 清洗後只保留該 kind 會用到的欄位，避免模型亂填
FIELDS_USED = {k: set(v) for k, v in REQUIRED.items()}
FIELDS_USED["led_toggles"].add("min_changes")


PLAN_SCHEMA = {
    "type": "object",
    "properties": {
        "analysis": {"type": "string"},
        "scenario": {
            "type": "object",
            "properties": {
                "duration_ms": {"type": "integer", "minimum": MIN_DURATION_MS, "maximum": MAX_DURATION_MS},
                "keys": {
                    "type": "array",
                    "maxItems": MAX_KEYS,
                    "items": {
                        "type": "object",
                        "properties": {
                            "at_ms": {"type": "integer", "minimum": 0, "maximum": MAX_DURATION_MS},
                            "key": {"type": "integer", "minimum": 1, "maximum": 9},
                        },
                        "required": ["at_ms", "key"],
                    },
                },
            },
            "required": ["duration_ms", "keys"],
        },
        "checks": {
            "type": "array",
            "maxItems": MAX_CHECKS,
            "items": {
                "type": "object",
                "properties": {
                    "at_ms": {"type": "integer", "minimum": 0, "maximum": MAX_DURATION_MS},
                    "kind": {"type": "string", "enum": list(KINDS)},
                    "row": {"type": "integer", "minimum": 0, "maximum": 7},
                    "text": {"type": "string"},
                    "value": {"type": "string"},
                    "mask": {"type": "integer", "minimum": 0, "maximum": 15},
                    "led": {"type": "integer", "minimum": 0, "maximum": 3},
                    "from_ms": {"type": "integer", "minimum": 0, "maximum": MAX_DURATION_MS},
                    "to_ms": {"type": "integer", "minimum": 0, "maximum": MAX_DURATION_MS},
                    "min_changes": {"type": "integer", "minimum": 1, "maximum": 100},
                },
                "required": ["at_ms", "kind"],
            },
        },
    },
    "required": ["analysis", "scenario", "checks"],
}

# 直接塞進 llama-server /v1/chat/completions 的 response_format
PLAN_RESPONSE_FORMAT = {
    "type": "json_schema",
    "json_schema": {"name": "plan", "strict": True, "schema": PLAN_SCHEMA},
}


class PlanError(ValueError):
    """模型輸出無法解析成需求清單。"""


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

    def to_dict(self) -> dict:
        return {k: v for k, v in self.__dict__.items() if v is not None}


@dataclass
class Plan:
    analysis: str = ""
    duration_ms: int = DEFAULT_DURATION_MS
    keys: list[tuple[int, int]] = field(default_factory=list)     # [(at_ms, key)]，依時間排序
    checks: list[Check] = field(default_factory=list)

    def to_dict(self) -> dict:
        return {
            "analysis": self.analysis,
            "scenario": {"duration_ms": self.duration_ms,
                         "keys": [{"at_ms": t, "key": k} for t, k in self.keys]},
            "checks": [c.to_dict() for c in self.checks],
        }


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


def _extract_json_object(text: str) -> dict:
    """抽出文字中第一個能完整解析、且長得像需求清單的 JSON 物件。"""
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
            if any(k in obj for k in ("checks", "scenario", "analysis")):
                return obj
            first_dict = first_dict or obj
        pos = text.find("{", end)
    if first_dict is not None:
        raise PlanError("JSON 物件裡沒有 analysis／scenario／checks 欄位")
    raise PlanError("回覆裡找不到可解析的 JSON 物件")


def _clean_check(raw, duration: int) -> Check | None:
    if not isinstance(raw, dict):
        return None
    kind = raw.get("kind")
    if not isinstance(kind, str) or kind.strip() not in KINDS:
        return None
    kind = kind.strip()
    c = Check(at_ms=0, kind=kind)
    used = FIELDS_USED[kind]
    if "row" in used:
        v = _to_int(raw.get("row"))
        if v is None:
            return None
        c.row = _clamp(v, 0, LCD_ROWS - 1)
    for name in ("text", "value"):
        if name in used:
            s = _to_str(raw.get(name))
            if s is None:
                return None
            setattr(c, name, s)
    if "mask" in used:
        v = _to_int(raw.get("mask"))
        if v is None:
            return None
        c.mask = _clamp(v, 0, 15)
    if "led" in used:
        v = _to_int(raw.get("led"))
        if v is None:
            return None
        c.led = _clamp(v, 0, 3)
    if kind in RANGE_KINDS:
        a, b = _to_int(raw.get("from_ms")), _to_int(raw.get("to_ms"))
        if a is None or b is None:
            return None
        a, b = _clamp(a, 0, duration), _clamp(b, 0, duration)
        if a > b:
            a, b = b, a
        if a == b:
            return None
        c.from_ms, c.to_ms = a, b
        c.at_ms = b
        if kind == "led_toggles":
            n = _to_int(raw.get("min_changes"))
            c.min_changes = _clamp(n if n is not None else 2, 1, 100)
    else:
        t = _to_int(raw.get("at_ms"))
        if t is None:
            return None
        c.at_ms = _clamp(t, 0, duration)
    return c


def parse_plan(text: str) -> Plan:
    """把模型輸出解析並清洗成 Plan；無法解析就丟 PlanError。"""
    data = _extract_json_object(text)

    analysis = data.get("analysis")
    analysis = analysis.strip() if isinstance(analysis, str) else ""

    scenario = data.get("scenario")
    scenario = scenario if isinstance(scenario, dict) else {}
    duration = _to_int(scenario.get("duration_ms"))
    duration = DEFAULT_DURATION_MS if duration is None else _clamp(duration, MIN_DURATION_MS, MAX_DURATION_MS)

    keys: list[tuple[int, int]] = []
    raw_keys = scenario.get("keys")
    for item in raw_keys if isinstance(raw_keys, list) else []:
        if not isinstance(item, dict):
            continue
        t, k = _to_int(item.get("at_ms")), _to_int(item.get("key"))
        if t is None or k is None:
            continue
        keys.append((_clamp(t, 0, duration), _clamp(k, 1, 9)))
    keys = sorted(dict.fromkeys(keys))[:MAX_KEYS]          # 去重、依時間排序、限制數量

    checks: list[Check] = []
    seen: set = set()
    raw_checks = data.get("checks")
    for item in raw_checks if isinstance(raw_checks, list) else []:
        c = _clean_check(item, duration)
        if c is None:
            continue
        sig = tuple(sorted(c.to_dict().items()))
        if sig in seen:
            continue
        seen.add(sig)
        checks.append(c)
    checks = sorted(checks, key=lambda c: c.at_ms)[:MAX_CHECKS]

    return Plan(analysis=analysis, duration_ms=duration, keys=keys, checks=checks)


def plan_times(plan: Plan) -> tuple[list[tuple[int, int]], int, list[int]]:
    """給模擬器用：(按鍵清單, 模擬長度 ms, 需要拍快照的時間點)。"""
    times: set[int] = set()
    for c in plan.checks:
        if c.kind == "led_toggles":
            continue                                       # 用事件計數，不需要快照
        if c.kind in RANGE_KINDS:
            times.update((c.from_ms, c.to_ms))
        else:
            times.add(c.at_ms)
    return list(plan.keys), plan.duration_ms, sorted(times)


# ---------------------------------------------------------------- 顯示用文字

def _blank(s: str) -> str:
    return s if s else "（空白）"


def describe_check(c: Check) -> str:
    """一行摘要，給終端機與日誌看。"""
    k = c.kind
    when = f"{c.from_ms}~{c.to_ms}ms" if k in RANGE_KINDS else f"{c.at_ms}ms"
    what = {
        "lcd_text_contains": lambda: f"LCD 第 {c.row + 1} 行包含「{c.text}」",
        "lcd_text_anywhere": lambda: f"LCD 任一行包含「{c.text}」",
        "lcd_text_absent": lambda: f"LCD 不含「{c.text}」",
        "seg_equals": lambda: f"七段顯示 {c.value}",
        "seg_not_equals": lambda: f"七段不顯示 {c.value}",
        "led_equals": lambda: f"LED 為 {led_desc(c.mask)}",
        "led_on": lambda: f"LED{c.led} 亮",
        "led_off": lambda: f"LED{c.led} 滅",
        "lcd_blank": lambda: "LCD 全空白",
        "lcd_not_blank": lambda: "LCD 有內容",
        "lcd_changed": lambda: "LCD 內容有變化",
        "lcd_unchanged": lambda: "LCD 內容不變",
        "seg_changed": lambda: "七段顯示有變化",
        "led_toggles": lambda: f"LED 至少變化 {c.min_changes} 次",
    }[k]()
    return f"{when}：{what}"


def plan_summary_lines(plan: Plan) -> list[str]:
    lines = [f"需求分析：{plan.analysis or '（無）'}"]
    if plan.keys:
        lines.append("模擬按鍵：" + "、".join(f"{t}ms 按 {k}" for t, k in plan.keys))
    lines.append(f"模擬長度：{plan.duration_ms}ms，檢查 {len(plan.checks)} 項")
    lines += [f"  {i}. {describe_check(c)}" for i, c in enumerate(plan.checks, 1)]
    return lines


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


def _seg_equal(expected: str, actual: str) -> bool:
    e, a = re.sub(r"\s+", "", expected).lower(), re.sub(r"\s+", "", actual).lower()
    if e.isdigit() and a.isdigit():
        return int(e) == int(a)
    return e == a


def _find_rows(rows: list[str], needle: str) -> list[int]:
    return [i for i, r in enumerate(rows) if needle in _norm(r)]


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
    return None


def _lcd_signature(snap: dict):
    h = snap.get("lcd_hash")
    return h if h else tuple(_snap_rows(snap))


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
        if c.kind in ("lcd_changed", "lcd_unchanged", "seg_changed"):
            when = f"第 {c.from_ms}~{c.to_ms}ms"
            a, b = result.snap_at(c.from_ms), result.snap_at(c.to_ms)
            if a is None or b is None:
                failures.append(f"{when}：沒有對應時間點的畫面快照，無法檢查")
                continue
            if c.kind == "seg_changed":
                changed = _seg_text(a) != _seg_text(b)
                if not changed:
                    failures.append(f"{when}：預期七段顯示有變化，實際一直是 {_seg_text(a) or '（全滅）'}")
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

PLAN_SYSTEM = f"""你是 Nu-LB-NUC140 開發板程式的「測試設計員」。使用者會給你一段中文需求，你要把它轉成一份小而精準的驗收檢查清單（JSON）。
之後有別人寫好程式，在模擬器裡依你設計的按鍵與時間執行，再用你的檢查項目逐項驗收。

規則：
1. 只描述「使用者需求明確說到的行為」，不要自己發明需求，沒說的畫面內容、文字、數值不要檢查。
2. 先在 analysis 用一兩句話說明：程式要做什麼、有哪些輸入（按鍵）與輸出（LCD、七段、LED）。
3. 硬體：LCD 共 {LCD_ROWS} 行（row 0~{LCD_ROWS - 1}），每行最多 {LCD_COLS} 字元；使用者說「第 N 行」就是 row = N-1。按鍵編號 1~9。七段顯示器 4 位數。LED 共 4 顆，編號 0~3。
4. scenario.keys 是模擬時要按的鍵（每次按下持續 100ms），最多 {MAX_KEYS} 個。需求不需要按鍵就給空陣列。
5. 每次按鍵之後的檢查，at_ms 必須比該按鍵的時間晚至少 300ms；檢查時間不可超過 duration_ms。
6. 檢查要少而準，通常 2~6 個，最多 {MAX_CHECKS} 個。每項都要能直接從需求推得出來。
7. 時間單位都是毫秒。duration_ms 範圍 {MIN_DURATION_MS}~{MAX_DURATION_MS}。倒數、計時類的需求請把 duration_ms 設得夠長（不超過 {MAX_DURATION_MS}），並挑較短的秒數來驗證（例如倒數 10 秒只驗證前 3 秒的數字變化）。
8. 需要等按鍵才開始的需求，要加一項「按鍵之前的狀態還沒開始」的檢查（例如七段還沒變、LED 還沒亮）。
9. 只輸出一個 JSON 物件，不要寫其他文字。

檢查種類 kind（每種只填它需要的欄位；at_ms 一律要填，範圍類的 at_ms 填 to_ms 的值）：
- lcd_text_contains：at_ms 時，LCD 第 row 列（0 起算）包含 text。填 row、text。
- lcd_text_anywhere：at_ms 時，LCD 任一列包含 text。填 text。
- lcd_text_absent：at_ms 時，LCD 所有列都不含 text。填 text。
- seg_equals：at_ms 時，七段顯示的內容等於 value（忽略空白與前導零，例如 "12"）。填 value。
- seg_not_equals：at_ms 時，七段顯示的內容不等於 value。填 value。
- led_equals：at_ms 時，LED 狀態等於 mask（bit0~bit3 對應 LED0~LED3，1 = 亮）。填 mask。
- led_on：at_ms 時，第 led 顆 LED 亮。填 led。
- led_off：at_ms 時，第 led 顆 LED 滅。填 led。
- lcd_blank：at_ms 時，LCD 完全沒有亮點。
- lcd_not_blank：at_ms 時，LCD 有內容。
- lcd_changed：from_ms 到 to_ms 之間 LCD 內容有變。填 from_ms、to_ms。
- lcd_unchanged：from_ms 到 to_ms 之間 LCD 內容沒變。填 from_ms、to_ms。
- seg_changed：from_ms 到 to_ms 之間七段顯示有變。填 from_ms、to_ms。
- led_toggles：from_ms 到 to_ms 之間 LED 至少變化 min_changes 次。填 from_ms、to_ms、min_changes。

範例一
需求：按 1 讓七段顯示器的數字加一，LCD 第 1 行顯示 COUNT。
{{"analysis":"按鍵 1 讓計數加一並顯示在七段；LCD 第 1 行固定顯示 COUNT。輸入是按鍵 1，輸出是七段與 LCD。","scenario":{{"duration_ms":2000,"keys":[{{"at_ms":500,"key":1}},{{"at_ms":900,"key":1}}]}},"checks":[{{"at_ms":300,"kind":"lcd_text_contains","row":0,"text":"COUNT"}},{{"at_ms":800,"kind":"seg_equals","value":"1"}},{{"at_ms":1500,"kind":"seg_equals","value":"2"}}]}}

範例二
需求：LED0 每 500 毫秒閃爍一次。
{{"analysis":"LED0 每 500ms 切換一次，沒有按鍵輸入，輸出是 LED。","scenario":{{"duration_ms":3000,"keys":[]}},"checks":[{{"at_ms":2500,"kind":"led_toggles","from_ms":0,"to_ms":2500,"min_changes":4}}]}}
"""


def plan_messages(task: str) -> list[dict]:
    return [
        {"role": "system", "content": PLAN_SYSTEM},
        {"role": "user", "content": f"需求：{task.strip()}"},
    ]
