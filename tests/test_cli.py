import json
import subprocess
import sys
import types
from types import SimpleNamespace

import pytest
from PIL import Image

from nuc140_agent import cli
from nuc140_agent.check import CheckResult
from nuc140_agent.paths import data_dir

APP = '#include "nuc140_hal.h"\nint main(void)\n{\n    hal_init();\n    for (;;);\n}\n'


@pytest.fixture(autouse=True)
def no_real_remote(monkeypatch):
    """保證測試不會碰到真的遠端或 ssh。"""
    monkeypatch.delenv("NUC140_REMOTE", raising=False)
    monkeypatch.delenv("NUC140_BSP", raising=False)

    def boom(*a, **k):
        raise AssertionError("測試不可呼叫 subprocess／ssh")
    monkeypatch.setattr(subprocess, "run", boom)
    monkeypatch.setattr(subprocess, "Popen", boom)


def test_bundle_command(tmp_path, monkeypatch, capsys):
    monkeypatch.chdir(tmp_path)
    (tmp_path / "app.c").write_text(APP)
    assert cli.main(["bundle", "app.c"]) == 0
    out = (tmp_path / "main.c").read_text()
    assert "int main(void)" in out and "hal_init" in out
    assert "行" in capsys.readouterr().out
    assert cli.main(["bundle", "app.c", "-o", "x.c"]) == 0 and (tmp_path / "x.c").exists()


def test_bundle_without_main_fails(tmp_path, capsys):
    f = tmp_path / "bad.c"
    f.write_text("void f(void){}\n")
    assert cli.main(["bundle", str(f), "-o", str(tmp_path / "m.c")]) == 1
    assert "main" in capsys.readouterr().out


def test_img_command(tmp_path, capsys):
    p = tmp_path / "a.png"
    Image.new("L", (16, 8), 255).save(p)
    assert cli.main(["img", str(p), "--name", "logo"]) == 0
    out = capsys.readouterr().out
    assert "#define LOGO_W 16" in out and "static const uint8_t logo[]" in out
    assert "lcd_bitmap(0, 0, LOGO_W, LOGO_H, logo);" in out
    f = tmp_path / "logo.h"
    assert cli.main(["img", str(p), "-o", str(f)]) == 0
    assert "IMG_W" in f.read_text()
    assert cli.main(["img", str(tmp_path / "missing.png")]) == 1


def test_examples_command(capsys):
    assert cli.main(["examples"]) == 0
    assert "led_chase" in capsys.readouterr().out
    assert cli.main(["examples", "led_chase"]) == 0
    assert "hal_init" in capsys.readouterr().out
    assert cli.main(["examples", "nope"]) == 1


def test_hal_command(capsys):
    rc = cli.main(["hal"])
    out = capsys.readouterr().out
    if (data_dir() / "api.md").exists():
        assert rc == 0 and out.strip()
    else:
        assert rc == 1 and "api.md 尚未產生" in out


def test_doctor_command(monkeypatch, capsys):
    monkeypatch.setattr(cli.shutil, "which", lambda name: None)
    monkeypatch.setenv("NUC140_REMOTE", "myhost")
    fake_llm = types.ModuleType("nuc140_agent.llm")
    fake_llm.server_alive = lambda url: False
    monkeypatch.setitem(sys.modules, "nuc140_agent.llm", fake_llm)
    assert cli.main(["doctor"]) == 0
    out = capsys.readouterr().out
    assert "✗ arm-none-eabi-gcc" in out and "✓ NUC140_REMOTE：myhost" in out
    assert "✗ NUC140_BSP" in out and "✗ llama-server" in out and "沒有回應" in out


def test_check_without_backend_returns_2(tmp_path, monkeypatch, capsys):
    monkeypatch.setattr(cli, "make_checker", lambda remote: None)
    f = tmp_path / "app.c"
    f.write_text(APP)
    assert cli.main(["check", str(f)]) == 2
    assert "NUC140_REMOTE" in capsys.readouterr().out


def test_check_remaps_error_lines(tmp_path, monkeypatch, capsys):
    seen = {}

    def checker(text):
        seen["text"] = text
        line = next(i for i, l in enumerate(text.splitlines(), 1) if "hal_init();" in l and "static" not in l
                    and i > 300)
        return CheckResult(False, f"src/main.c:{line}:5: error: oops")
    monkeypatch.setattr(cli, "make_checker", lambda remote: checker)
    f = tmp_path / "app.c"
    f.write_text(APP)
    assert cli.main(["check", str(f)]) == 1
    out = capsys.readouterr().out
    assert "app.c:4:5: error: oops" in out      # 行號與使用者原檔一致（include 那行保留成空行）

    # --bundled：不重新合併、也不換行號
    monkeypatch.setattr(cli, "make_checker", lambda remote: (lambda t: CheckResult(True, "OK")))
    assert cli.main(["check", str(f), "--bundled"]) == 0
    assert "✓" in capsys.readouterr().out


