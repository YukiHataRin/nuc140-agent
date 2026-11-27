"""假 HAL 模擬器（sim.py / simcheck.py / nuc140_sim.h）的測試。沒有主機 C 編譯器就整個略過。"""
import re
import subprocess
import tempfile
from pathlib import Path

import pytest

from nuc140_agent.paths import data_dir, read_data
from nuc140_agent.sim import SimResult, build_sim_source, find_host_cc, run_sim, sim_blocks
from nuc140_agent.simcheck import generic_checks

if find_host_cc() is None:
    pytest.skip("找不到主機 C 編譯器，略過模擬器測試", allow_module_level=True)

EX = data_dir() / "examples"


def example(name: str) -> str:
    return (EX / f"{name}.c").read_text(encoding="utf-8")


def prog(body: str, pre: str = "") -> str:
    return f'#include "nuc140_hal.h"\n{pre}\nint main(void)\n{{\n    hal_init();\n{body}\n}}\n'


def seg_changes(r: SimResult) -> list[str]:
    return [e["text"] for e in r.events_of("seg")]


# ---------------------------------------------------------------- 四個範例
def test_example_led_chase():
    r = run_sim(example("led_chase"), duration_ms=1700)
    assert r.exit == "ok" and r.duration_ms == 1700
    assert [e["mask"] for e in r.events_of("led")] == [1, 2, 4, 8, 1, 2, 4, 8, 1, 2][:len(r.events_of("led"))]
    assert [(e["t"], e["mask"]) for e in r.events_of("led")][:5] == [(0, 1), (200, 2), (400, 4), (600, 8), (800, 1)]
    assert seg_changes(r)[:3] == ["   0", "   1", "   2"]
    assert r.snap_at(1700)["seg"] == "   2"
    assert generic_checks(r) == []


def test_example_key_counter():
    r = run_sim(example("key_counter"), keys=[(1000, 1)], duration_ms=2000, snapshots=[500, 1500])
    assert r.exit == "ok"
    assert r.snap_at(500)["seg"] == "   0" and r.snap_at(1500)["seg"] == "   1"
    assert {"t": 1000, "type": "key", "key": 1} in r.events
    assert any("COUNT" in row for row in r.snap_at(2000)["lcd"])
    assert r.snap_at(2000)["lcd"][0].startswith("KEY COUNTER")
    assert all(len(row) == 21 for row in r.snap_at(2000)["lcd"])
    assert not r.snap_at(2000)["lcd_pending"]
    assert generic_checks(r) == []


def test_example_lcd_demo():
    r = run_sim(example("lcd_demo"), duration_ms=4000)
    assert r.exit == "ok"
    last = r.snap_at(4000)
    assert last["lcd_lit"] > 0 and last["seg"] == " 100"
    assert r.events_of("lcd_update")[0]["rows"] == list(range(8))     # lcd_update() 合併成一筆
    assert generic_checks(r) == []


def test_example_stopwatch():
    r = run_sim(example("stopwatch"), keys=[(500, 1)], duration_ms=2000, snapshots=[400, 1000, 2000])
    assert r.exit == "ok"
    assert r.snap_at(1000)["seg"] != r.snap_at(2000)["seg"]
    assert r.snap_at(400)["lcd"][4].startswith("STOPPED")
    assert r.snap_at(2000)["lcd"][4].startswith("RUNNING")


# ---------------------------------------------------------------- 壞程式
def test_lcd_update_row_with_y_coordinate_warns():
    r = run_sim(prog('    lcd_text(0, 0, "HI");\n    lcd_update_row(32);'), duration_ms=100)
    warns = [e["msg"] for e in r.events_of("warn")]
    assert "lcd_update_row(32) 的列號必須是 0~7（不是 y 座標），實際更新的是第 0 列" in warns
    assert r.events_of("lcd_update")[0]["rows"] == [0]
    assert any("lcd_update_row(32)" in m for m in generic_checks(r))


