"""需求檢查清單（spec.py）的測試：解析清洗、評估各種 kind、時間點。不依賴模擬器是否已安裝。"""
import json
from dataclasses import dataclass, field

import pytest

from nuc140_agent import spec
from nuc140_agent.spec import Check, Plan, PlanError, evaluate, parse_plan, plan_times


# ---------------------------------------------------------------- 手工組模擬結果（替身，只用到 duck typing 的部分）
@dataclass
class FakeResult:
    exit: str = "ok"
    duration_ms: int = 3000
    events: list = field(default_factory=list)
    snapshots: list = field(default_factory=list)
    stderr: str = ""
    compile_error: str | None = None

    def snap_at(self, t):
        best = None
        for s in sorted(self.snapshots, key=lambda s: s["t"]):
            if s["t"] <= t:
                best = s
        return best

    def events_of(self, type_):
        return [e for e in self.events if e.get("type") == type_]


def snap(t, lcd=(), seg="    ", leds=0, lit=None, h=None):
    rows = [str(r).ljust(21) for r in lcd] + [" " * 21] * (8 - len(lcd))
    if lit is None:
        lit = sum(len(r.strip()) for r in rows) * 5
    return {"t": t, "leds": leds, "seg": seg, "lcd": rows, "lcd_lit": lit,
            "lcd_hash": h or ("h" + "".join(rows)), "lcd_pending": False}


def one(kind, **kw):
    at = kw.pop("at_ms", 1000)
    return Plan(duration_ms=3000, checks=[Check(at_ms=at, kind=kind, **kw)])


# ---------------------------------------------------------------- schema
def test_plan_schema_is_simple_and_ordered():
    assert list(spec.PLAN_SCHEMA["properties"])[0] == "analysis"
    text = json.dumps(spec.PLAN_SCHEMA)
    for banned in ("anyOf", "oneOf", "$ref", "allOf"):
        assert banned not in text
    kinds = spec.PLAN_SCHEMA["properties"]["checks"]["items"]["properties"]["kind"]["enum"]
    assert set(kinds) == set(spec.KINDS) and len(kinds) == 14
    assert spec.PLAN_RESPONSE_FORMAT["json_schema"]["strict"] is True
    assert spec.PLAN_RESPONSE_FORMAT["json_schema"]["schema"] is spec.PLAN_SCHEMA


# ---------------------------------------------------------------- parse_plan
GOOD = {
    "analysis": "按 1 加一",
    "scenario": {"duration_ms": 2000, "keys": [{"at_ms": 900, "key": 1}, {"at_ms": 500, "key": 1}]},
    "checks": [
        {"at_ms": 1500, "kind": "seg_equals", "value": "2"},
        {"at_ms": 300, "kind": "lcd_text_contains", "row": 0, "text": "COUNT"},
    ],
}


def test_parse_plan_normal_sorts_keys_and_checks():
    p = parse_plan(json.dumps(GOOD))
    assert p.analysis == "按 1 加一" and p.duration_ms == 2000
    assert p.keys == [(500, 1), (900, 1)]
    assert [c.at_ms for c in p.checks] == [300, 1500]
    assert p.checks[0].row == 0 and p.checks[0].text == "COUNT"
    assert parse_plan(json.dumps(p.to_dict())).to_dict() == p.to_dict()      # round trip


def test_parse_plan_tolerates_surrounding_text_and_fences():
    text = "好的，這是清單：\n```json\n" + json.dumps(GOOD, ensure_ascii=False) + "\n```\n以上，謝謝 {不是json}"
    assert len(parse_plan(text).checks) == 2
    text = '前面有個 {壞掉 的括號 ' + json.dumps(GOOD)
    assert len(parse_plan(text).checks) == 2


