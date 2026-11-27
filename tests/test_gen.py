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
    chat = make_chat([fence(bad)])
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
    assert any("需求分析" in str(l) for l in logs)


def test_generate_generic_checks_feed_back_even_without_plan(monkeypatch):
    calls = []
    monkeypatch.setattr(genmod, "_generic_checks",
                        lambda result: ["畫了東西卻沒有呼叫 lcd_update()"] if len(calls) == 1 else [])
    chat = make_chat([fence(GOOD)])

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
PLAN_JSON = json.dumps(PLAN.to_dict(), ensure_ascii=False)


def test_make_plan_fn_uses_schema_then_parses_noisy_reply():
    calls = []

    def chat_json(messages, rf):
        calls.append((messages, rf))
        return "好的\n" + PLAN_JSON + "\n完成"
    plan = make_plan_fn(chat_json, log=lambda *_: None)("按 1 加一")
    assert plan.to_dict() == PLAN.to_dict()
    msgs, rf = calls[0]
    assert msgs[0]["role"] == "system" and "按 1 加一" in msgs[1]["content"]
    assert rf == {"type": "json_schema", "json_schema": {"name": "plan", "strict": True, "schema": spec.PLAN_SCHEMA}}


def test_make_plan_fn_retries_without_response_format_on_error():
    seen = []

    def chat_json(messages, rf):
        seen.append(rf)
        if rf is not None:
            raise RuntimeError("HTTP 400 不支援 json_schema")
        return PLAN_JSON
    plan = make_plan_fn(chat_json, log=lambda *_: None)("x")
    assert plan is not None and seen[0] is not None and seen[1] is None and len(seen) == 2


def test_make_plan_fn_returns_none_when_unusable():
    def always_fail(messages, rf):
        raise RuntimeError("down")
    assert make_plan_fn(always_fail, log=lambda *_: None)("x") is None
    assert make_plan_fn(lambda m, rf: "我不會", log=lambda *_: None)("x") is None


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
