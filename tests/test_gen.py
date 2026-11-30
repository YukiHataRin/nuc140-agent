"""產碼迴圈、LLM 客戶端與 api.md 的測試。全部不連真的遠端或網路。"""
import json
import os
import re
import socket
import stat
import sys
import threading
import types
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import pytest

from nuc140_agent import gen as genmod
from nuc140_agent import llm, spec
from nuc140_agent.bundle import bundle
from nuc140_agent.check import CheckResult
from nuc140_agent.gen import GenResult, extract_c, generate, make_plan_fn, make_sim_fn
from nuc140_agent.paths import read_data
from nuc140_agent.prompt import build_messages

GOOD = '#include "nuc140_hal.h"\nint main(void)\n{\n    hal_init();\n    for (;;) led_toggle(0);\n}\n'
NO_MAIN = '#include "nuc140_hal.h"\nvoid foo(void) {}\n'


def fence(code: str) -> str:
    return f"好的：\n```c\n{code}```\n"


# ---------------------------------------------------------------- extract_c
def test_extract_c_last_fenced_block():
    reply = "先看這個：\n```c\nint a;\n```\n改成這樣：\n```c\nint main(void){}\n```\n"
    assert extract_c(reply) == "int main(void){}"


def test_extract_c_plain_fence_and_unclosed_and_bare():
    assert extract_c("```\nint main(void){}\n```") == "int main(void){}"
    assert extract_c("```c\nint main(void){\n") == "int main(void){"
    assert extract_c('#include "nuc140_hal.h"\nint main(void){}').startswith("#include")


def test_extract_c_returns_none_for_prose():
    assert extract_c("抱歉，我不太確定你的意思") is None
    assert extract_c("```c\n\n```") is None


# ---------------------------------------------------------------- generate
def make_chat(replies: list[str]):
    calls: list[list[dict]] = []

    def chat(messages):
        calls.append([dict(m) for m in messages])
        return replies[min(len(calls) - 1, len(replies) - 1)]
    chat.calls = calls
    return chat


def test_generate_without_check():
    chat = make_chat([fence(GOOD)])
    r = generate("閃爍 LED", chat, None, log=lambda *_: None)
    assert r.ok and not r.checked and r.rounds == 1
    assert "hal_init" in r.app_code and "int main" in r.main_c
    assert chat.calls[0][0]["role"] == "system" and chat.calls[0][1]["content"] == "閃爍 LED"


def test_generate_retries_after_compile_error():
    bad = GOOD.replace("led_toggle(0)", "led_blink(0)")
    offset = bundle(bad).user_line_offset
    outputs = [CheckResult(False, f"src/main.c:{offset + 5}:15: error: implicit declaration of 'led_blink'\n"
                                   f"    5 |     for (;;) led_blink(0);\n      |              ^~~~~~~~~\n"
                                   f"src/main.c:{offset + 5}:15: warning: something else\n"),
               CheckResult(True, "text data bss")]
    seen = []

    def check(text):
        seen.append(text)
        return outputs[len(seen) - 1]

    chat = make_chat([fence(bad), fence(GOOD)])
    r = generate("閃爍 LED", chat, check, log=lambda *_: None)
    assert r.ok and r.checked and r.rounds == 2 and len(seen) == 2
    feedback = chat.calls[1][-1]
    assert feedback["role"] == "user"
    assert "app.c:5:15" in feedback["content"] and "led_blink" in feedback["content"]
    assert "something else" not in feedback["content"]          # warning 區塊被濾掉
    assert chat.calls[1][-2]["role"] == "assistant"             # 上一輪回覆有接進去


def test_generate_bundle_failure_is_fed_back():
    chat = make_chat([fence(NO_MAIN), fence(GOOD)])
    r = generate("x", chat, lambda t: CheckResult(True, ""), log=lambda *_: None)
    assert r.ok and r.rounds == 2
    assert "int main" in chat.calls[1][-1]["content"]


def test_generate_no_code_block_is_fed_back():
    chat = make_chat(["我不知道", fence(GOOD)])
    r = generate("x", chat, None, log=lambda *_: None)
    assert r.ok and r.rounds == 2
    assert "```c" in chat.calls[1][-1]["content"]


def test_generate_exhausts_rounds():
    bad = GOOD.replace("led_toggle(0)", "nope(0)")
    chat = make_chat([fence(bad), fence(bad.replace("nope(0)", "nope(1)"))])      # 每輪不同，才不會被重複偵測攔下
    r = generate("x", chat, lambda t: CheckResult(False, "src/main.c:1:1: error: boom"),
                 max_rounds=2, log=lambda *_: None)
    assert not r.ok and r.rounds == 2 and r.checked and len(chat.calls) == 2
    assert "boom" in r.last_output and "nope" in r.app_code and r.main_c