def test_parse_plan_drops_unknown_kind_and_missing_fields():
    data = {"analysis": "x", "scenario": {"duration_ms": 2000, "keys": []}, "checks": [
        {"at_ms": 100, "kind": "fly_to_moon"},
        {"at_ms": 100, "kind": "lcd_text_contains", "text": "A"},          # 缺 row
        {"at_ms": 100, "kind": "lcd_text_contains", "row": 1},             # 缺 text
        {"at_ms": 100, "kind": "seg_equals"},                              # 缺 value
        {"at_ms": 100, "kind": "led_equals"},                              # 缺 mask
        {"kind": "lcd_blank"},                                             # 缺 at_ms
        {"at_ms": 100, "kind": "lcd_changed", "from_ms": 100},             # 缺 to_ms
        {"at_ms": 100, "kind": "seg_equals", "value": "  "},               # 空字串
        "不是物件",
        {"at_ms": 100, "kind": "lcd_blank"},                               # 唯一有效
    ]}
    p = parse_plan(json.dumps(data))
    assert [c.kind for c in p.checks] == ["lcd_blank"]


def test_parse_plan_clamps_numbers():
    data = {"analysis": "x",
            "scenario": {"duration_ms": 999999, "keys": [{"at_ms": -5, "key": 12}, {"at_ms": 40000, "key": 0}]},
            "checks": [
                {"at_ms": 99999, "kind": "lcd_text_contains", "row": 9, "text": "A"},
                {"at_ms": "250", "kind": "led_equals", "mask": 99},
                {"at_ms": 10, "kind": "led_on", "led": -3},
                {"at_ms": 10, "kind": "led_toggles", "from_ms": 2000, "to_ms": 500, "min_changes": 0},
            ]}
    p = parse_plan(json.dumps(data))
    assert p.duration_ms == 30000
    assert p.keys == [(0, 9), (30000, 1)]
    by = {c.kind: c for c in p.checks}
    assert by["lcd_text_contains"].row == 7 and by["lcd_text_contains"].at_ms == 30000
    assert by["led_equals"].mask == 15 and by["led_equals"].at_ms == 250
    assert by["led_on"].led == 0
    t = by["led_toggles"]
    assert (t.from_ms, t.to_ms, t.min_changes) == (500, 2000, 1)

    short = parse_plan(json.dumps({"scenario": {"duration_ms": 10}, "checks": []}))
    assert short.duration_ms == 500
    # at_ms 夾到 duration
    p2 = parse_plan(json.dumps({"scenario": {"duration_ms": 1000, "keys": []},
                                "checks": [{"at_ms": 5000, "kind": "lcd_blank"}]}))
    assert p2.checks[0].at_ms == 1000


def test_parse_plan_dedupes_and_limits():
    dup = {"at_ms": 100, "kind": "lcd_blank"}
    data = {"analysis": "x", "scenario": {"duration_ms": 5000, "keys": [{"at_ms": i * 100, "key": 1} for i in range(20)]},
            "checks": [dup, dict(dup)] + [{"at_ms": 100 + i, "kind": "lcd_not_blank"} for i in range(30)]}
    p = parse_plan(json.dumps(data))
    assert len(p.keys) == spec.MAX_KEYS
    assert len(p.checks) == spec.MAX_CHECKS
    assert sum(1 for c in p.checks if c.kind == "lcd_blank") == 1


def test_parse_plan_ignores_irrelevant_fields_and_led_toggle_default():
    data = {"scenario": {"duration_ms": 3000, "keys": []}, "checks": [
        {"at_ms": 1, "kind": "lcd_blank", "text": "多餘", "row": 3},
        {"at_ms": 5, "kind": "led_toggles", "from_ms": 0, "to_ms": 2000}]}
    p = parse_plan(json.dumps(data))
    assert p.checks[0].text is None and p.checks[0].row is None
    assert p.checks[1].min_changes == 2


@pytest.mark.parametrize("text", ["", "完全不是 JSON", "{壞掉", "[1,2,3]", '{"foo": 1}', None])
def test_parse_plan_garbage_raises(text):
    with pytest.raises(PlanError):
        parse_plan(text)


# ---------------------------------------------------------------- plan_times
def test_plan_times():
    p = parse_plan(json.dumps({"scenario": {"duration_ms": 4000, "keys": [{"at_ms": 800, "key": 2}]}, "checks": [
        {"at_ms": 1200, "kind": "seg_equals", "value": "1"},
        {"at_ms": 1200, "kind": "led_on", "led": 1},
        {"at_ms": 3000, "kind": "lcd_changed", "from_ms": 1000, "to_ms": 3000},
        {"at_ms": 2000, "kind": "led_toggles", "from_ms": 0, "to_ms": 2000, "min_changes": 2}]}))
    keys, dur, snaps = plan_times(p)
    assert keys == [(800, 2)] and dur == 4000
    assert snaps == [1000, 1200, 3000]                  # led_toggles 用事件，不拍快照