def _fake_modules(monkeypatch, ok=True, started=None, sim_cc="gcc", **result_extra):
    """假的 llm／gen／sim 模組。gen.generate 會把收到的參數記在 gm.calls。"""
    llm = types.ModuleType("nuc140_agent.llm")

    class Proc:
        terminated = False

        def terminate(self):
            self.terminated = True
    proc = Proc()
    llm.ensure_server = lambda url, engine, model, log=print: proc if engine else None
    llm.chat_calls = []

    def fake_chat(messages, url="", model="local", temperature=0.2, max_tokens=2048, timeout=600, **kw):
        llm.chat_calls.append({"temperature": temperature, "kw": kw})
        return "x"
    llm.chat = fake_chat
    gm = types.ModuleType("nuc140_agent.gen")
    gm.calls = []

    def generate(task, chat_fn, check_fn, max_rounds=3, log=print, **kw):
        gm.calls.append(kw)
        if "sim_fn" in kw:
            kw["sim_fn"]("APP", None)
        return SimpleNamespace(
            ok=ok, app_code=APP if ok else "", main_c="/* main */\n" if ok else "",
            rounds=2, last_output="" if ok else "boom", checked=True, **result_extra)
    gm.generate = generate
    gm.make_plan_fn = lambda chat_json, log=print: ("PLAN_FN", chat_json)
    gm.sim_args = []
    gm.make_sim_fn = lambda timeout=15, cc=None: (gm.sim_args.append((timeout, cc)) or
                                                  (lambda app, plan: SimpleNamespace(exit="ok", events=[], hello=1)))
    monkeypatch.setitem(sys.modules, "nuc140_agent.llm", llm)
    monkeypatch.setitem(sys.modules, "nuc140_agent.gen", gm)
    sim = types.ModuleType("nuc140_agent.sim")
    sim.find_host_cc = lambda: sim_cc
    monkeypatch.setitem(sys.modules, "nuc140_agent.sim", sim)
    proc.gm, proc.llm = gm, llm
    return proc


def test_gen_writes_files_and_stops_server(tmp_path, monkeypatch, capsys):
    proc = _fake_modules(monkeypatch)
    out = tmp_path / "o"
    rc = cli.main(["gen", "閃燈", "--no-check", "--out", str(out), "--engine", "llama-server",
                   "--model", "m.gguf"])
    assert rc == 0
    assert (out / "app.c").read_text() == APP and (out / "main.c").exists()
    assert proc.terminated
    text = capsys.readouterr().out
    assert "2 輪" in text and "貼進 Keil" in text
    assert not (out / "plan.json").exists()


def test_gen_failure_and_task_file(tmp_path, monkeypatch, capsys):
    _fake_modules(monkeypatch, ok=False)
    t = tmp_path / "task.txt"
    t.write_text("做一個碼錶")
    assert cli.main(["gen", "--task-file", str(t), "--no-check", "--out", str(tmp_path / "o")]) == 1
    assert "boom" in capsys.readouterr().out
    assert cli.main(["gen", "--no-check"]) == 2


def test_gen_no_sim_calls_generate_the_old_way(tmp_path, monkeypatch, capsys):
    proc = _fake_modules(monkeypatch)
    assert cli.main(["gen", "閃燈", "--no-check", "--no-sim", "--out", str(tmp_path / "o")]) == 0
    assert proc.gm.calls == [{}] and proc.gm.sim_args == []              # 完全沒有 sim_fn／plan_fn


