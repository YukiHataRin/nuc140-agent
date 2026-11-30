"""nuc140 命令列介面。"""
import argparse
import dataclasses
import importlib
import json
import os
import shutil
import sys
from pathlib import Path

from .bundle import bundle, remap_errors
from .check import CheckResult, make_checker
from .paths import data_dir
from .spec import plan_dict_summary_lines

DEFAULT_SERVER = "http://127.0.0.1:8080"


def _read(path: str) -> str:
    return Path(path).read_text(encoding="utf-8")


# ---------------------------------------------------------------- 子指令

def cmd_hal(args) -> int:
    api = data_dir() / "api.md"
    if not api.exists():
        print("api.md 尚未產生")
        return 1
    print(api.read_text(encoding="utf-8"))
    return 0


def cmd_bundle(args) -> int:
    try:
        b = bundle(_read(args.app))
    except (OSError, ValueError) as e:
        print(f"✗ {e}")
        return 1
    Path(args.output).write_text(b.text, encoding="utf-8")
    print(f"✓ 已輸出 {args.output}（{b.text.count(chr(10))} 行），整份貼進 Keil 即可")
    return 0


NO_BACKEND_HELP = """✗ 沒有可用的編譯後端。請擇一設定：
  1. 遠端編譯：--remote HOST，或設定環境變數 NUC140_REMOTE=HOST（需能 ssh 連線，主機上有 arm-none-eabi-gcc 與 BSP）
  2. 本機編譯：安裝 arm-none-eabi-gcc，並設定環境變數 NUC140_BSP=NUC100BSP 的路徑"""


def cmd_check(args) -> int:
    checker = make_checker(args.remote)
    if checker is None:
        print(NO_BACKEND_HELP)
        return 2
    try:
        src = _read(args.file)
        if args.bundled:
            text, offset = src, None
        else:
            b = bundle(src)
            text, offset = b.text, b.user_line_offset
    except (OSError, ValueError) as e:
        print(f"✗ {e}")
        return 1
    res = checker(text)
    out = res.output if offset is None else remap_errors(res.output, offset)
    if res.ok:
        print("✓ 編譯通過")
        if out.strip():
            print(out)
        return 0
    print("✗ 編譯失敗")
    print(out)
    return 1


def _find_host_cc() -> list[str] | str | None:
    """主機 C 編譯器（模擬驗證用）；模擬器模組不存在或找不到編譯器回傳 None。"""
    try:
        return importlib.import_module("nuc140_agent.sim").find_host_cc()
    except Exception:
        return None