# ---------------------------------------------------------------- 模擬驗證整合（全部用注入的替身）
class FakeSim:
    """SimResult 的替身（只提供 gen／spec 會用到的部分），不依賴 A 線的 sim.py。"""

    def __init__(self, snapshots=(), events=(), exit="ok", duration_ms=3000):
        self.snapshots, self.events, self.exit, self.duration_ms = list(snapshots), list(events), exit, duration_ms
        self.stderr, self.compile_error = "", None

    def snap_at(self, t):
        best = None
        for s in self.snapshots:
            if s["t"] <= t:
                best = s
        return best

    def events_of(self, type_):
        return [e for e in self.events if e.get("type") == type_]


def lcd_snap(t, *rows, seg="    ", leds=0):
    lcd = [r.ljust(21) for r in rows] + [" " * 21] * (8 - len(rows))
    return {"t": t, "leds": leds, "seg": seg, "lcd": lcd, "lcd_lit": 10 * len(rows), "lcd_hash": "h" + "".join(lcd),
            "lcd_pending": False}


PLAN = spec.Plan(analysis="按 1 後七段顯示 1", duration_ms=2000, keys=[(500, 1)],
                 checks=[spec.Check(at_ms=1000, kind="seg_equals", value="1")])


@pytest.fixture
def no_generic(monkeypatch):
    """預設通用檢查回傳空清單，避免測試依賴 A 線 simcheck 的細節。"""
    monkeypatch.setattr(genmod, "_generic_checks", lambda result: [])


def test_generate_sim_failure_feedback_then_pass(no_generic):
    plan_calls, sim_calls = [], []

    def plan_fn(task):
        plan_calls.append(task)
        return PLAN

    results = [FakeSim([lcd_snap(1000, "WAITING", "HELLO", seg="   0"), lcd_snap(2000, "WAITING", "HELLO", seg="   0")]),
               FakeSim([lcd_snap(1000, seg="   1"), lcd_snap(2000, seg="   1")])]

    def sim_fn(app, plan):
        sim_calls.append((app, plan))
        return results[len(sim_calls) - 1]

    logs = []
    chat = make_chat([fence(GOOD), fence(GOOD + "/* v2 */\n")])
    r = generate("按 1 加一", chat, lambda t: CheckResult(True, ""), plan_fn=plan_fn, sim_fn=sim_fn, log=logs.append)
    assert r.ok and r.verified and r.rounds == 2 and r.verify_failures == []
    assert plan_calls == ["按 1 加一"] and len(sim_calls) == 2           # 整個任務只規劃一次
    assert sim_calls[1][1] is PLAN and "v2" in sim_calls[1][0]
    assert r.plan == PLAN.to_dict() and r.plan["checks"][0]["kind"] == "seg_equals"
    fb = chat.calls[1][-1]
    assert fb["role"] == "user"
    c = fb["content"]
    assert "程式能編譯，但在模擬執行時發現下列問題" in c
    assert "1. 第 1000ms：預期七段顯示 1，實際顯示 0" in c
    assert "模擬結束時的畫面摘要" in c and "LCD 第 1 行：「WAITING」" in c and "LCD 第 2 行：「HELLO」" in c
    assert "七段：0" in c and "LED：全滅" in c
    assert "只修正這些問題、不要加沒有要求的功能" in c and "完整程式" in c
    assert genmod.DERIVED_NOTE in c and c.index(genmod.DERIVED_NOTE) > c.index("1. 第 1000ms")      # 規格推導的檢查要加註
    assert any("需求分析" in str(l) for l in logs)


def test_feedback_lists_only_failed_checks_and_notes_derived(no_generic):
    plan = spec.derive_plan({"behavior": "countdown", "trigger_key": 1, "seg": "value", "start_value": 60,
                             "static_texts": [{"row": 0, "text": "COUNTDOWN"}]})
    _, dur, ts = spec.plan_times(plan)
    snaps = [lcd_snap(t, "COUNTDOWN", seg="  55" if t == 1800 else ("  59" if t == 2800 else "  60")) for t in ts]
    sims = [FakeSim(snaps, duration_ms=dur)]
    chat = make_chat([fence(GOOD)])
    r = generate("倒數", chat, None, max_rounds=2, plan_fn=lambda t: plan, sim_fn=lambda a, p: sims[0],
                 log=lambda *_: None)
    assert not r.ok
    fb = chat.calls[1][-1]["content"]
    assert "1. 第 1800ms：預期七段顯示在 58~59 之間，實際顯示 55" in fb
    assert "COUNTDOWN" not in fb.split("模擬結束時的畫面摘要")[0]            # 通過的固定文字檢查不會出現在失敗清單
    assert fb.count(genmod.DERIVED_NOTE) == 1


