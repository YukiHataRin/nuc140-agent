"""行為規格與驗證器（spec.py）的測試：解析清洗、由規格推導檢查、評估各種 kind、時間點，
以及用本機 C 編譯器跑真的模擬器的端到端測試（沒有編譯器就略過）。"""
import json
import re
from dataclasses import dataclass, field

import pytest

from nuc140_agent import spec
from nuc140_agent.spec import (Check, Plan, PlanError, derive_plan, evaluate, parse_spec, plan_times)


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


def snap(t, lcd=(), seg="    ", leds=0, lit=None, h=None, cx=..., cy=None):
    rows = [str(r).ljust(21) for r in lcd] + [" " * 21] * (8 - len(lcd))
    if lit is None:
        lit = sum(len(r.strip()) for r in rows) * 5
    d = {"t": t, "leds": leds, "seg": seg, "lcd": rows, "lcd_lit": lit,
         "lcd_hash": h or ("h" + "".join(rows)), "lcd_pending": False}
    if cx is not ...:
        d["lcd_cx"], d["lcd_cy"] = cx, cy
    return d


def one(kind, **kw):
    at = kw.pop("at_ms", 1000)
    return Plan(duration_ms=3000, checks=[Check(at_ms=at, kind=kind, **kw)])


def S(**kw) -> dict:
    """完整的規格 dict（預設值），測試只需寫出要改的欄位。"""
    d = {"analysis": "x", "behavior": "static", "trigger_key": 0, "seg": "none", "lcd_value_row": -1,
         "lcd_value_template": "", "led_toggle": -1, "start_value": 0, "step_ms": 1000,
         "end_led_flash": False, "keys": [], "shape": "none", "motion": "none", "static_texts": [],
         "down_key": 0, "on_text": "", "off_text": "", "end_texts": [], "value_min": -1, "value_max": -1}
    d.update(kw)
    return d


def kinds(plan):
    return [(c.at_ms, c.kind) for c in plan.checks]


# ---------------------------------------------------------------- schema
def test_plan_schema_is_simple_and_ordered():
    props = spec.PLAN_SCHEMA["properties"]
    assert list(props)[0] == "analysis"
    assert set(spec.PLAN_SCHEMA["required"]) == set(props) and len(props) == 17
    text = json.dumps(spec.PLAN_SCHEMA)
    for banned in ("anyOf", "oneOf", "$ref", "allOf", "pattern", "additionalProperties"):
        assert banned not in text
    assert props["behavior"]["enum"] == ["counter", "countdown", "key_display", "animation", "blink", "static",
                                         "led_chase", "toggle"]
    assert props["lcd_value_row"]["minimum"] == -1 and props["start_value"]["maximum"] == 9999
    assert props["static_texts"]["maxItems"] == 6 and props["keys"]["maxItems"] == 9
    assert spec.PLAN_RESPONSE_FORMAT["json_schema"]["strict"] is True
    assert spec.PLAN_RESPONSE_FORMAT["json_schema"]["schema"] is spec.PLAN_SCHEMA


# ---------------------------------------------------------------- parse_spec
GOOD = S(analysis="按 1 開始 60 秒倒數", behavior="countdown", trigger_key=1, seg="value", start_value=60,
         end_led_flash=True, static_texts=[{"row": 0, "text": "COUNTDOWN"}])


def test_parse_spec_normal_round_trip():
    s = parse_spec(json.dumps(GOOD, ensure_ascii=False))
    assert s.to_dict() == GOOD
    assert s.behavior == "countdown" and s.end_led_flash is True and s.static_texts == [{"row": 0, "text": "COUNTDOWN"}]


def test_parse_spec_tolerates_surrounding_text_and_fences():
    text = "好的，這是規格：\n```json\n" + json.dumps(GOOD, ensure_ascii=False) + "\n```\n以上，謝謝 {不是json}"
    assert parse_spec(text).start_value == 60
    text = '前面有個 {壞掉 的括號 ' + json.dumps(GOOD)
    assert parse_spec(text).behavior == "countdown"
    text = '{"foo": 1} ' + json.dumps(GOOD)                      # 先出現不相關的物件
    assert parse_spec(text).behavior == "countdown"


def test_parse_spec_missing_fields_use_defaults():
    s = parse_spec('{"behavior": "counter", "trigger_key": 2}')
    d = s.to_dict()
    assert d == S(analysis="", behavior="counter", trigger_key=2)
    assert parse_spec('{"analysis": "只有分析"}').behavior == "static"


def test_parse_spec_clamps_out_of_range():
    s = parse_spec(json.dumps(S(trigger_key=15, lcd_value_row=99, led_toggle=-7, start_value=123456,
                                step_ms=5, behavior="counter")))
    assert (s.trigger_key, s.lcd_value_row, s.led_toggle, s.start_value, s.step_ms) == (9, 7, -1, 9999, 100)
    s = parse_spec(json.dumps(S(trigger_key=-3, lcd_value_row=-9, led_toggle=9, step_ms=99999)))
    assert (s.trigger_key, s.lcd_value_row, s.led_toggle, s.step_ms) == (0, -1, 3, 10000)
    s = parse_spec(json.dumps(S(trigger_key="2", start_value="60", step_ms=1000.4)))     # 字串／小數也收
    assert (s.trigger_key, s.start_value, s.step_ms) == (2, 60, 1000)
    s = parse_spec(json.dumps(S(trigger_key=True, start_value=None, step_ms="快")))         # 壞型別 -> 預設
    assert (s.trigger_key, s.start_value, s.step_ms) == (0, 0, 1000)


def test_parse_spec_bad_enums_fall_back():
    s = parse_spec(json.dumps(S(behavior="teleport", seg="all", shape="star", motion="spin")))
    assert (s.behavior, s.seg, s.shape, s.motion) == ("static", "none", "none", "none")
    s = parse_spec(json.dumps(S(behavior=" Countdown ", seg="VALUE", shape="Block", motion="Bounce_Horizontal")))
    assert (s.behavior, s.seg, s.shape, s.motion) == ("countdown", "value", "block", "bounce_horizontal")