def cmd_gen(args) -> int:
    task = args.task
    if args.task_file:
        task = _read(args.task_file)
    if not task or not task.strip():
        print("✗ 請提供需求描述（TASK 或 --task-file）")
        return 2

    llm = importlib.import_module("nuc140_agent.llm")
    genmod = importlib.import_module("nuc140_agent.gen")

    checked = not args.no_check
    check_fn = None
    if checked:
        check_fn = make_checker(args.remote)
        if check_fn is None:
            print("！沒有可用的編譯後端，這次會跳過編譯驗證（設定方式見 `nuc140 check`）")
            checked = False
    if check_fn is None:
        check_fn = lambda text: CheckResult(True, "")      # noqa: E731

    sim_kwargs: dict = {}
    sim_recorder: dict = {}                                # 記下最後一次模擬結果，寫 sim.json 用
    sim_on = False
    if not args.no_sim:
        cc = _find_host_cc()
        if cc is None:
            print("！找不到主機 C 編譯器（或模擬器尚未安裝），這次會跳過模擬驗證（`nuc140 doctor` 可檢查）")
        else:
            sim_on = True
            raw_sim = genmod.make_sim_fn(args.sim_timeout, cc)

            def sim_fn(app_src, plan):
                res = raw_sim(app_src, plan)
                sim_recorder["result"] = res
                return res
            sim_kwargs["sim_fn"] = sim_fn

    proc = llm.ensure_server(args.server, args.engine, args.model, log=print)
    try:
        def chat_fn(msgs, temperature=None):           # 重試時 generate 會傳較高的 temperature
            t = args.temperature if temperature is None else temperature
            return llm.chat(msgs, url=args.server, temperature=t)
        if sim_on and not args.no_plan:
            def chat_json(msgs, response_format=None):
                extra = {"response_format": response_format} if response_format is not None else {}
                return llm.chat(msgs, url=args.server, temperature=0.0, max_tokens=1536, **extra)
            sim_kwargs["plan_fn"] = genmod.make_plan_fn(chat_json, log=print)
        result = genmod.generate(task, chat_fn, check_fn, max_rounds=args.rounds, log=print, **sim_kwargs)
    finally:
        if proc is not None:
            proc.terminate()

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    if result.app_code:
        (out / "app.c").write_text(result.app_code, encoding="utf-8")
    if result.main_c:
        (out / "main.c").write_text(result.main_c, encoding="utf-8")
    plan_dict = getattr(result, "plan", None)
    if plan_dict:
        (out / "plan.json").write_text(json.dumps(plan_dict, ensure_ascii=False, indent=2), encoding="utf-8")
    sim_result = sim_recorder.get("result")
    if sim_result is not None:
        data = dataclasses.asdict(sim_result) if dataclasses.is_dataclass(sim_result) else dict(vars(sim_result))
        (out / "sim.json").write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")

    print(f"嘗試了 {result.rounds} 輪")
    if plan_dict:
        for a in plan_dict.get("adjustments") or []:
            print(f"依題目修正規格：{a}")
        print("需求規格與推導出的檢查：")
        try:
            for line in plan_dict_summary_lines(plan_dict):
                print(f"  {line}")
        except (KeyError, TypeError, ValueError, AttributeError):
            pass                                           # 摘要只是方便閱讀，格式不對不影響結果
    verified = getattr(result, "verified", False)
    failures = getattr(result, "verify_failures", []) or []
    if sim_on:
        if verified:
            n = len(plan_dict["checks"]) if plan_dict else 0
            gaps = getattr(result, "gaps", None) or (plan_dict or {}).get("gaps") or []
            mark = "△ 模擬驗證通過，但有需求沒被檢查" if gaps else "✓ 模擬驗證通過"
            print(mark + "（通用檢查" + (f"與 {n} 項需求檢查）" if plan_dict else "；沒有需求規格，未做需求檢查）"))
            for gp in gaps:
                print(f"  ！未驗證：{gp}，請自己確認這部分")
        elif failures:
            print(f"✗ 模擬驗證未通過（{len(failures)} 項）：")
            for f in failures:
                print(f"  - {f}")
        elif result.ok:
            print("！模擬驗證被略過（模擬器無法執行）")
        for n in getattr(result, "notes", None) or []:
            print(f"！提醒（不影響通過）：{n}")
    if not result.ok:
        if failures and result.main_c:
            print(f"✗ 程式能編譯，但用完輪數仍未通過模擬驗證；失敗項最少的一版已輸出到 {out / 'main.c'} 供參考")
        else:
            print("✗ 沒有產出可用的程式")
            if result.last_output:
                print(result.last_output)
        return 1
    print("✓ 編譯通過" if checked else "✓ 已產生程式（未經編譯驗證）")
    print(f"已輸出 {out / 'app.c'}（只有你的邏輯）與 {out / 'main.c'}（含 HAL 的單檔）")
    print(f"把 {out / 'main.c'} 整份貼進 Keil 就能編譯")
    return 0


def cmd_img(args) -> int:
    from .img import image_to_c
    try:
        text, w, h = image_to_c(args.image, args.width, args.height, args.threshold,
                                args.invert, args.name)
    except OSError as e:
        print(f"✗ 無法讀取圖片：{e}")
        return 1
    if args.output:
        Path(args.output).write_text(text, encoding="utf-8")
        print(f"✓ 已輸出 {args.output}（{w}x{h}）")
    else:
        print(text, end="")
    macro = args.name.upper()
    print(f"/* 使用範例 */ lcd_bitmap(0, 0, {macro}_W, {macro}_H, {args.name});")
    return 0


def cmd_examples(args) -> int:
    files = sorted((data_dir() / "examples").glob("*.c"))
    if not args.name:
        for f in files:
            first = f.read_text(encoding="utf-8").splitlines()[0].strip("/* ").strip()
            print(f"{f.stem:16} {first}")
        return 0
    name = args.name.removesuffix(".c")
    for f in files:
        if f.stem == name:
            print(f.read_text(encoding="utf-8"), end="")
            return 0
    print(f"✗ 找不到範例 {args.name}，可用：{', '.join(f.stem for f in files)}")
    return 1