def test_feedback_generic_only_has_no_derived_note(monkeypatch):
    monkeypatch.setattr(genmod, "_generic_checks", lambda result: ["畫了東西卻沒有呼叫 lcd_update()"])
    chat = make_chat([fence(GOOD)])
    generate("x", chat, None, max_rounds=2, plan_fn=lambda t: spec.derive_plan({}),
             sim_fn=lambda a, p: FakeSim([lcd_snap(1000)]), log=lambda *_: None)
    fb = chat.calls[1][-1]["content"]
    assert "lcd_update()" in fb and genmod.DERIVED_NOTE not in fb
    assert "只修正這些問題" in genmod.verify_feedback(["a"], FakeSim(), derived=True)
    assert genmod.DERIVED_NOTE in genmod.verify_feedback(["a"], FakeSim(), derived=True)
    assert genmod.DERIVED_NOTE not in genmod.verify_feedback(["a"], FakeSim())


def test_generate_generic_checks_feed_back_even_without_plan(monkeypatch):
    calls = []
    monkeypatch.setattr(genmod, "_generic_checks",
                        lambda result: ["畫了東西卻沒有呼叫 lcd_update()"] if len(calls) == 1 else [])
    chat = make_chat([fence(GOOD), fence(GOOD.replace("led_toggle(0)", "led_toggle(1)"))])

    def sim_fn(app, plan):
        calls.append(plan)
        return FakeSim([lcd_snap(1000)])
    r = generate("x", chat, None, sim_fn=sim_fn, log=lambda *_: None)          # check_fn 為 None 也要模擬
    assert r.ok and r.verified and r.rounds == 2 and r.plan is None and not r.checked
    assert "lcd_update()" in chat.calls[1][-1]["content"] and "LCD：全空白" in chat.calls[1][-1]["content"]
    assert calls == [None, None]


@pytest.mark.parametrize("bad_plan", ["none", "raises"])
def test_generate_plan_failure_degrades_to_generic(no_generic, bad_plan):
    plans = []

    def plan_fn(task):
        plans.append(task)
        if bad_plan == "raises":
            raise RuntimeError("伺服器壞了")
        return None

    seen = []

    def sim_fn(app, plan):
        seen.append(plan)
        return FakeSim([lcd_snap(1000)])
    r = generate("x", make_chat([fence(GOOD)]), None, plan_fn=plan_fn, sim_fn=sim_fn, log=lambda *_: None)
    assert r.ok and r.verified and r.plan is None and seen == [None]


def test_generate_plan_only_once_even_if_it_returned_none(no_generic):
    plans = []

    def plan_fn(task):
        plans.append(1)
        return None
    sims = []

    def sim_fn(app, plan):
        sims.append(1)
        return FakeSim([lcd_snap(1000)])
    monkey = ["我不知道", fence(GOOD)]
    r = generate("x", make_chat(monkey), None, plan_fn=plan_fn, sim_fn=sim_fn, log=lambda *_: None)
    assert r.ok and len(plans) == 1


def test_generate_sim_unavailable_is_skipped(no_generic):
    sim_mod = pytest.importorskip("nuc140_agent.sim")
    logs = []

    def sim_fn(app, plan):
        raise sim_mod.SimUnavailable("沒有 cc")
    r = generate("x", make_chat([fence(GOOD)]), lambda t: CheckResult(True, ""), plan_fn=lambda t: PLAN,
                 sim_fn=sim_fn, log=logs.append)
    assert r.ok and not r.verified and r.rounds == 1 and r.verify_failures == []
    assert any("略過" in str(l) for l in logs)


def test_generate_sim_crash_in_harness_is_skipped(no_generic):
    def sim_fn(app, plan):
        raise OSError("harness 壞了")
    r = generate("x", make_chat([fence(GOOD)]), None, sim_fn=sim_fn, log=lambda *_: None)
    assert r.ok and not r.verified


def test_generate_sim_failures_exhaust_rounds(no_generic):
    sim = FakeSim([lcd_snap(1000, seg="   0")])
    chat = make_chat([fence(GOOD)])
    r = generate("x", chat, lambda t: CheckResult(True, ""), max_rounds=2, plan_fn=lambda t: PLAN,
                 sim_fn=lambda app, plan: sim, log=lambda *_: None)
    assert not r.ok and not r.verified and r.rounds == 2 and r.checked
    assert len(r.verify_failures) == 1 and "預期七段顯示 1" in r.verify_failures[0]
    assert "模擬驗證未通過" in r.last_output and r.main_c and r.plan