def test_draw_without_update_is_reported():
    r = run_sim(prog('    lcd_text(0, 0, "HELLO");\n    for (;;) delay_ms(10);'), duration_ms=300)
    assert r.events_of("lcd_update") == [] and r.snap_at(300)["lcd_pending"] is True
    assert r.snap_at(300)["lcd"][0] == " " * 21
    assert any("從沒呼叫 lcd_update()" in m for m in generic_checks(r))


def test_stale_update_is_reported_only_when_idle_for_500ms():
    body = ('    lcd_text(0, 0, "A"); lcd_update();\n    delay_ms(100);\n    lcd_text(1, 0, "B");\n'
            '    for (;;) delay_ms(10);')
    r = run_sim(prog(body), duration_ms=2000)
    assert any("最後一次繪圖後沒有再 lcd_update" in m for m in generic_checks(r))
    # 週期性動畫：一直有 lcd_update，不會誤報
    anim = prog('    for (int i = 0;; i++) { lcd_printf(0, 0, "N %d", i); lcd_update_row(0); delay_ms(50); }')
    assert generic_checks(run_sim(anim, duration_ms=2000)) == []


def test_long_string_is_truncated_warning():
    r = run_sim(prog('    lcd_text(0, 0, "ABCDEFGHIJKLMNOPQRSTUV");\n    lcd_update();'), duration_ms=50)
    msgs = [e["msg"] for e in r.events_of("warn")]
    assert msgs == ["文字「ABCDEFGHIJKLMNOPQRSTUV」超出螢幕寬度被截斷（每行最多 21 個字元）"]
    assert r.snap_at(50)["lcd"][0] == "ABCDEFGHIJKLMNOPQRSTU"
    # 剛好 21 個字元不會警告；從 col 5 開始 17 個字元就會
    ok = run_sim(prog('    lcd_text(0, 0, "ABCDEFGHIJKLMNOPQRSTU");\n    lcd_update();'), duration_ms=50)
    assert ok.events_of("warn") == []
    late = run_sim(prog('    lcd_text(1, 5, "ABCDEFGHIJKLMNOPQ");\n    lcd_update();'), duration_ms=50)
    assert len(late.events_of("warn")) == 1


def test_out_of_screen_pixels_warn_but_not_flood():
    r = run_sim(prog('    for (int i = 0; i < 50; i++) lcd_pixel(200, 5, 1);\n    lcd_update();'), duration_ms=50)
    warns = r.events_of("warn")
    assert len(warns) == 3 and warns[0]["msg"] == "有繪圖座標超出 128×64 螢幕範圍，被忽略"


def test_text_row_out_of_range_warns():
    r = run_sim(prog('    lcd_text(8, 0, "X");\n    lcd_update();'), duration_ms=50)
    assert any("列號 8" in e["msg"] for e in r.events_of("warn"))


def test_missing_hal_init_warns():
    r = run_sim('#include "nuc140_hal.h"\nint main(void)\n{\n    for (;;) delay_ms(10);\n}\n', duration_ms=100)
    assert any("hal_init()" in e["msg"] for e in r.events_of("warn"))


def test_pure_infinite_loop_is_hang():
    r = run_sim('#include "nuc140_hal.h"\nint main(void)\n{\n    for (;;);\n}\n', duration_ms=1000, timeout=2)
    assert r.exit == "hang" and r.events == [] and r.stderr
    assert any("完全卡住" in m for m in generic_checks(r))


def test_busy_loop_with_key_get_does_not_hang():
    r = run_sim(prog('    int n = 0;\n    for (;;) { if (key_get() == 2) n++; seg7_show(n); }'),
                keys=[(300, 2)], duration_ms=1000, timeout=5)
    assert r.exit == "ok"
    assert r.snap_at(1000)["seg"] == "   1"
    busy_millis = prog('    while (millis() < 500);\n    led_write(15);\n    for (;;) delay_ms(1);')
    assert run_sim(busy_millis, duration_ms=1000).snap_at(1000)["leds"] == 15


def test_idle_spin_after_work_is_ok():
    r = run_sim(prog('    lcd_text(0, 0, "DONE"); lcd_update(); seg7_show(7);\n    for (;;);'), duration_ms=1000, timeout=4)
    assert r.exit == "ok"
    s = r.snap_at(1000)
    assert s["lcd"][0].startswith("DONE") and s["seg"] == "   7"