def test_parse_spec_keys_texts_template_and_bool():
    s = parse_spec(json.dumps(S(keys=[1, "2", 0, 10, 3.0, "x", None, 5], end_led_flash="true",
                                lcd_value_template="KEY { N }")))
    assert s.keys == [1, 2, 3, 5] and s.end_led_flash is True and s.lcd_value_template == "KEY {n}"
    assert parse_spec(json.dumps(S(keys=list(range(1, 10)) * 3))).keys == list(range(1, 10))
    assert parse_spec(json.dumps(S(lcd_value_template="KEY"))).lcd_value_template == ""      # 沒有 {n}：視同沒指定
    assert parse_spec(json.dumps(S(end_led_flash="no"))).end_led_flash is False
    texts = [{"row": 1, "text": "A"}, {"row": 1, "text": "A"}, {"row": 99, "text": "B"}, {"row": 2, "text": ""},
             {"row": "x", "text": "C"}, "壞", {"row": 3, "text": "一二三四五六七八九十一二三四五六七八九十一二三"}] \
        + [{"row": 4, "text": f"T{i}"} for i in range(10)]
    s = parse_spec(json.dumps(S(static_texts=texts), ensure_ascii=False))
    assert len(s.static_texts) == 6
    assert s.static_texts[0] == {"row": 1, "text": "A"} and s.static_texts[1] == {"row": 7, "text": "B"}
    assert len(s.static_texts[2]["text"]) == 21 and s.static_texts[2]["row"] == 3        # 超過 21 字截斷


@pytest.mark.parametrize("text", ["", "完全不是 JSON", "{壞掉", "[1,2,3]", '{"foo": 1}', None, 123])
def test_parse_spec_garbage_raises(text):
    with pytest.raises(PlanError):
        parse_spec(text)


# ---------------------------------------------------------------- derive_plan
def test_derive_counter_key_counter_style():
    """key_counter 風格：按 1 七段加一、LED0 切換、第 1 行標題。"""
    p = derive_plan(S(behavior="counter", trigger_key=1, seg="value", led_toggle=0,
                      static_texts=[{"row": 0, "text": "BUTTON COUNT"}]))
    assert p.keys == [(500, 1), (1500, 1), (2500, 1)]
    assert p.duration_ms == 4000
    by = [(c.at_ms, c.kind, c.value or c.led) for c in p.checks]
    assert (300, "lcd_text_contains", None) in [(a, k, None) for a, k, _ in by]
    assert (800, "seg_equals", "1") in by and (1800, "seg_equals", "2") in by and (2800, "seg_equals", "3") in by
    assert (800, "led_on", 0) in by and (1800, "led_off", 0) in by and (2800, "led_on", 0) in by
    texts = [c for c in p.checks if c.kind == "lcd_text_contains"]
    assert [c.at_ms for c in texts] == [300, 2800] and texts[0].row == 0 and texts[0].text == "BUTTON COUNT"
    assert p.spec["behavior"] == "counter" and p.to_dict()["spec"] == p.spec
    assert [t for t in plan_times(p)[2]] == [300, 800, 1800, 2800]


def test_derive_counter_start_value_and_lcd_rows():
    p = derive_plan(S(behavior="counter", trigger_key=2, start_value=10, lcd_value_row=1))
    nums = [c for c in p.checks if c.kind == "lcd_row_number"]
    assert [(c.at_ms, c.row, c.lo, c.hi, c.text) for c in nums] == [(800, 1, 11, 11, None), (1800, 1, 12, 12, None),
                                                                    (2800, 1, 13, 13, None)]
    p = derive_plan(S(behavior="counter", trigger_key=2, seg="value", lcd_value_row=1, lcd_value_template="COUNT {n}"))
    eq = [c for c in p.checks if c.kind == "lcd_text_equals"]
    assert [(c.row, c.text) for c in eq] == [(1, "COUNT 1"), (1, "COUNT 2"), (1, "COUNT 3")]
    assert [c.value for c in p.checks if c.kind == "seg_equals"] == ["1", "2", "3"]


def test_derive_counter_auto_without_key():
    p = derive_plan(S(behavior="counter", trigger_key=0, seg="value", step_ms=1000))
    assert p.keys == [] and [c.at_ms for c in p.checks] == [1300, 2300, 3300]
    assert [c.value for c in p.checks] == ["1", "2", "3"] and p.duration_ms == 4000
    fast = derive_plan(S(behavior="counter", seg="value", step_ms=100))          # 檢查時間跟著步長縮小
    assert [c.at_ms for c in fast.checks] == [150, 250, 350]


def test_derive_countdown_60s_with_end_flash():
    p = derive_plan(S(behavior="countdown", trigger_key=1, seg="value", start_value=60, end_led_flash=True))
    assert p.keys == [(500, 1)] and p.duration_ms == 500 + 60000 + 6500
    c = p.checks
    assert (c[0].kind, c[0].from_ms, c[0].to_ms) == ("seg_unchanged", 100, 450)
    steps = [(x.at_ms, x.lo, x.hi) for x in c if x.kind == "seg_in_range"]
    assert steps == [(1800, 58, 59), (2800, 57, 58), (3800, 56, 57), (4800, 55, 56), (62000, 0, 0)]
    t = [x for x in c if x.kind == "led_toggles"][0]
    assert (t.from_ms, t.to_ms, t.min_changes) == (60500, 65500, 3)
    assert plan_times(p)[2] == [100, 450, 1800, 2800, 3800, 4800, 62000]


def test_derive_countdown_auto_start_and_lcd_template_and_small_start():
    p = derive_plan(S(behavior="countdown", seg="value", start_value=10, step_ms=1000))
    assert p.keys == [] and p.checks[0].kind == "seg_in_range" and p.checks[0].at_ms == 1300
    assert [x.at_ms for x in p.checks][-1] == 11500 and p.duration_ms == 16500          # 沒有 seg_unchanged
    p = derive_plan(S(behavior="countdown", trigger_key=3, lcd_value_row=2, lcd_value_template="TIME {n}",
                      start_value=2))
    assert p.checks[0].kind == "lcd_unchanged"                                          # 只有 LCD 顯示數值
    rows = [c for c in p.checks if c.kind == "lcd_row_number"]
    assert [(c.at_ms, c.lo, c.hi, c.text) for c in rows] == [(1800, 0, 1, "TIME {n}")]      # 範圍：用樣板 + 區間
    exact = [c for c in p.checks if c.kind == "lcd_text_equals"]                            # 單一值：直接比對整列
    assert [(c.at_ms, c.row, c.text) for c in exact] == [(2800, 2, "TIME 0"), (4000, 2, "TIME 0")]


def test_derive_countdown_duration_cap():
    p = derive_plan(S(behavior="countdown", trigger_key=1, seg="value", start_value=9999, end_led_flash=True))
    assert p.duration_ms <= spec.MAX_DURATION_MS == 180000
    assert [c.at_ms for c in p.checks if c.kind == "seg_in_range"] == [1800, 2800, 3800, 4800]   # 只做前 4 步
    assert not any(c.kind == "led_toggles" for c in p.checks)
    ok = derive_plan(S(behavior="countdown", trigger_key=1, seg="value", start_value=170))
    assert ok.duration_ms == 500 + 170000 + 6500 and ok.checks[-1].at_ms == 500 + 170000 + 1500
    assert all(c.at_ms <= ok.duration_ms for c in ok.checks)