def test_generate_sim_runs_only_after_compile_passes(no_generic):
    bad = GOOD.replace("led_toggle(0)", "nope(0)")
    sims = []
    outs = [CheckResult(False, "src/main.c:1:1: error: boom"), CheckResult(True, "")]
    n = []

    def check(text):
        n.append(1)
        return outs[len(n) - 1]
    r = generate("x", make_chat([fence(bad), fence(GOOD)]), check,
                 sim_fn=lambda app, plan: sims.append(app) or FakeSim([lcd_snap(1000)]), log=lambda *_: None)
    assert r.ok and r.verified and len(sims) == 1 and "nope" not in sims[0]


def test_generate_legacy_signature_unchanged():
    chat = make_chat([fence(GOOD)])
    r = generate("x", chat, lambda t: CheckResult(True, "OK"), log=lambda *_: None)
    assert r == GenResult(True, r.app_code, r.main_c, 1, "OK", True)
    assert r.verified is False and r.verify_failures == [] and r.plan is None


def test_generate_default_generic_checks_fallback_without_simcheck(monkeypatch):
    """simcheck 不存在時的最小通用檢查（A 線完成後會改走 simcheck，這裡直接測 fallback 的 hang）。"""
    import builtins
    real_import = builtins.__import__

    def fake_import(name, globals=None, locals=None, fromlist=(), level=0):
        if level == 1 and name == "simcheck":
            raise ImportError("測試用：假裝沒有 simcheck")
        return real_import(name, globals, locals, fromlist, level)
    monkeypatch.setattr(builtins, "__import__", fake_import)
    assert genmod._generic_checks(FakeSim(exit="hang")) and genmod._generic_checks(FakeSim(exit="ok")) == []


# ---------------------------------------------------------------- make_plan_fn / make_sim_fn
SPEC = {"analysis": "按 1 開始 60 秒倒數", "behavior": "countdown", "trigger_key": 1, "seg": "value",
        "lcd_value_row": -1, "lcd_value_template": "", "led_toggle": -1, "start_value": 60, "step_ms": 1000,
        "end_led_flash": True, "keys": [], "shape": "none", "motion": "none", "static_texts": [],
        "down_key": 0, "on_text": "", "off_text": ""}
SPEC_JSON = json.dumps(SPEC, ensure_ascii=False)


def test_make_plan_fn_uses_schema_then_derives_plan_from_noisy_reply():
    calls = []

    def chat_json(messages, rf):
        calls.append((messages, rf))
        return "好的\n" + SPEC_JSON + "\n完成"
    plan = make_plan_fn(chat_json, log=lambda *_: None)("按 1 倒數")
    assert plan.to_dict() == spec.derive_plan(SPEC).to_dict()
    assert {k: plan.spec[k] for k in SPEC} == SPEC and plan.keys == [(500, 1)] and plan.duration_ms == 67000
    assert any(c.kind == "led_toggles" for c in plan.checks)
    msgs, rf = calls[0]
    assert msgs[0]["role"] == "system" and "按 1 倒數" in msgs[1]["content"]
    assert rf == {"type": "json_schema", "json_schema": {"name": "spec", "strict": True, "schema": spec.PLAN_SCHEMA}}


def test_make_plan_fn_fills_defaults_for_partial_spec():
    plan = make_plan_fn(lambda m, rf: '{"behavior": "counter", "trigger_key": 1, "seg": "value"}',
                        log=lambda *_: None)("x")
    assert plan.keys == [(500, 1), (1500, 1), (2500, 1)] and plan.spec["step_ms"] == 1000


def test_make_plan_fn_retries_without_response_format_on_error():
    seen = []

    def chat_json(messages, rf):
        seen.append(rf)
        if rf is not None:
            raise RuntimeError("HTTP 400 不支援 json_schema")
        return SPEC_JSON
    plan = make_plan_fn(chat_json, log=lambda *_: None)("x")
    assert plan is not None and seen[0] is not None and seen[1] is None and len(seen) == 2


def test_make_plan_fn_returns_none_when_unusable():
    def always_fail(messages, rf):
        raise RuntimeError("down")
    logs = []
    assert make_plan_fn(always_fail, log=lambda *_: None)("x") is None
    assert make_plan_fn(lambda m, rf: "我不會", log=logs.append)("x") is None
    assert make_plan_fn(lambda m, rf: '{"foo": 1}', log=lambda *_: None)("x") is None
    assert any("無法解析行為規格" in str(l) for l in logs)