def test_compile_error_and_crash():
    bad = run_sim('#include "nuc140_hal.h"\nint main(void)\n{\n    undefined_fn();\n    return 0\n}\n')
    assert bad.exit == "compile_error" and bad.compile_error and "app.c:" in bad.compile_error
    assert any("編譯失敗" in m for m in generic_checks(bad))
    crash = run_sim(prog('    volatile int *p = 0;\n    delay_ms(10);\n    *p = 1;'), duration_ms=100)
    assert crash.exit == "crash" and crash.stderr
    assert any("崩潰" in m for m in generic_checks(crash))


def test_user_printf_does_not_break_json():
    r = run_sim(prog('    printf("hello\\n");\n    seg7_show(5);\n    delay_ms(10);'), duration_ms=50)
    assert r.exit == "ok" and "hello" in r.stderr and r.snap_at(50)["seg"] == "   5"


# ---------------------------------------------------------------- 模擬語意
def test_led_is_logical_and_seg_text_and_dp():
    body = ('    led_write(5); led_set(1, 1); led_toggle(0); delay_ms(10);\n'
            '    seg7_show_fixed(15, 1); delay_ms(10);\n'
            '    seg7_text("HELP"); delay_ms(10);\n'
            '    seg7_raw(0, 0x01 | 0x80); seg7_raw(1, 0x09); delay_ms(10);')
    r = run_sim(prog(body), duration_ms=100, snapshots=[5, 15, 25, 35])
    assert r.snap_at(5)["leds"] == 6                       # 5 | 2 = 7，再 toggle LED0 → 6
    assert r.snap_at(15)["seg"] == "00" + "1.5"            # 補零並帶小數點
    assert r.snap_at(25)["seg"] == "HELP"
    assert r.snap_at(35)["seg"] == "HE??."                 # 圖樣查不到用 ?，小數點接在該字元後面
    assert [e["t"] for e in r.events] == sorted(e["t"] for e in r.events)


def test_lcd_text_restore_and_unknown_cells():
    body = '    lcd_text(1, 2, "AB 12");\n    lcd_fill_rect(0, 16 + 8, 6, 8, 1);\n    lcd_update();'
    r = run_sim(prog(body), duration_ms=10)
    row = r.snap_at(10)["lcd"]
    assert row[1] == "  AB 12" + " " * 14
    assert row[3].startswith("#") and row[3][1:].strip() == ""
    assert r.snap_at(10)["lcd_lit"] > 48 and len(r.snap_at(10)["lcd_hash"]) == 16


def test_lcd_shown_buffer_only_changes_on_update_and_events_order():
    body = ('    lcd_text(0, 0, "A"); lcd_update_row(0); delay_ms(10);\n'
            '    lcd_text(1, 0, "B"); delay_ms(10);\n'
            '    lcd_update_row(1); delay_ms(10);')
    r = run_sim(prog(body), duration_ms=100, snapshots=[15, 25])
    assert r.snap_at(15)["lcd_pending"] is True and r.snap_at(15)["lcd"][1].strip() == ""
    assert r.snap_at(25)["lcd_pending"] is False and r.snap_at(25)["lcd"][1].startswith("B")
    assert [e["rows"] for e in r.events_of("lcd_update")] == [[0], [1]]
    assert len(r.events_of("lcd")) == 2


def test_key_event_window_is_100ms():
    body = ('    int hits = 0;\n    for (int i = 0; i < 300; i++) { if (key_scan() == 4) hits++; delay_ms(1); }\n'
            '    seg7_show(hits);\n    for (;;) delay_ms(10);')
    r = run_sim(prog(body), keys=[(100, 4)], duration_ms=1000)
    hits = int(r.snap_at(1000)["seg"])
    assert 45 <= hits <= 55                               # key_scan 與 delay_ms 各推進一次，100ms 內約 50 次