def test_gen_sim_defaults_and_flags(tmp_path, monkeypatch, capsys):
    proc = _fake_modules(monkeypatch)
    out = tmp_path / "o"
    assert cli.main(["gen", "閃燈", "--no-check", "--out", str(out)]) == 0
    kw = proc.gm.calls[0]
    assert set(kw) == {"sim_fn", "plan_fn"} and proc.gm.sim_args == [(15, "gcc")]
    assert kw["plan_fn"][0] == "PLAN_FN"
    # plan 階段的 chat：溫度 0，且 response_format 只在有值時才傳
    kw["plan_fn"][1]([{"role": "user", "content": "x"}], {"type": "json_schema"})
    kw["plan_fn"][1]([{"role": "user", "content": "x"}], None)
    first, second = proc.llm.chat_calls
    assert first["temperature"] == 0.0 and first["kw"]["response_format"] == {"type": "json_schema"}
    assert "response_format" not in second["kw"]
    # sim.json 由包裝後的 sim_fn 記下最後一次結果
    assert json.loads((out / "sim.json").read_text())["hello"] == 1

    assert cli.main(["gen", "閃燈", "--no-check", "--no-plan", "--sim-timeout", "3", "--out", str(out)]) == 0
    assert set(proc.gm.calls[1]) == {"sim_fn"} and proc.gm.sim_args[-1] == (3.0, "gcc")


def test_gen_without_host_cc_skips_sim_with_hint(tmp_path, monkeypatch, capsys):
    proc = _fake_modules(monkeypatch, sim_cc=None)
    assert cli.main(["gen", "閃燈", "--no-check", "--out", str(tmp_path / "o")]) == 0
    assert proc.gm.calls == [{}]
    assert "跳過模擬驗證" in capsys.readouterr().out


def test_gen_sim_not_installed_skips_sim(tmp_path, monkeypatch, capsys):
    proc = _fake_modules(monkeypatch)
    monkeypatch.setitem(sys.modules, "nuc140_agent.sim", None)           # import 會失敗
    assert cli.main(["gen", "閃燈", "--no-check", "--out", str(tmp_path / "o")]) == 0
    assert proc.gm.calls == [{}] and "跳過模擬驗證" in capsys.readouterr().out


def test_gen_writes_plan_json_and_reports_verified(tmp_path, monkeypatch, capsys):
    from nuc140_agent import spec
    plan = spec.derive_plan({"behavior": "countdown", "trigger_key": 1, "seg": "value", "start_value": 60,
                             "end_led_flash": True, "analysis": "按 1 倒數 60 秒"}).to_dict()
    _fake_modules(monkeypatch, verified=True, verify_failures=[], plan=plan)
    out = tmp_path / "o"
    assert cli.main(["gen", "閃燈", "--no-check", "--out", str(out)]) == 0
    written = json.loads((out / "plan.json").read_text())
    assert written == plan and written["spec"]["behavior"] == "countdown" and written["checks"]
    text = capsys.readouterr().out
    assert "模擬驗證通過" in text and f"{len(plan['checks'])} 項需求檢查" in text and "2 輪" in text
    # 摘要：規格重點與每項檢查一行
    assert "需求規格與推導出的檢查" in text and "behavior=countdown" in text and "start_value=60" in text
    assert "1800ms：七段顯示在 58~59 之間" in text and "LED 至少變化 3 次" in text


def test_gen_plan_summary_survives_odd_plan_dict(tmp_path, monkeypatch, capsys):
    plan = {"analysis": "x", "scenario": {"duration_ms": 1000, "keys": []}, "checks": [{"at_ms": 100, "kind": "lcd_blank"}]}
    _fake_modules(monkeypatch, verified=True, verify_failures=[], plan=plan)
    assert cli.main(["gen", "閃燈", "--no-check", "--out", str(tmp_path / "o")]) == 0     # 舊格式（沒有 spec）也不會壞
    assert "100ms：LCD 全空白" in capsys.readouterr().out
    _fake_modules(monkeypatch, verified=True, verify_failures=[], plan={"checks": "壞掉"})
    assert cli.main(["gen", "閃燈", "--no-check", "--out", str(tmp_path / "o2")]) == 0


def test_gen_reports_sim_failures(tmp_path, monkeypatch, capsys):
    _fake_modules(monkeypatch, ok=False, verified=False, verify_failures=["第 1000ms：預期七段顯示 1，實際顯示 0"],
                  plan=None)
    out = tmp_path / "o"
    # ok=False 時 fake 不給 main_c，所以走「沒有產出」分支；另測有程式碼的失敗情形
    assert cli.main(["gen", "閃燈", "--no-check", "--out", str(out)]) == 1
    text = capsys.readouterr().out
    assert "模擬驗證未通過" in text and "預期七段顯示 1" in text


def test_gen_sim_failure_keeps_last_version(tmp_path, monkeypatch, capsys):
    proc = _fake_modules(monkeypatch)
    gm = proc.gm
    base = gm.generate

    def generate(task, chat_fn, check_fn, max_rounds=3, log=print, **kw):
        r = base(task, chat_fn, check_fn, max_rounds, log, **kw)
        r.ok, r.verified, r.verify_failures = False, False, ["問題一"]
        return r
    gm.generate = generate
    out = tmp_path / "o"
    assert cli.main(["gen", "閃燈", "--no-check", "--out", str(out)]) == 1
    text = capsys.readouterr().out
    assert "問題一" in text and "失敗項最少的一版已輸出" in text and (out / "main.c").exists()