def test_generate_with_real_sim_fixes_wrong_countdown():
    """真的用模擬器：第一版每秒少 5（被規格推導的檢查抓到），第二版正確。"""
    sim_mod = pytest.importorskip("nuc140_agent.sim")
    cc = sim_mod.find_host_cc()
    if not cc:
        pytest.skip("找不到主機 C 編譯器")
    ok = ('#include "nuc140_hal.h"\nint main(void)\n{\n    hal_init();\n'
          '    while (key_get() != 1) { }\n'
          '    for (int n = 60; n >= 0; n--) { seg7_show(n); delay_ms(1000); }\n'
          '    for (;;) { led_toggle(0); delay_ms(250); }\n}\n')
    bad = ok.replace("n--", "n -= 5")
    chat = make_chat([fence(bad), fence(ok)])
    plan_fn = make_plan_fn(lambda m, rf: SPEC_JSON, log=lambda *_: None)
    r = generate("按 1 開始 60 秒倒數", chat, None, plan_fn=plan_fn, sim_fn=make_sim_fn(60, cc), log=lambda *_: None)
    assert r.ok and r.verified and r.rounds == 2
    fb = chat.calls[1][-1]["content"]
    assert "預期七段顯示在 58~59 之間，實際顯示 55" in fb and genmod.DERIVED_NOTE in fb
    assert r.plan["spec"]["start_value"] == 60 and r.plan["checks"]


def test_make_sim_fn_passes_plan_times(monkeypatch):
    fake = types.ModuleType("nuc140_agent.sim")
    captured = {}
    fake.run_sim = lambda app, **kw: captured.update(app=app, **kw) or "RESULT"
    monkeypatch.setitem(sys.modules, "nuc140_agent.sim", fake)
    import nuc140_agent
    monkeypatch.setattr(nuc140_agent, "sim", fake, raising=False)
    fn = make_sim_fn(7, cc="gcc")
    assert fn("SRC", PLAN) == "RESULT"
    assert captured["keys"] == [(500, 1)] and captured["duration_ms"] == 2000
    assert captured["snapshots"] == [1000, 1999] and captured["timeout"] == 7 and captured["cc"] == "gcc"
    fn("SRC2", None)
    assert captured["keys"] == [] and captured["duration_ms"] == 3000 and captured["snapshots"] == [2999]


# ---------------------------------------------------------------- prompt
def test_build_messages_contains_rules_api_and_examples():
    msgs = build_messages("  做一個計數器  ")
    assert [m["role"] for m in msgs] == ["system", "user"]
    assert msgs[1]["content"] == "做一個計數器"
    system = msgs[0]["content"]
    assert "hal_init()" in system and "```c" in system
    assert "lcd_printf" in system                      # api.md
    assert "row = N-1" in system and "21 個字元" in system and "不要自己加沒有被要求的功能" in system
    for ex in ("led_chase.c", "key_counter.c", "lcd_demo.c", "stopwatch.c"):
        assert ex in system


# ---------------------------------------------------------------- api.md 與 HAL 一致
def test_api_md_matches_hal_header():
    api = read_data("api.md")
    hal = read_data("nuc140_hal.h")
    listed = set(re.findall(r"^`[^`]*?\b([A-Za-z_]\w*)\(", api, re.M))
    assert listed, "api.md 沒有解析到任何函式"
    for name in listed:
        assert re.search(rf"\b{name}\s*\(", hal), f"api.md 列了 {name}，但 nuc140_hal.h 裡沒有"
    for name in re.findall(r"^`#define (\w+)", api, re.M):
        assert re.search(rf"^#define {name}\b", hal, re.M), f"巨集 {name} 不在 HAL 裡"
    public = {m for m in re.findall(r"^HAL_API\s+[\w\s\*]*?\b(\w+)\s*\(", hal, re.M) if not m.startswith("hal_")}
    missing = public - listed
    assert not missing, f"HAL 公開函式沒寫進 api.md：{sorted(missing)}"
    assert "hal_init" in listed and "LCD_W" in api and "LCD_H" in api
    assert not (listed - {"hal_init"}) & {n for n in listed if n.startswith("hal_")}


# ---------------------------------------------------------------- 假的 OpenAI 相容伺服器
class FakeHandler(BaseHTTPRequestHandler):
    requests: list[dict] = []

    def log_message(self, *a):
        pass

    def _send(self, code, obj):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/health":
            self._send(200, {"status": "ok"})
        else:
            self._send(404, {})

    def do_POST(self):
        payload = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        FakeHandler.requests.append({"path": self.path, **payload})
        if payload["messages"][-1]["content"] == "boom":
            self._send(500, {"error": "kaboom"})
        else:
            self._send(200, {"choices": [{"message": {"role": "assistant", "content": "你好 ```c\nint x;\n```"}}]})