def test_snapshots_and_result_helpers():
    r = run_sim(prog('    for (;;) delay_ms(10);'), duration_ms=300, snapshots=[0, 100, 300])
    assert [s["t"] for s in r.snapshots] == [0, 100, 300]          # 要求的時間點與結束點重疊時不重複
    assert r.snap_at(150)["t"] == 100 and r.snap_at(-1) is None
    assert r.events_of("nothing") == []
    r2 = SimResult.from_dict({"exit": "ok", "duration_ms": 5, "events": [{"t": 0, "type": "led", "mask": 1}], "snapshots": []})
    assert r2.events_of("led")[0]["mask"] == 1 and r2.stderr == "" and r2.compile_error is None


def test_event_cap_2000():
    r = run_sim(prog('    for (;;) { led_toggle(0); delay_ms(1); }'), duration_ms=5000)
    assert r.exit == "ok" and len(r.events) == 2000


# ---------------------------------------------------------------- 標記與組裝
def test_markers_paired_and_every_hw_has_sim():
    hal = read_data("nuc140_hal.h")
    sim = read_data("nuc140_sim.h")
    hw = re.findall(r"/\* @@HW:(\w+) \*/", hal)
    assert hw == ["bsp_includes", "time", "led", "key_scan", "seg_scan", "lcd_hw", "init"]
    assert len(re.findall(r"/\* @@END \*/", hal)) == len(hw)
    # 成對、不巢狀：依序 HW、END、HW、END…
    seq = re.findall(r"/\* @@(HW:\w+|END) \*/", hal)
    assert seq == [x for n in hw for x in (f"HW:{n}", "END")]
    sims = re.findall(r"/\* @@SIM:(\w+) \*/", sim)
    assert len(re.findall(r"/\* @@END \*/", sim)) == len(sims)
    assert set(hw) <= set(sims) and "runtime" in sims
    assert set(sim_blocks()) == set(sims)


def test_hooks_are_empty_in_real_header():
    hal = read_data("nuc140_hal.h")
    assert re.search(r"#ifndef HAL_HOOK_TEXT\n#define HAL_HOOK_TEXT\(row, x, s\)\s*(/\*.*?\*/)?\n#endif", hal)
    assert re.search(r"#ifndef HAL_HOOK_CLIP\n#define HAL_HOOK_CLIP\(\)\s*\n#endif", hal)
    assert hal.count("HAL_HOOK_TEXT(row, x, s);") == 1 and hal.count("HAL_HOOK_CLIP();") == 1


def test_build_sim_source_compiles_and_replaces_hardware():
    src = build_sim_source(example("key_counter"))
    assert "@@HW" not in src and "NUC100Series.h" not in src and "SysTick_Config" not in src
    assert '#include "nuc140_hal.h"' not in src
    assert src.index("#define main sim_user_main") < src.index("int main(void)") < src.index("#undef main")
    cc = find_host_cc()
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / "s.c").write_text(src, encoding="utf-8")
        p = subprocess.run([*cc, "-std=gnu11", "-O0", "-Wall", "-Wno-unused-function", "-Wno-unused-variable",
                            "-fsyntax-only", "s.c"], cwd=d, capture_output=True, text=True)
    assert p.returncode == 0, p.stderr


def test_build_sim_source_missing_sim_block_raises(monkeypatch):
    from nuc140_agent import sim
    real = sim.read_data

    def fake(name):
        text = real(name)
        return text.replace("@@SIM:led", "@@SIM:led_x") if name == "nuc140_sim.h" else text

    monkeypatch.setattr(sim, "read_data", fake)
    with pytest.raises(ValueError, match="led"):
        build_sim_source(example("led_chase"))


def test_sim_unavailable_without_compiler(monkeypatch):
    from nuc140_agent import sim
    monkeypatch.setattr(sim, "find_host_cc", lambda: None)
    with pytest.raises(sim.SimUnavailable):
        sim.run_sim(example("led_chase"))


def test_env_override_for_host_cc(monkeypatch):
    monkeypatch.setenv("NUC140_HOST_CC", "mycc -m64")
    assert find_host_cc() == ["mycc", "-m64"]