# ---------------------------------------------------------------- evaluate：每種 kind
def test_lcd_text_contains():
    r = FakeResult(snapshots=[snap(1000, ["TITLE", "", "PRESS 1 TO TOGGLE"])])
    assert evaluate(one("lcd_text_contains", row=2, text="press 1"), r) == []         # 不分大小寫
    assert evaluate(one("lcd_text_contains", row=2, text="  TOGGLE "), r) == []       # 忽略前後空白
    [msg] = evaluate(one("lcd_text_contains", row=2, text="1500"), r)
    assert msg.startswith("第 1000ms：") and "第 3 行包含「1500」" in msg and "實際第 3 行是「PRESS 1 TO TOGGLE」" in msg
    padded = FakeResult(snapshots=[snap(1000, ["KEY 1  COUNT    2"])])
    assert evaluate(one("lcd_text_contains", row=0, text="count 2"), padded) == []   # 連續空白視為一個
    [msg] = evaluate(one("lcd_text_contains", row=1, text="TITLE"), r)               # 列號放錯
    assert "第 2 行是空白" in msg and "出現在第 1 行" in msg


def test_lcd_text_anywhere_and_absent():
    r = FakeResult(snapshots=[snap(1000, ["HELLO", "WORLD 5"])])
    assert evaluate(one("lcd_text_anywhere", text="world"), r) == []
    [msg] = evaluate(one("lcd_text_anywhere", text="BYE"), r)
    assert "任一行包含「BYE」" in msg and "第 1 行「HELLO」" in msg
    assert evaluate(one("lcd_text_absent", text="BYE"), r) == []
    [msg] = evaluate(one("lcd_text_absent", text="hello"), r)
    assert "不含「hello」" in msg and "第 1 行是「HELLO」" in msg
    [msg] = evaluate(one("lcd_text_anywhere", text="X"), FakeResult(snapshots=[snap(1000)]))
    assert "全空白" in msg


def test_seg_equals_and_not_equals():
    r = FakeResult(snapshots=[snap(1000, seg="   0")])
    [msg] = evaluate(one("seg_equals", value="12", at_ms=1000), r)
    assert msg == "第 1000ms：預期七段顯示 12，實際顯示 0"
    assert evaluate(one("seg_equals", value="0"), r) == []
    assert evaluate(one("seg_equals", value="0000"), r) == []                       # 前導零
    assert evaluate(one("seg_equals", value=" 0 "), r) == []
    assert evaluate(one("seg_equals", value="12"), FakeResult(snapshots=[snap(1000, seg="0012")])) == []
    assert evaluate(one("seg_equals", value="3.14"), FakeResult(snapshots=[snap(1000, seg="3.14")])) == []
    assert evaluate(one("seg_equals", value="A"), FakeResult(snapshots=[snap(1000, seg="  a ")])) == []
    [msg] = evaluate(one("seg_equals", value="1"), FakeResult(snapshots=[snap(1000, seg="    ")]))
    assert "全滅" in msg
    assert evaluate(one("seg_not_equals", value="12"), r) == []
    [msg] = evaluate(one("seg_not_equals", value="0"), r)
    assert "不顯示 0" in msg and "實際顯示 0" in msg


def test_led_kinds():
    r = FakeResult(snapshots=[snap(1000, leds=0b0101)])
    assert evaluate(one("led_equals", mask=5), r) == []
    [msg] = evaluate(one("led_equals", mask=3), r)
    assert "LED0、LED1 亮" in msg and "LED0、LED2 亮" in msg and "mask=3" in msg and "mask=5" in msg
    assert evaluate(one("led_on", led=2), r) == [] and evaluate(one("led_off", led=1), r) == []
    [msg] = evaluate(one("led_on", led=1), r)
    assert "LED1 亮" in msg
    [msg] = evaluate(one("led_off", led=0), r)
    assert "LED0 滅" in msg