@pytest.fixture
def fake_server():
    FakeHandler.requests = []
    srv = ThreadingHTTPServer(("127.0.0.1", 0), FakeHandler)
    t = threading.Thread(target=srv.serve_forever, daemon=True)
    t.start()
    yield f"http://127.0.0.1:{srv.server_address[1]}"
    srv.shutdown()
    srv.server_close()


def free_port() -> int:
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def test_chat_and_server_alive(fake_server):
    assert llm.server_alive(fake_server)
    out = llm.chat([{"role": "user", "content": "hi"}], url=fake_server, model="m1", temperature=0.5, max_tokens=7)
    assert "int x;" in out
    req = FakeHandler.requests[-1]
    assert req["path"] == "/v1/chat/completions"
    assert (req["model"], req["temperature"], req["max_tokens"], req["stream"]) == ("m1", 0.5, 7, False)
    assert req["messages"] == [{"role": "user", "content": "hi"}]


def test_chat_response_format_optional(fake_server):
    llm.chat([{"role": "user", "content": "hi"}], url=fake_server)
    assert "response_format" not in FakeHandler.requests[-1]            # 舊呼叫：請求內容不變
    rf = {"type": "json_schema", "json_schema": {"name": "plan", "strict": True, "schema": spec.PLAN_SCHEMA}}
    llm.chat([{"role": "user", "content": "hi"}], url=fake_server, response_format=rf)
    assert FakeHandler.requests[-1]["response_format"] == rf


def test_chat_errors(fake_server):
    with pytest.raises(RuntimeError, match="500"):
        llm.chat([{"role": "user", "content": "boom"}], url=fake_server)
    with pytest.raises(RuntimeError, match="連不上"):
        llm.chat([{"role": "user", "content": "hi"}], url=f"http://127.0.0.1:{free_port()}", timeout=2)


def test_server_alive_false_when_down():
    assert not llm.server_alive(f"http://127.0.0.1:{free_port()}")


def test_ensure_server_already_alive(fake_server):
    assert llm.ensure_server(fake_server, None, None) is None


def test_ensure_server_without_engine_raises():
    with pytest.raises(RuntimeError, match="沒有模型伺服器"):
        llm.ensure_server(f"http://127.0.0.1:{free_port()}", None, None)


@pytest.mark.skipif(sys.platform == "win32", reason="用 sh 腳本假冒 llama-server")
def test_ensure_server_launches_engine(tmp_path):
    port = free_port()
    server_py = tmp_path / "fake_llama.py"
    server_py.write_text(
        "import sys\nfrom http.server import BaseHTTPRequestHandler, HTTPServer\n"
        "port = int(sys.argv[sys.argv.index('--port') + 1])\n"
        "class H(BaseHTTPRequestHandler):\n"
        "    def log_message(self, *a): pass\n"
        "    def do_GET(self):\n"
        "        self.send_response(200); self.send_header('Content-Length', '2'); self.end_headers(); self.wfile.write(b'ok')\n"
        "HTTPServer(('127.0.0.1', port), H).serve_forever()\n")
    engine = tmp_path / "llama-server"
    engine.write_text(f'#!/bin/sh\nexec "{sys.executable}" "{server_py}" "$@"\n')
    engine.chmod(engine.stat().st_mode | stat.S_IXUSR)
    url = f"http://127.0.0.1:{port}"
    proc = llm.ensure_server(url, str(engine), str(tmp_path / "model.gguf"), log=lambda *_: None, wait_seconds=20)
    try:
        assert proc is not None and llm.server_alive(url)
    finally:
        proc.terminate()
        proc.wait(timeout=10)


def test_ensure_server_engine_exits_early(tmp_path):
    engine = tmp_path / "bad-engine"
    engine.write_text("#!/bin/sh\nexit 3\n")
    engine.chmod(engine.stat().st_mode | stat.S_IXUSR)
    if sys.platform == "win32":
        pytest.skip("sh 腳本")
    with pytest.raises(RuntimeError, match="立刻結束"):
        llm.ensure_server(f"http://127.0.0.1:{free_port()}", str(engine), "m.gguf", log=lambda *_: None, wait_seconds=10)