def test_derive_key_display_keys_1_to_9():
    p = derive_plan(S(behavior="key_display", seg="value", lcd_value_row=3, lcd_value_template="KEY {n}",
                      keys=list(range(1, 10))))
    assert p.keys == [(500 + 1000 * i, i + 1) for i in range(9)] and p.duration_ms == 8500 + 1500
    assert [(c.at_ms, c.value) for c in p.checks if c.kind == "seg_equals"] == [(800 + 1000 * i, str(i + 1))
                                                                              for i in range(9)]
    assert [c.text for c in p.checks if c.kind == "lcd_text_equals"] == [f"KEY {i}" for i in range(1, 10)]
    p2 = derive_plan(S(behavior="key_display", lcd_value_row=1, keys=[5, 7]))
    assert [(c.kind, c.row, c.lo, c.hi) for c in p2.checks] == [("lcd_row_number", 1, 5, 5), ("lcd_row_number", 1, 7, 7)]
    assert derive_plan(S(behavior="key_display", seg="value")).keys == [(500, 1), (1500, 2), (2500, 3)]   # keys 空 -> 預設


def test_derive_animation_bounce_block():
    p = derive_plan(S(behavior="animation", shape="block", motion="bounce_horizontal"))
    assert p.keys == [] and p.duration_ms == 12000
    lit = p.checks[0]
    assert (lit.at_ms, lit.kind, lit.min_lit) == (500, "lcd_lit_at_least", 9)
    ch = [c for c in p.checks if c.kind == "lcd_changed"][0]
    mv = [c for c in p.checks if c.kind == "lcd_moves"][0]
    assert (ch.from_ms, ch.to_ms) == (1000, 11500) and (mv.from_ms, mv.to_ms) == (1000, 11500)
    assert (mv.axis, mv.min_range_px, mv.reverses) == ("horizontal", 30, True)
    times = plan_times(p)[2]
    assert times[0] == 500 and 1000 in times and 11500 in times and 1250 in times
    assert len([t for t in times if 1000 <= t <= 11500]) == 43          # 每 250ms 一張


def test_derive_animation_variants():
    p = derive_plan(S(behavior="animation", shape="line", motion="vertical"))
    mv = [c for c in p.checks if c.kind == "lcd_moves"][0]
    assert (mv.axis, mv.min_range_px, mv.reverses) == ("vertical", 15, False)
    assert p.checks[0].min_lit == 8
    dot = derive_plan(S(behavior="animation", shape="dot"))
    assert [(c.kind, c.min_lit) for c in dot.checks] == [("lcd_lit_at_least", 1)]
    after_key = derive_plan(S(behavior="animation", trigger_key=5, shape="block", motion="horizontal"))
    assert after_key.keys == [(500, 5)] and after_key.checks[0].at_ms == 1000
    assert after_key.checks[1].from_ms == 1500 and after_key.duration_ms == 12500


def test_derive_blink_and_static():
    p = derive_plan(S(behavior="blink", led_toggle=0))
    t = p.checks[0]
    assert (t.kind, t.from_ms, t.to_ms, t.min_changes) == ("led_toggles", 1000, 5000, 4) and p.duration_ms == 5500
    p = derive_plan(S(behavior="blink", shape="block"))
    assert [c.kind for c in p.checks] == ["lcd_changed"]
    p = derive_plan(S(behavior="blink", trigger_key=2, led_toggle=1))
    assert p.keys == [(500, 2)] and (p.checks[0].from_ms, p.checks[0].to_ms) == (1500, 5500)
    p = derive_plan(S(behavior="static", static_texts=[{"row": 0, "text": "HELLO"}, {"row": 3, "text": "WORLD"}]))
    assert p.keys == [] and [(c.at_ms, c.row, c.text) for c in p.checks] == [(300, 0, "HELLO"), (300, 3, "WORLD")]
    assert derive_plan(S()).checks == []                        # static 且沒有固定文字：沒有檢查
    p = derive_plan(S(behavior="static", trigger_key=4, static_texts=[{"row": 0, "text": "HI"}]))
    assert p.keys == [(500, 4)] and [c.at_ms for c in p.checks] == [300, 800]          # 按鍵後再檢查一次


def test_derive_limits_and_dedupe():
    texts = [{"row": i % 8, "text": f"T{i}"} for i in range(6)]
    p = derive_plan(S(behavior="key_display", seg="value", lcd_value_row=7, keys=list(range(1, 10)),
                      static_texts=texts))
    assert len(p.checks) <= spec.MAX_CHECKS == 24
    assert sum(1 for c in p.checks if c.kind == "seg_equals") == 9      # 先丟掉固定文字的重複檢查，數值檢查保留
    assert all(c.at_ms <= p.duration_ms for c in p.checks)
    dup = derive_plan(S(static_texts=[{"row": 0, "text": "A"}, {"row": 0, "text": "A"}]))
    assert len(dup.checks) == 1


def test_derive_accepts_dict_garbage_and_spec_object():
    assert derive_plan({}).checks == [] and derive_plan({"behavior": "nope"}).spec["behavior"] == "static"
    s = parse_spec(json.dumps(GOOD))
    assert derive_plan(s).to_dict() == derive_plan(GOOD).to_dict()
    d = derive_plan(GOOD).to_dict()
    assert list(d) == ["analysis", "spec", "scenario", "checks"] and d["spec"]["start_value"] == 60
    assert json.loads(json.dumps(d, ensure_ascii=False)) == d
    assert list(Plan().to_dict()) == ["analysis", "scenario", "checks"]       # 沒有規格時維持舊格式


# ---------------------------------------------------------------- plan_times
def test_plan_times_basic():
    p = Plan(duration_ms=4000, keys=[(800, 2)], checks=[
        Check(at_ms=1200, kind="seg_equals", value="1"),
        Check(at_ms=1200, kind="led_on", led=1),
        Check(at_ms=3000, kind="lcd_changed", from_ms=1000, to_ms=3000),
        Check(at_ms=2000, kind="led_toggles", from_ms=0, to_ms=2000, min_changes=2)])
    keys, dur, snaps = plan_times(p)
    assert keys == [(800, 2)] and dur == 4000
    assert snaps == [1000, 1200, 3000]                  # led_toggles 用事件，不拍快照