def test_lcd_blank_and_not_blank():
    blank = FakeResult(snapshots=[snap(1000)])
    full = FakeResult(snapshots=[snap(1000, ["HI"])])
    assert evaluate(one("lcd_blank"), blank) == [] and evaluate(one("lcd_not_blank"), full) == []
    [msg] = evaluate(one("lcd_blank"), full)
    assert "預期 LCD 全空白" in msg and "第 1 行「HI」" in msg
    [msg] = evaluate(one("lcd_not_blank"), blank)
    assert "lcd_update" in msg


def test_changed_unchanged_kinds():
    r = FakeResult(snapshots=[snap(1000, ["A"], seg="   1"), snap(2000, ["B"], seg="   2"), snap(3000, ["B"], seg="   2")])
    assert evaluate(one("lcd_changed", from_ms=1000, to_ms=2000), r) == []
    assert evaluate(one("lcd_unchanged", from_ms=2000, to_ms=3000), r) == []
    assert evaluate(one("seg_changed", from_ms=1000, to_ms=2000), r) == []
    [msg] = evaluate(one("lcd_changed", from_ms=2000, to_ms=3000), r)
    assert msg.startswith("第 2000~3000ms：") and "LCD 內容有變化" in msg
    [msg] = evaluate(one("lcd_unchanged", from_ms=1000, to_ms=2000), r)
    assert "保持不變" in msg
    [msg] = evaluate(one("seg_changed", from_ms=2000, to_ms=3000), r)
    assert "七段顯示有變化" in msg and "一直是 2" in msg
    [msg] = evaluate(one("lcd_changed", from_ms=0, to_ms=2000), r)                   # t=0 沒有快照
    assert "沒有對應時間點" in msg


def test_led_toggles():
    events = [{"t": 100, "type": "led", "mask": 1}, {"t": 600, "type": "led", "mask": 0},
              {"t": 700, "type": "led", "mask": 0},                     # 沒有實際變化，不算
              {"t": 1100, "type": "led", "mask": 1}, {"t": 5000, "type": "led", "mask": 0}]
    r = FakeResult(events=events)
    assert evaluate(one("led_toggles", from_ms=0, to_ms=2000, min_changes=3), r) == []
    [msg] = evaluate(one("led_toggles", from_ms=0, to_ms=2000, min_changes=4), r)
    assert "至少變化 4 次" in msg and "實際只變化 3 次" in msg
    [msg] = evaluate(one("led_toggles", from_ms=2000, to_ms=3000, min_changes=1), r)
    assert "實際只變化 0 次" in msg


def test_missing_snapshot_is_failure_and_multiple_checks_accumulate():
    r = FakeResult(snapshots=[snap(2000, ["X"])])
    plan = Plan(duration_ms=3000, checks=[Check(at_ms=1000, kind="lcd_blank"),
                                          Check(at_ms=2500, kind="lcd_text_anywhere", text="Y")])
    msgs = evaluate(plan, r)
    assert len(msgs) == 2 and "沒有這個時間點的畫面快照" in msgs[0] and "「Y」" in msgs[1]


def test_evaluate_skips_when_compile_error():
    assert evaluate(one("lcd_blank"), FakeResult(exit="compile_error")) == []


# ---------------------------------------------------------------- 顯示與提示詞
def test_summaries_and_prompt():
    p = parse_plan(json.dumps(GOOD))
    lines = spec.plan_summary_lines(p)
    assert lines[0] == "需求分析：按 1 加一" and any("七段顯示 2" in l for l in lines)
    assert spec.snapshot_summary(None) == ["（沒有畫面快照）"]
    summary = spec.snapshot_summary(snap(0, ["", "HELLO"], seg="  12", leds=1))
    assert summary == ["LCD 第 2 行：「HELLO」", "七段：12", "LED：LED0 亮"]
    assert spec.snapshot_summary(snap(0))[0] == "LCD：全空白"

    msgs = spec.plan_messages("  倒數  ")
    assert [m["role"] for m in msgs] == ["system", "user"] and "倒數" in msgs[1]["content"]
    system = msgs[0]["content"]
    for kind in spec.KINDS:
        assert kind in system
    assert "300ms" in system and "N-1" in system and "30000" in system
    # 提示詞中的範例本身必須能被解析器接受
    import re
    for blob in re.findall(r"^\{\"analysis\".*\}$", system, re.M):
        ex = parse_plan(blob)
        assert ex.checks and len(ex.checks) == len(json.loads(blob)["checks"])