def cmd_doctor(args) -> int:
    def row(ok: bool, text: str) -> None:
        print(f"{'✓' if ok else '✗'} {text}")

    gcc = shutil.which("arm-none-eabi-gcc")
    row(bool(gcc), f"arm-none-eabi-gcc：{gcc or '未安裝（本機編譯用，遠端編譯可不裝）'}")
    bsp = os.environ.get("NUC140_BSP")
    row(bool(bsp) and Path(bsp).is_dir(), f"NUC140_BSP：{bsp or '未設定'}")
    remote = os.environ.get("NUC140_REMOTE")
    row(bool(remote), f"NUC140_REMOTE：{remote or '未設定'}")
    ssh = shutil.which("ssh")
    row(bool(ssh), f"ssh：{ssh or '找不到'}")
    server = shutil.which("llama-server")
    row(bool(server), f"llama-server：{server or '不在 PATH（可用 --engine 指定路徑）'}")
    try:
        alive = importlib.import_module("nuc140_agent.llm").server_alive(DEFAULT_SERVER)
    except Exception:
        alive = False
    row(bool(alive), f"推論伺服器 {DEFAULT_SERVER}：{'運作中' if alive else '沒有回應'}")
    try:
        cc = importlib.import_module("nuc140_agent.sim").find_host_cc()
        cc_text = " ".join(cc) if isinstance(cc, (list, tuple)) else cc
        row(bool(cc), f"主機 C 編譯器（模擬驗證用）：{cc_text or '找不到（模擬驗證會被略過）'}")
    except ImportError:
        row(False, "主機 C 編譯器（模擬驗證用）：模擬器尚未安裝（找不到 nuc140_agent.sim）")
    except Exception as e:
        row(False, f"主機 C 編譯器（模擬驗證用）：檢查失敗（{e}）")
    return 0


# ---------------------------------------------------------------- 解析與進入點

def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(prog="nuc140", description="Nu-LB-NUC140 單檔程式碼產生工具")
    sub = p.add_subparsers(dest="cmd", required=True)

    sub.add_parser("hal", help="印出 HAL 函式參考").set_defaults(fn=cmd_hal)

    s = sub.add_parser("bundle", help="合併 HAL 與使用者程式成單檔 main.c")
    s.add_argument("app")
    s.add_argument("-o", "--output", default="main.c")
    s.set_defaults(fn=cmd_bundle)

    s = sub.add_parser("check", help="編譯檢查")
    s.add_argument("file")
    s.add_argument("--remote")
    s.add_argument("--bundled", action="store_true", help="FILE 已經是合併後的單檔")
    s.set_defaults(fn=cmd_check)

    s = sub.add_parser("gen", help="用本機模型產生程式並自動編譯修正")
    s.add_argument("task", nargs="?")
    s.add_argument("--task-file")
    s.add_argument("--out", default="out")
    s.add_argument("--server", default=DEFAULT_SERVER)
    s.add_argument("--engine", help="llama-server 執行檔路徑（伺服器沒開時自動啟動）")
    s.add_argument("--model", help="GGUF 模型檔路徑")
    s.add_argument("--remote")
    s.add_argument("--rounds", type=int, default=3)
    s.add_argument("--no-check", action="store_true")
    s.add_argument("--temperature", type=float, default=0.2)
    s.add_argument("--no-sim", action="store_true", help="略過模擬驗證與需求規格")
    s.add_argument("--sim-timeout", type=float, default=15, metavar="SEC", help="單次模擬的逾時秒數（預設 15）")
    s.add_argument("--no-plan", action="store_true", help="只做通用模擬檢查，不額外呼叫模型產生需求規格")
    s.set_defaults(fn=cmd_gen)

    s = sub.add_parser("img", help="圖片轉 LCD 點陣圖 C 陣列")
    s.add_argument("image")
    s.add_argument("--width", type=int)
    s.add_argument("--height", type=int)
    s.add_argument("--threshold", type=int, default=128)
    s.add_argument("--invert", action="store_true")
    s.add_argument("--name", default="img")
    s.add_argument("-o", "--output")
    s.set_defaults(fn=cmd_img)

    s = sub.add_parser("examples", help="列出或顯示範例程式")
    s.add_argument("name", nargs="?")
    s.set_defaults(fn=cmd_examples)

    sub.add_parser("doctor", help="檢查環境設定").set_defaults(fn=cmd_doctor)
    return p


def main(argv=None) -> int:
    args = build_parser().parse_args(argv)
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