def test_plan_times_dense_and_long_durations():
    p = Plan(duration_ms=180000, checks=[Check(at_ms=179500, kind="lcd_moves", from_ms=1000, to_ms=179500,
                                               axis="horizontal", min_range_px=30, reverses=True),
                                         Check(at_ms=500, kind="lcd_lit_at_least", min_lit=9)])
    _, dur, snaps = plan_times(p)
    assert dur == 180000 and len(snaps) <= spec.MAX_SNAPSHOTS and snaps == sorted(set(snaps))
    assert snaps[0] == 500 and 1000 in snaps and 179500 in snaps
    gaps = {b - a for a, b in zip(snaps[1:], snaps[2:])}
    assert min(gaps) > 250                              # 長視窗拉大取樣間隔，不超過模擬器的快照上限
    short = Plan(duration_ms=3000, checks=[Check(at_ms=2000, kind="lcd_moves", from_ms=1000, to_ms=2000,
                                                 axis="vertical", min_range_px=15, reverses=False)])
    assert plan_times(short)[2] == [1000, 1250, 1500, 1750, 2000]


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



# ---------------------------------------------------------------- 新 kind 的評估
def countdown_trace(start=60, per_step=1, key_t=500, step=1000, until=70000, ts=None):
    """依時間產生倒數程式的七段快照：按鍵後每 step 毫秒減 per_step；到 0 為止。"""
    out = []
    for t in ts:
        if t < key_t:
            out.append(snap(t, seg="    "))
            continue
        v = max(0, start - ((t - key_t) // step) * per_step)
        out.append(snap(t, seg=str(v).rjust(4)))
    return out


def test_countdown_correct_program_passes_and_five_per_second_fails():
    """重現實測：正確的倒數（60,59,58…）要通過；每秒少 5 的壞程式要失敗。"""
    p = derive_plan(S(behavior="countdown", trigger_key=1, seg="value", start_value=60, end_led_flash=True))
    _, dur, ts = plan_times(p)
    flash = [{"t": 60500 + 250 * i, "type": "led", "mask": i % 2 ^ 1} for i in range(8)]
    good = FakeResult(duration_ms=dur, snapshots=countdown_trace(ts=ts), events=flash)
    assert evaluate(p, good) == []
    bad = FakeResult(duration_ms=dur, snapshots=countdown_trace(ts=ts, per_step=5), events=flash)
    msgs = evaluate(p, bad)
    assert msgs and msgs[0] == "第 1800ms：預期七段顯示在 58~59 之間，實際顯示 55"
    assert len(msgs) == 4                              # 前 4 步都失敗；之後數字剛好倒數到 0，終點檢查通過
    nolead = FakeResult(duration_ms=dur, snapshots=countdown_trace(ts=ts), events=[])
    [m] = evaluate(p, nolead)
    assert "預期 LED 至少變化 3 次，實際只變化 0 次" in m


def test_seg_in_range_message_and_boundaries():
    r = FakeResult(snapshots=[snap(1500, seg="  60"), snap(1600, seg="  58"), snap(1700, seg="  59"),
                              snap(1800, seg="  A  "), snap(1900, seg="    "), snap(2000, seg="0059")])
    c = lambda t: one("seg_in_range", at_ms=t, lo=58, hi=59)       # noqa: E731
    [m] = evaluate(c(1500), r)
    assert m == "第 1500ms：預期七段顯示在 58~59 之間，實際顯示 60"
    assert evaluate(c(1600), r) == [] and evaluate(c(1700), r) == [] and evaluate(c(2000), r) == []   # 含前導零
    assert "實際顯示 A" in evaluate(c(1800), r)[0] and "（全滅）" in evaluate(c(1900), r)[0]
    [m] = evaluate(one("seg_in_range", at_ms=1500, lo=0, hi=0), r)
    assert m == "第 1500ms：預期七段顯示 0，實際顯示 60"


def test_seg_unchanged_kind():
    r = FakeResult(snapshots=[snap(100, seg="  60"), snap(450, seg="  60"), snap(600, seg="  59")])
    assert evaluate(one("seg_unchanged", from_ms=100, to_ms=450), r) == []
    [m] = evaluate(one("seg_unchanged", from_ms=100, to_ms=600), r)
    assert m.startswith("第 100~600ms：預期七段顯示保持不變") and "從 60 變成 59" in m
    [m] = evaluate(one("seg_unchanged", from_ms=0, to_ms=450), r)
    assert "沒有對應時間點" in m


def test_lcd_text_equals_kind():
    r = FakeResult(snapshots=[snap(1000, ["TITLE", "KEY 3", "KEY    3 ", "KEY 1-KEY 3"])])
    assert evaluate(one("lcd_text_equals", row=1, text="KEY 3"), r) == []
    assert evaluate(one("lcd_text_equals", row=2, text="key 3"), r) == []               # 連續空白、大小寫不計
    [m] = evaluate(one("lcd_text_equals", row=3, text="KEY 3"), r)
    assert m == "第 1000ms：預期 LCD 第 4 行是「KEY 3」，實際第 4 行是「KEY 1-KEY 3」（第 2、3 行才是「KEY 3」，列號可能放錯）"
    [m] = evaluate(one("lcd_text_equals", row=5, text="X"), r)
    assert "實際第 6 行是空白" in m


def test_lcd_row_number_kind_catches_overlap_and_wrong_row():
    """重現實測：「KEY 1-KEY 5」疊字、次數放錯行都要失敗。"""
    overlap = FakeResult(snapshots=[snap(1000, ["TITLE", "KEY 1-KEY 5"])])
    [m] = evaluate(one("lcd_row_number", row=1, lo=5, hi=5), overlap)
    assert m == "第 1000ms：預期 LCD 第 2 行只含數字 5，實際第 2 行是「KEY 1-KEY 5」"
    ok = FakeResult(snapshots=[snap(1000, ["COUNT TEST", "5", "KEY 3"])])
    assert evaluate(one("lcd_row_number", row=1, lo=5, hi=5), ok) == []
    wrong_row = FakeResult(snapshots=[snap(1000, ["5", "HELLO"])])               # 數字放在第 1 行
    [m] = evaluate(one("lcd_row_number", row=1, lo=5, hi=5), wrong_row)
    assert "第 2 行含數字 5" in m and "沒有數字" in m and "第 1 行有這個數字，列號可能放錯" in m
    off = FakeResult(snapshots=[snap(1000, ["", "COUNT 4"])])
    [m] = evaluate(one("lcd_row_number", row=1, lo=5, hi=5), off)
    assert "預期 LCD 第 2 行的數字是 5，實際第 2 行是「COUNT 4」" in m
    rng = one("lcd_row_number", row=1, lo=58, hi=59)
    assert evaluate(rng, FakeResult(snapshots=[snap(1000, ["", "  59"])])) == []
    assert "58~59" in evaluate(rng, FakeResult(snapshots=[snap(1000, ["", "  60"])]))[0]


def test_lcd_row_number_with_template():
    c = lambda **kw: one("lcd_row_number", row=0, text="TIME {n} S", **kw)       # noqa: E731
    r = FakeResult(snapshots=[snap(1000, ["TIME   59 s"])])
    assert evaluate(c(lo=58, hi=59), r) == []
    [m] = evaluate(c(lo=57, hi=58), r)
    assert "符合「TIME {n} S」" in m and "57~58" in m and "「TIME   59 s」" in m
    [m] = evaluate(c(lo=58, hi=59), FakeResult(snapshots=[snap(1000, ["59"])]))      # 沒照樣板
    assert "符合「TIME {n} S」" in m


def test_lcd_lit_at_least_kind_single_pixel_block_fails():
    """重現實測：單一像素的「方塊」要失敗。"""
    c = one("lcd_lit_at_least", at_ms=500, min_lit=9, text="方塊")
    [m] = evaluate(c, FakeResult(snapshots=[snap(500, lit=1)]))
    assert m == "第 500ms：預期畫面上有至少 9 個圖形亮點（方塊），實際只有 1 個"
    [m] = evaluate(c, FakeResult(snapshots=[snap(500, lit=0)]))
    assert "實際只有 0 個" in m and "lcd_update" in m
    assert evaluate(c, FakeResult(snapshots=[snap(500, lit=64)])) == []
    assert evaluate(c, FakeResult(snapshots=[snap(500, lit=9)])) == []


def _moves(axis="horizontal", min_range=30, reverses=True, a=1000, b=3000):
    return Plan(duration_ms=4000, checks=[Check(at_ms=b, kind="lcd_moves", from_ms=a, to_ms=b, axis=axis,
                                                min_range_px=min_range, reverses=reverses)])


def test_lcd_moves_bounce_passes_and_one_way_fails():
    xs = [10, 40, 80, 110, 80, 40, 10, 40, 80]
    bounce = FakeResult(snapshots=[snap(1000 + 250 * i, cx=x, cy=32.0) for i, x in enumerate(xs)])
    assert evaluate(_moves(), bounce) == []
    one_way = FakeResult(snapshots=[snap(1000 + 250 * i, cx=10.0 + 12 * i, cy=32.0) for i in range(9)])
    [m] = evaluate(_moves(), one_way)
    assert "預期亮點在水平方向來回移動（範圍至少 30px 並轉向）" in m and "沒有轉向" in m and "10~106" in m
    assert evaluate(_moves(reverses=False), one_way) == []                       # 只要求移動
    wrap = FakeResult(snapshots=[snap(1000 + 250 * i, cx=float(x), cy=32.0)
                                 for i, x in enumerate([10, 50, 90, 120, 10, 50, 90, 120, 10])])
    assert "沒有轉向" in evaluate(_moves(), wrap)[0]                                # 鋸齒環繞不算彈跳


def test_lcd_moves_stuck_dot_message_and_vertical():
    stuck = FakeResult(snapshots=[snap(1000 + 250 * i, cx=63.0 + (i % 2), cy=32.0) for i in range(9)])
    [m] = evaluate(_moves(), stuck)
    assert m == ("第 1000~3000ms：預期亮點在水平方向來回移動（範圍至少 30px 並轉向），"
                 "實際重心 x 只在 63~64 之間")
    down = FakeResult(snapshots=[snap(1000 + 250 * i, cx=64.0, cy=5.0 + 6 * i) for i in range(9)])
    assert evaluate(_moves("vertical", 15, False), down) == []
    [m] = evaluate(_moves("horizontal", 30, False), down)
    assert "預期亮點在水平方向移動（範圍至少 30px）" in m and "x 只在 64~64" in m
    [m] = evaluate(_moves("vertical", 60, False), down)
    assert "垂直方向" in m and "y 只在 5~53" in m


def test_lcd_moves_no_lit_pixels_and_graceful_degradation():
    blank = FakeResult(snapshots=[snap(1000 + 250 * i, cx=None, cy=None) for i in range(9)])
    [m] = evaluate(_moves(), blank)
    assert "畫面上沒有任何亮點" in m
    old = FakeResult(snapshots=[snap(1000 + 250 * i) for i in range(9)])           # 舊格式：沒有 lcd_cx
    assert "lcd_cx" not in old.snapshots[0] and evaluate(_moves(), old) == []       # 缺資料：略過、視為通過
    some = FakeResult(snapshots=[snap(1000, cx=None, cy=None)] + [snap(1250 + 250 * i, cx=10.0 + 40 * i, cy=1.0)
                                                                  for i in range(4)])
    assert evaluate(_moves(reverses=False), some) == []                            # 部分快照空白不影響
    out_of_window = FakeResult(snapshots=[snap(500, cx=0.0, cy=0.0), snap(3500, cx=99.0, cy=0.0)])
    assert evaluate(_moves(), out_of_window) == []                                 # 視窗內沒有資料：略過


def test_describe_check_new_kinds():
    plan = derive_plan(S(behavior="animation", shape="block", motion="bounce_horizontal",
                         static_texts=[{"row": 0, "text": "HI"}]))
    text = "\n".join(spec.describe_check(c) for c in plan.checks)
    assert "500ms：LCD 至少 9 個亮點（方塊）" in text
    assert "1000~11500ms：亮點在水平方向來回移動（範圍至少 30px 並轉向）" in text
    cd = derive_plan(S(behavior="countdown", trigger_key=1, seg="value", lcd_value_row=1, lcd_value_template="T {n}",
                       start_value=5, end_led_flash=True))
    text = "\n".join(spec.describe_check(c) for c in cd.checks)
    assert "七段顯示保持不變" in text and "七段顯示在 3~4 之間" in text and "七段顯示 0" in text
    assert "符合「T {n}」且數字為 3~4" in text and "LED 至少變化 3 次" in text
    kd = derive_plan(S(behavior="key_display", lcd_value_row=1, keys=[2], lcd_value_template="K{n}"))
    assert "LCD 第 2 行內容為「K2」" in spec.describe_check(kd.checks[0])
    assert "LCD 第 2 行只含數字 2" in spec.describe_check(derive_plan(S(behavior="key_display", lcd_value_row=1,
                                                                        keys=[2])).checks[0])


# ---------------------------------------------------------------- 顯示與提示詞
def test_summaries_and_prompt():
    p = derive_plan(GOOD)
    lines = spec.plan_summary_lines(p)
    assert lines[0] == "需求分析：按 1 開始 60 秒倒數"
    assert lines[1].startswith("行為規格：behavior=countdown、trigger_key=1、七段顯示數值、start_value=60")
    assert "結束 LED 閃爍" in lines[1] and "第 1 行固定文字「COUNTDOWN」" in lines[1]
    assert any("七段顯示在 58~59 之間" in l for l in lines) and any("模擬按鍵：500ms 按 1" in l for l in lines)
    assert spec.plan_dict_summary_lines(p.to_dict()) == lines                 # 由 plan.json 重建的摘要相同
    assert spec.snapshot_summary(None) == ["（沒有畫面快照）"]
    summary = spec.snapshot_summary(snap(0, ["", "HELLO"], seg="  12", leds=1))
    assert summary == ["LCD 第 2 行：「HELLO」", "七段：12", "LED：LED0 亮"]
    assert spec.snapshot_summary(snap(0))[0] == "LCD：全空白"
    assert spec.spec_highlights(None) == "（沒有規格）"

    msgs = spec.plan_messages("  倒數  ")
    assert [m["role"] for m in msgs] == ["system", "user"] and "倒數" in msgs[1]["content"]
    system = msgs[0]["content"]
    for field_name in spec.PLAN_SCHEMA["properties"]:
        assert field_name in system
    for b in spec.BEHAVIORS:
        assert b in system
    assert "N-1" in system and "不要發明需求" in system and "不要自己推算預期值" in system
    # 提示詞中的範例本身必須能被解析器接受，而且推導得出檢查
    blobs = re.findall(r"^\{\"analysis\".*\}$", system, re.M)
    assert len(blobs) == 5
    for blob in blobs:
        raw = json.loads(blob)
        assert set(raw) == set(spec.PLAN_SCHEMA["properties"]) and list(raw)[0] == "analysis"
        s = parse_spec(blob)
        assert {k: s.to_dict()[k] for k in raw} == raw and derive_plan(s).checks


# ---------------------------------------------------------------- 端到端：真的用本機 C 編譯器跑模擬器
def _host_cc():
    try:
        from nuc140_agent import sim
        return sim, sim.find_host_cc()
    except Exception:
        return None, None


def _run(plan: Plan, app: str):
    sim, cc = _host_cc()
    if not cc:
        pytest.skip("找不到主機 C 編譯器，略過端到端模擬測試")
    keys, dur, snaps = plan_times(plan)
    snaps = sorted(set(snaps) | {dur - 1})
    return sim.run_sim(app, keys=keys, duration_ms=dur, snapshots=snaps, timeout=60, cc=cc)


COUNTDOWN_OK = """#include "nuc140_hal.h"
int main(void)
{
    hal_init();
    while (key_get() != 1) { }
    for (int n = 60; n >= 0; n--) { seg7_show(n); delay_ms(1000); }
    for (;;) { led_toggle(0); delay_ms(250); }
}
"""
COUNTDOWN_BAD = COUNTDOWN_OK.replace("int n = 60; n >= 0; n--", "int n = 60; n >= 0; n -= 5")


def test_e2e_countdown_correct_passes_and_five_per_second_fails():
    p = derive_plan(S(behavior="countdown", trigger_key=1, seg="value", start_value=60, end_led_flash=True))
    good = _run(p, COUNTDOWN_OK)
    assert good.exit == "ok"
    assert evaluate(p, good) == []
    bad = _run(p, COUNTDOWN_BAD)
    msgs = evaluate(p, bad)
    assert msgs and "預期七段顯示在 58~59 之間，實際顯示 55" in msgs[0]


COUNTER_OK = """#include "nuc140_hal.h"
int main(void)
{
    int n = 0;
    hal_init();
    lcd_text(0, 0, "BUTTON COUNT");
    lcd_update();
    for (;;) {
        if (key_get() == 1) {
            n++;
            seg7_show(n);
            led_toggle(0);
            lcd_printf(1, 0, "KEY 1 COUNT %d", n);
            lcd_update();
        }
    }
}
"""


def test_e2e_counter_with_title_led_and_lcd_row():
    p = derive_plan(S(behavior="counter", trigger_key=1, seg="value", led_toggle=0, lcd_value_row=1,
                      lcd_value_template="KEY 1 COUNT {n}", static_texts=[{"row": 0, "text": "BUTTON COUNT"}]))
    assert evaluate(p, _run(p, COUNTER_OK)) == []
    bad = COUNTER_OK.replace('lcd_printf(1, 0,', 'lcd_printf(2, 0,')                  # 次數放錯行
    msgs = evaluate(p, _run(p, bad))
    assert msgs and "預期 LCD 第 2 行是「KEY 1 COUNT 1」" in msgs[0] and "列號可能放錯" in msgs[0]


def _has_geometry(result) -> bool:
    return bool(result.snapshots) and "lcd_cx" in result.snapshots[-1] and any(
        s.get("lcd_cx") is not None for s in result.snapshots)


BOUNCE_OK = """#include "nuc140_hal.h"
int main(void)
{
    int x = 0, dx = 2;
    hal_init();
    for (;;) {
        lcd_clear();
        lcd_fill_rect(x, 28, 8, 8, 1);
        lcd_update();
        x += dx;
        if (x <= 0 || x >= 120) dx = -dx;
        delay_ms(20);
    }
}
"""
BOUNCE_WRAP = BOUNCE_OK.replace("if (x <= 0 || x >= 120) dx = -dx;", "if (x >= 120) x = 0;")
BOUNCE_PIXEL = """#include "nuc140_hal.h"
int main(void)
{
    hal_init();
    lcd_pixel(64, 32, 1);
    lcd_update();
    for (;;) delay_ms(100);
}
"""


def test_e2e_bouncing_block_real_sim():
    p = derive_plan(S(behavior="animation", shape="block", motion="bounce_horizontal"))
    good = _run(p, BOUNCE_OK)
    if not _has_geometry(good):
        pytest.skip("模擬器快照還沒有 lcd_cx／lcd_bbox（代理 S 尚未完成），略過方塊彈跳端到端測試")
    assert good.exit == "ok" and evaluate(p, good) == []
    msgs = evaluate(p, _run(p, BOUNCE_PIXEL))                                       # 單一像素冒充方塊
    assert any("預期畫面上有至少 9 個圖形亮點（方塊），實際只有 1 個" in m for m in msgs)
    assert any("預期 LCD 內容有變化" in m for m in msgs)
    assert any("沒有轉向" in m or "只在" in m for m in evaluate(p, _run(p, BOUNCE_WRAP)))   # 環繞不是彈跳


def test_lit_and_moves_prefer_graphic_only_fields():
    """有標題文字時，lcd_lit 會被文字灌水：lit_at_least 與 lcd_moves 要改看只含圖形的欄位。"""
    from nuc140_agent.sim import SimResult
    snaps = [{"t": t, "leds": 0, "seg": "", "lcd": [""] * 8, "lcd_lit": 90, "lcd_hash": str(t),
              "lcd_pending": False, "lcd_cx": 30.0, "lcd_cy": 20.0,      # 文字把重心拉在原地
              "lcd_gfx_lit": 1, "lcd_gfx_cx": 10.0 + t / 50, "lcd_gfx_cy": 40.0}
             for t in range(0, 2000, 250)]
    res = SimResult(exit="ok", duration_ms=2000, events=[], snapshots=snaps)
    plan = Plan(duration_ms=2000, checks=[
        Check(at_ms=500, kind="lcd_lit_at_least", min_lit=9, text="方塊")])
    msgs = evaluate(plan, res)
    assert len(msgs) == 1 and "只有 1 個" in msgs[0]                    # 單像素不能因文字亮點而過關
    plan2 = Plan(duration_ms=2000, checks=[
        Check(at_ms=2000, kind="lcd_moves", from_ms=250, to_ms=1750, axis="horizontal", min_range_px=20)])
    assert evaluate(plan2, res) == []                                    # 圖形重心有移動（x 從 15 到 45）


# ---------------------------------------------------------------- 列號問題：指到哪一行程式碼的修改指示
def _tw(line, row, text, distinct=1, x=0, count=1):
    return {"line": line, "row": row, "x": x, "text": text, "count": count, "distinct": distinct}


def _plan_counter():
    sp = {"behavior": "counter", "lcd_value_row": 2, "lcd_value_template": "", "seg": "value", "trigger_key": 1,
          "static_texts": [{"row": 0, "text": "BUTTON COUNT"}]}
    return Plan(duration_ms=3000, keys=[(500, 1)], checks=[], spec=sp)


def test_site_hints_point_to_wrong_row_and_extra_text_lines():
    from nuc140_agent.sim import SimResult
    res = SimResult(exit="ok", duration_ms=3000, text_writes=[
        _tw(7, 0, "BUTTON COUNT"), _tw(8, 2, "Press 1 to toggle LED0"), _tw(15, 4, "Count: 3", distinct=3, count=3)])
    fails = ["第 1800ms：預期 LCD 第 3 行的數字是 2，實際第 3 行是「PRESS 1 TO TOGGLE LED」"]
    hs = spec.site_hints(_plan_counter(), res, fails)
    text = "\n".join(hs)
    assert "app.c 第 15 行" in text and "第 5 行" in text and "改成 2" in text         # 數值寫在 row 4，要改成 row 2
    assert "app.c 第 8 行" in text and "需求沒有要求的文字" in text and "Press 1 to toggle LED0" in text
    assert "app.c 第 7 行" not in text                                                  # 要求的標題文字不能被點名


def test_site_hints_static_text_on_wrong_row_and_silence_without_failure():
    from nuc140_agent.sim import SimResult
    sp = {"static_texts": [{"row": 0, "text": "KEY PRESSED"}], "lcd_value_row": -1}
    plan = Plan(duration_ms=1000, spec=sp)
    res = SimResult(exit="ok", duration_ms=1000, text_writes=[_tw(6, 2, "KEY PRESSED")])
    hs = spec.site_hints(plan, res, ["第 300ms：預期 LCD 第 1 行包含「KEY PRESSED」，實際第 1 行是空白"])
    assert len(hs) == 1 and "app.c 第 6 行" in hs[0] and "改成 0" in hs[0]
    assert spec.site_hints(plan, res, ["與 LCD 列無關的失敗"]) == []                     # 沒有對應的 LCD 失敗就不提示
    assert spec.site_hints(None, res, ["x"]) == [] and spec.site_hints(plan, SimResult("ok", 1), ["x"]) == []


# ---------------------------------------------------------------- 依題目修正規格、新行為、涵蓋提醒
def _plan_for(task: str, **wrong):
    """模擬小模型填錯規格：用 wrong 覆蓋後交給 reconcile_spec，回傳 (規格, 說明, 計畫)。"""
    fixed, notes = spec.reconcile_spec(task, spec.clean_spec(S(**wrong)))
    plan = derive_plan(fixed)
    plan.gaps = spec.coverage_gaps(task, plan)
    return fixed, notes, plan


def test_reconcile_vertical_motion_overrides_wrong_horizontal():
    fixed, notes, plan = _plan_for("LCD上畫一個小方塊在畫面中上下來回移動，碰到上下邊界就反向",
                                   behavior="animation", shape="block", motion="bounce_horizontal")
    assert fixed.motion == "bounce_vertical" and notes
    mv = [c for c in plan.checks if c.kind == "lcd_moves"][0]
    assert (mv.axis, mv.reverses, mv.min_range_px) == ("vertical", True, 15)


def test_reconcile_keeps_correct_horizontal_and_ignores_unrelated_task():
    fixed, notes, _ = _plan_for("方塊左右彈跳", behavior="animation", shape="block", motion="bounce_horizontal")
    assert fixed.motion == "bounce_horizontal" and notes == []
    fixed, notes, _ = _plan_for("按 1 計數", behavior="counter", trigger_key=1, seg="value")
    assert notes == [] and fixed.behavior == "counter"


def test_reconcile_led_chase_adds_static_text_and_checks_leds():
    fixed, notes, plan = _plan_for("四顆LED做跑馬燈，每300毫秒換下一顆亮，LCD第一行顯示 LED CHASE",
                                   behavior="animation", shape="dot", motion="horizontal")
    assert fixed.behavior == "led_chase" and fixed.step_ms == 300 and fixed.shape == "none"
    assert fixed.static_texts == [{"row": 0, "text": "LED CHASE"}]
    kinds = [c.kind for c in plan.checks]
    assert "led_chase" in kinds and "lcd_moves" not in kinds and "lcd_text_contains" in kinds
    assert plan.gaps == []


def test_reconcile_toggle_with_on_off_text():
    fixed, notes, plan = _plan_for("按一下按鍵3，LED1切換亮滅，LCD第一行顯示 LED1 ON 或 LED1 OFF，要跟LED狀態一致",
                                   behavior="key_display", trigger_key=3, seg="value", lcd_value_row=0,
                                   lcd_value_template="LED1 {n}")
    assert (fixed.behavior, fixed.trigger_key, fixed.led_toggle) == ("toggle", 3, 1)
    assert (fixed.on_text, fixed.off_text, fixed.lcd_value_row) == ("LED1 ON", "LED1 OFF", 0)
    assert fixed.static_texts == [] and fixed.seg == "none"
    desc = [spec.describe_check(c) for c in plan.checks]
    assert desc == ["800ms：LED1 亮", "800ms：LCD 第 1 行內容為「LED1 ON」", "1800ms：LED1 滅",
                    "1800ms：LCD 第 1 行內容為「LED1 OFF」", "2800ms：LED1 亮", "2800ms：LCD 第 1 行內容為「LED1 ON」"]
    assert plan.keys == [(500, 3), (1500, 3), (2500, 3)]


def test_reconcile_two_key_counter_with_range():
    fixed, notes, plan = _plan_for("按鍵1是加1、按鍵2是減1，七段顯示器顯示目前數值，數值範圍0到9，LCD第一行顯示 VALUE",
                                   behavior="counter", trigger_key=1, seg="value", lcd_value_row=0,
                                   lcd_value_template="VALUE {n}")
    assert (fixed.trigger_key, fixed.down_key, fixed.value_min, fixed.value_max) == (1, 2, 0, 9)
    assert fixed.lcd_value_row == -1 and fixed.static_texts == [{"row": 0, "text": "VALUE"}]
    # 先減（到下限不能再低）→ 加三次 → 再減
    assert plan.keys == [(500, 2), (1500, 1), (2500, 1), (3500, 1), (4500, 2)]
    vals = [c.value for c in plan.checks if c.kind == "seg_equals"]
    assert vals == ["0", "1", "2", "3", "2"]


def test_reconcile_end_text_only_after_countdown_reaches_zero():
    fixed, notes, plan = _plan_for("按按鍵2開始10秒倒數，LCD第二行顯示剩餘秒數，倒數到0時LCD第四行顯示 TIME UP",
                                   behavior="countdown", trigger_key=2, seg="value", lcd_value_row=1,
                                   start_value=10, static_texts=[{"row": 3, "text": "TIME UP"}])
    assert fixed.static_texts == [] and fixed.end_texts == [{"row": 3, "text": "TIME UP"}]
    ab = [c for c in plan.checks if c.kind == "lcd_text_absent"][0]
    ct = [c for c in plan.checks if c.kind == "lcd_text_contains"][0]
    assert ab.text == "TIME UP" and ct.row == 3 and ct.at_ms > ab.at_ms
    assert not any(c.kind == "lcd_text_contains" and c.at_ms < 1000 for c in plan.checks)   # 不能要求一開機就有


def test_reconcile_static_text_from_task_fixes_wrong_row():
    fixed, notes, _ = _plan_for("LCD第一行顯示 BUTTON COUNT", behavior="static",
                                static_texts=[{"row": 2, "text": "BUTTON COUNT"}])
    assert fixed.static_texts == [{"row": 0, "text": "BUTTON COUNT"}] and notes


def test_chase_evaluation_pass_and_fail():
    c = Check(at_ms=2700, kind="led_chase", from_ms=200, to_ms=2700, min_changes=6, step_ms=300)
    plan = Plan(duration_ms=3200, checks=[c])
    good = FakeResult(events=[{"type": "led", "t": 300 * i, "mask": 1 << (i % 4)} for i in range(1, 10)])
    assert evaluate(plan, good) == []
    # 同一毫秒先全滅再點亮（HAL 逐顆寫入）也算一次換位
    glitch = FakeResult(events=[e for i in range(1, 10) for e in (
        {"type": "led", "t": 300 * i, "mask": 0}, {"type": "led", "t": 300 * i, "mask": 1 << (i % 4)})])
    assert evaluate(plan, glitch) == []
    still = FakeResult(events=[{"type": "led", "t": 300, "mask": 1}])
    assert "至少換 6 次" in evaluate(plan, still)[0]
    two = FakeResult(events=[{"type": "led", "t": 300 * i, "mask": 1 << (i % 2)} for i in range(1, 10)])
    assert "只用到 LED0、LED1" in evaluate(plan, two)[0]
    slow = FakeResult(events=[{"type": "led", "t": 1000 * i, "mask": 1 << (i % 4)} for i in range(1, 4)]
                      + [{"type": "led", "t": 2000 + 100 * i, "mask": 1 << (i % 4)} for i in range(1, 5)])
    assert "每約 300ms" in " ".join(evaluate(plan, slow))
    assert plan_times(plan)[2] == []                          # 用事件，不拍快照


def test_coverage_gaps_flags_unchecked_requirements():
    task = "按鍵1時蜂鳴器響，LED0亮，LCD顯示 HELLO WORLD，七段顯示數字"
    plan = derive_plan(clean_spec_for(behavior="static"))
    gaps = spec.coverage_gaps(task, plan)
    text = "\n".join(gaps)
    assert "LED" in text and "七段" in text and "HELLO WORLD" in text and "蜂鳴器" in text
    plan2 = derive_plan(clean_spec_for(behavior="static", static_texts=[{"row": 0, "text": "HELLO WORLD"}]))
    assert not any("HELLO WORLD" in g for g in spec.coverage_gaps(task, plan2))
    assert spec.coverage_gaps("按 1 計數，七段顯示", derive_plan(clean_spec_for(
        behavior="counter", trigger_key=1, seg="value"))) == []


def clean_spec_for(**kw):
    return spec.clean_spec(S(**kw))


def test_plan_to_dict_carries_gaps_and_adjustments():
    p = derive_plan(clean_spec_for(behavior="static"))
    assert "gaps" not in p.to_dict()
    p.gaps, p.adjustments = ["g"], ["a"]
    d = p.to_dict()
    assert d["gaps"] == ["g"] and d["adjustments"] == ["a"]


def test_toggle_text_must_match_whole_row_and_zero_padding_is_equal():
    plan = Plan(duration_ms=3000, checks=[Check(at_ms=1000, kind="lcd_text_equals", row=0, text="LED1 ON")])
    assert evaluate(plan, FakeResult(snapshots=[snap(1000, ["LED1 ON"])])) == []
    msg = evaluate(plan, FakeResult(snapshots=[snap(1000, ["LED1 ONFOFF"])]))
    assert msg and "LED1 ONFOFF" in msg[0]                        # 殘字不能過
    pad = Plan(duration_ms=3000, checks=[Check(at_ms=1000, kind="lcd_text_equals", row=1, text="1")])
    assert evaluate(pad, FakeResult(snapshots=[snap(1000, ["", "01"])])) == []
    assert evaluate(pad, FakeResult(snapshots=[snap(1000, ["", "10"])]))