# ---------------------------------------------------------------- 修正機制：具體做法、重複偵測、升溫、最佳候選
def test_hints_for_maps_failures_to_concrete_fixes():
    h = genmod.hints_for(["第 500ms：預期畫面上有至少 9 個圖形亮點（方塊），實際只有 1 個",
                          "預期 LCD 第 2 行只含數字 5，實際第 2 行是「KEY 1-KEY 5」",
                          "第 60500~65500ms：預期 LED 至少變化 3 次，實際只變化 1 次"])
    text = "\n".join(h)
    assert "lcd_fill_rect" in text and "lcd_clear_row" in text and "led_toggle" in text
    assert "row 是 N-1" in "\n".join(genmod.hints_for(["預期 LCD 第 3 行包含「1」，實際第 3 行是「X」"]))
    assert genmod.hints_for(["完全無關的訊息"]) == []
    assert len(genmod.hints_for([m for p, _ in genmod.FIX_HINTS for m in [p]])) <= genmod.MAX_HINTS


def test_verify_feedback_includes_hints_section():
    fb = genmod.verify_feedback(["第 500ms：預期畫面上有至少 9 個圖形亮點（方塊），實際只有 1 個"], FakeSim())
    assert "具體做法：" in fb and "lcd_fill_rect" in fb
    assert "具體做法" not in genmod.verify_feedback(["沒有對應規則的問題"], FakeSim())


def test_compile_hints_for_unknown_function():
    out = "main.c:(.text+0x1be): undefined reference to `lcd_clear_row2'\nwarning: implicit declaration of function 'foo_bar'"
    hs = genmod.compile_hints(out)
    assert any("lcd_clear_row2()" in h for h in hs) and any("foo_bar()" in h for h in hs)
    assert genmod.compile_hints("main.c:3:1: error: expected ';'") == []


def test_repeated_code_skips_compile_and_demands_change():
    checks = []
    chat = make_chat([fence(GOOD), fence(GOOD), fence(GOOD.replace("led_toggle(0)", "led_toggle(2)"))])

    def check(t):
        checks.append(t)
        return CheckResult(len(checks) >= 2, "src/main.c:1:1: error: boom")
    r = generate("x", chat, check, max_rounds=3, log=lambda *_: None)
    assert r.ok and r.rounds == 3 and len(checks) == 2            # 第 2 輪重複：不再編譯
    assert "完全一樣" in chat.calls[2][-1]["content"] and "改變實作方式" in chat.calls[2][-1]["content"]


def test_retry_rounds_raise_temperature_only_for_chat_fn_that_accepts_it():
    temps = []

    def chat(messages, temperature=None):
        temps.append(temperature)
        return fence(GOOD.replace("led_toggle(0)", f"led_toggle({len(temps) % 4})"))
    generate("x", chat, lambda t: CheckResult(False, "src/main.c:1:1: error: boom"), max_rounds=3, log=lambda *_: None)
    assert temps[0] is None and temps[1] == 0.5 and temps[2] > temps[1]
    old = make_chat([fence(GOOD), fence(GOOD.replace("led_toggle(0)", "led_toggle(3)"))])      # 舊簽名 chat(messages) 仍可用
    generate("x", old, lambda t: CheckResult(False, "x"), max_rounds=2, log=lambda *_: None)
    assert len(old.calls) == 2


def test_exhausted_rounds_return_best_compiled_candidate_not_last_failure(monkeypatch):
    """第 1 輪能編譯但模擬有 1 項失敗；第 2 輪（最後一輪）連編譯都失敗：應輸出第 1 版，而不是壞掉的最後一版。"""
    v1 = GOOD.replace("led_toggle(0)", "led_toggle(1)")
    v2 = GOOD.replace("led_toggle(0)", "nope(0)")
    chat = make_chat([fence(v1), fence(v2)])
    monkeypatch.setattr(genmod, "_generic_checks", lambda result: ["仍有一項問題"])
    r = generate("x", chat, lambda text: CheckResult("nope(0)" not in text, "src/main.c:1:1: error: nope"),
                 max_rounds=2, log=lambda *_: None, sim_fn=lambda a, p: FakeSim([lcd_snap(1000)]))
    assert not r.ok and r.rounds == 2
    assert "led_toggle(1)" in r.app_code and "nope" not in r.app_code and "nope" not in r.main_c
    assert r.verify_failures == ["仍有一項問題"]