def test_doctor_reports_host_cc(monkeypatch, capsys):
    monkeypatch.setattr(cli.shutil, "which", lambda name: None)
    fake_llm = types.ModuleType("nuc140_agent.llm")
    fake_llm.server_alive = lambda url: False
    monkeypatch.setitem(sys.modules, "nuc140_agent.llm", fake_llm)
    sim = types.ModuleType("nuc140_agent.sim")
    sim.find_host_cc = lambda: "/usr/bin/cc"
    monkeypatch.setitem(sys.modules, "nuc140_agent.sim", sim)
    assert cli.main(["doctor"]) == 0
    assert "✓ 主機 C 編譯器（模擬驗證用）：/usr/bin/cc" in capsys.readouterr().out
    sim.find_host_cc = lambda: None
    cli.main(["doctor"])
    assert "✗ 主機 C 編譯器（模擬驗證用）" in capsys.readouterr().out
    monkeypatch.setitem(sys.modules, "nuc140_agent.sim", None)
    cli.main(["doctor"])
    assert "模擬器尚未安裝" in capsys.readouterr().out


def test_gen_saves_task_for_later_fix(tmp_path, monkeypatch, capsys):
    _fake_modules(monkeypatch)
    out = tmp_path / "o"
    assert cli.main(["gen", "閃燈", "--no-check", "--no-sim", "--out", str(out)]) == 0
    assert (out / "task.txt").read_text().strip() == "閃燈"
    assert "nuc140 fix" in capsys.readouterr().out


def test_fix_passes_prior_code_and_feedback(tmp_path, monkeypatch, capsys):
    proc = _fake_modules(monkeypatch)
    out = tmp_path / "o"
    out.mkdir()
    (out / "app.c").write_text("OLD")
    (out / "task.txt").write_text("閃燈\n")
    assert cli.main(["fix", str(out), "LED 應該慢一點", "--no-check", "--no-sim"]) == 0
    call = proc.gm.calls[0]
    assert call["prior_code"] == "OLD" and call["feedback"] == ["LED 應該慢一點"]
    assert (out / "app.c").read_text() == APP                       # 改完的程式覆蓋 app.c
    assert (out / "feedback.txt").read_text().strip() == "LED 應該慢一點"
    # 第二次 fix：先前的意見也要帶著走
    assert cli.main(["fix", str(out), "還要加 LCD", "--no-check", "--no-sim"]) == 0
    assert proc.gm.calls[1]["feedback"] == ["LED 應該慢一點", "還要加 LCD"]


def test_fix_needs_existing_output_and_task(tmp_path, monkeypatch, capsys):
    _fake_modules(monkeypatch)
    assert cli.main(["fix", str(tmp_path / "nope"), "x", "--no-check", "--no-sim"]) == 2
    out = tmp_path / "o"
    out.mkdir()
    (out / "app.c").write_text("OLD")
    assert cli.main(["fix", str(out), "x", "--no-check", "--no-sim"]) == 2        # 沒有 task.txt
    assert cli.main(["fix", str(out), "x", "--task", "閃燈", "--no-check", "--no-sim"]) == 0


def test_fix_without_feedback_and_no_tty_cancels(tmp_path, monkeypatch, capsys):
    proc = _fake_modules(monkeypatch)
    out = tmp_path / "o"
    out.mkdir()
    (out / "app.c").write_text("OLD")
    (out / "task.txt").write_text("閃燈")
    assert cli.main(["fix", str(out), "--no-check", "--no-sim"]) == 0
    assert proc.gm.calls == []


def test_gen_interactive_continues_with_user_feedback(tmp_path, monkeypatch, capsys):
    proc = _fake_modules(monkeypatch)
    answers = iter(["改成每秒閃一次", ""])
    monkeypatch.setattr(cli, "_ask_feedback", lambda prompt: next(answers))
    assert cli.main(["gen", "閃燈", "--no-check", "--no-sim", "-i", "--out", str(tmp_path / "o")]) == 0
    assert len(proc.gm.calls) == 2
    assert proc.gm.calls[0] == {}
    assert proc.gm.calls[1]["prior_code"] == APP and proc.gm.calls[1]["feedback"] == ["改成每秒閃一次"]