def test_exhausted_rounds_with_sim_failures_keeps_fewest_failures(monkeypatch):
    v = [GOOD.replace("led_toggle(0)", f"led_toggle({i})").strip("\n") for i in (1, 2, 3)]
    chat = make_chat([fence(x) for x in v])
    fails = {v[0]: ["a", "b", "c"], v[1]: ["a"], v[2]: ["a", "b"]}

    def sim_fn(app, plan):
        r = FakeSim([lcd_snap(1000)])
        r.code = app
        return r
    monkeypatch.setattr(genmod, "_generic_checks", lambda result: fails[result.code])
    r = generate("x", chat, None, max_rounds=3, sim_fn=sim_fn, log=lambda *_: None)
    assert not r.ok and r.verify_failures == ["a"] and "led_toggle(2)" in r.app_code     # 第 2 版失敗項最少


def test_countdown_zero_hint_and_soft_notes_in_result(monkeypatch):
    h = genmod.hints_for(["第 62000ms：預期七段顯示 0，實際顯示 1"])
    assert any("i >= 0" in x for x in h)
    monkeypatch.setattr(genmod, "_generic_checks", lambda result: [])
    monkeypatch.setattr(genmod, "_soft_notes", lambda result: ["有繪圖座標超出 128×64 螢幕範圍，被忽略"])
    r = generate("x", make_chat([fence(GOOD)]), None, sim_fn=lambda a, p: FakeSim([lcd_snap(1000)]),
                 log=lambda *_: None)
    assert r.ok and r.verified and r.notes == ["有繪圖座標超出 128×64 螢幕範圍，被忽略"]


def test_compile_hint_for_lcd_text_with_format_args():
    from nuc140_agent.gen import compile_hints
    out = "src/app.c:16:9: error: too many arguments to function 'lcd_text'\n"
    assert any("lcd_printf" in h for h in compile_hints(out))


def test_make_plan_fn_reconciles_with_task_text_and_reports_gaps():
    wrong = dict(SPEC, behavior="animation", trigger_key=0, seg="none", shape="block", motion="bounce_horizontal",
                 end_led_flash=False)

    def chat_json(messages, rf):
        return json.dumps(wrong, ensure_ascii=False)
    plan = make_plan_fn(chat_json, log=lambda *_: None)("LCD 上方塊上下來回移動，七段顯示 SPEED")
    assert plan.spec["motion"] == "bounce_vertical" and plan.adjustments
    assert any("七段" in g for g in plan.gaps) and any("SPEED" in g for g in plan.gaps)
    assert plan.to_dict()["gaps"] == plan.gaps


# ---------------------------------------------------------------- 接續修改（使用者給意見）

def test_generate_with_prior_code_and_feedback_starts_from_it():
    chat = make_chat([fence(GOOD.replace("led_toggle(0)", "led_toggle(1)"))])
    r = generate("閃爍 LED", chat, None, log=lambda *_: None,
                 prior_code=GOOD, feedback="應該閃第二顆")
    assert r.ok and r.rounds == 1
    msgs = chat.calls[0]
    assert [m["role"] for m in msgs] == ["system", "user", "assistant", "user"]
    assert "led_toggle(0)" in msgs[2]["content"]                    # 模型看得到自己上一版
    assert "應該閃第二顆" in msgs[3]["content"] and "沒被指出有問題的部分保持原樣" in msgs[3]["content"]


def test_feedback_message_keeps_earlier_feedback_as_do_not_break():
    text = genmod.user_feedback_message(["太快", "LCD 少一行"])
    assert text.index("LCD 少一行") < text.index("太快")             # 這次的在前，先前的列在後面
    assert "不要改回去" in text


def test_generate_feedback_repeat_is_detected():
    chat = make_chat([fence(GOOD), fence(GOOD.replace("led_toggle(0)", "led_toggle(2)"))])
    r = generate("閃爍 LED", chat, None, log=lambda *_: None, prior_code=GOOD, feedback="不對")
    assert r.ok and r.rounds == 2                                   # 第一輪原封不動被擋下，第二輪才改


def test_generate_feedback_goes_into_plan_source_text():
    seen = []

    def plan_fn(t):
        seen.append(t)
        return None

    chat = make_chat([fence(GOOD.replace("led_toggle(0)", "led_toggle(3)"))])
    generate("閃爍 LED", chat, None, log=lambda *_: None, plan_fn=plan_fn,
             sim_fn=lambda app, plan: (_ for _ in ()).throw(RuntimeError("stop")), prior_code=GOOD,
             feedback=["TIME UP 要在第 3 行"])
    assert seen and "閃爍 LED" in seen[0] and "TIME UP 要在第 3 行" in seen[0]


def test_generate_without_feedback_is_unchanged():
    chat = make_chat([fence(GOOD)])
    generate("閃爍 LED", chat, None, log=lambda *_: None, prior_code=GOOD, feedback=[])
    assert [m["role"] for m in chat.calls[0]] == ["system", "user"]
