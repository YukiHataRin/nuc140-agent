"""產碼迴圈：模型寫程式 -> 合併成單檔 -> 實際編譯 -> 失敗就把錯誤餵回去重寫。"""
import re
from dataclasses import dataclass, field
from typing import Callable

from . import spec
from .bundle import bundle, remap_errors
from .check import CheckResult
from .prompt import build_messages

FENCE_RE = re.compile(r"```[ \t]*(?:[cC]|cpp|c\+\+)?[ \t]*\n(.*?)```", re.S)
OPEN_FENCE_RE = re.compile(r"```[ \t]*(?:[cC]|cpp|c\+\+)?[ \t]*\n(.*)\Z", re.S)
DIAG_START_RE = re.compile(r"^\S.*:\d+:(\d+:)?\s*(error|warning|note)\b|^\S.*(undefined reference|ld returned)")
MAX_FEEDBACK_LINES = 40


@dataclass
class GenResult:
    ok: bool
    app_code: str
    main_c: str
    rounds: int
    last_output: str
    checked: bool
    verified: bool = False                 # 模擬驗證有跑且全部通過
    verify_failures: list[str] = field(default_factory=list)
    plan: dict | None = None               # 需求清單（Plan.to_dict()）


def extract_c(reply: str) -> str | None:
    """取出模型回覆裡的 C 程式碼：最後一個程式碼區塊；沒有區塊但看起來像 C 就整段回傳。"""
    blocks = [b.strip("\n") for b in FENCE_RE.findall(reply) if b.strip()]
    if blocks:
        return blocks[-1]
    m = OPEN_FENCE_RE.search(reply)                    # 模型被截斷、沒有收尾的 ```
    if m and m.group(1).replace("```", "").strip():
        return m.group(1).replace("```", "").strip("\n")
    if "int main" in reply or "#include" in reply:
        return reply.strip("\n")
    return None


def error_feedback(output: str, offset: int) -> str:
    """從編譯輸出挑出 error 相關的行，行號換成使用者程式（app.c）的行號，最多約 40 行。"""
    text = remap_errors(output, offset)
    kept: list[str] = []
    keep = False
    for line in text.splitlines():
        if DIAG_START_RE.match(line):
            keep = ("error" in line) or ("undefined reference" in line) or ("ld returned" in line)
        elif line and not line[0].isspace() and not line[0].isdigit():
            keep = False                               # 非診斷區塊的行（make 訊息等）
        if keep:
            kept.append(line)
    if not kept:
        kept = text.strip().splitlines()
    return "\n".join(kept[:MAX_FEEDBACK_LINES])


def _sim_unavailable_cls():
    """A 線的 SimUnavailable；模擬器還沒安裝時回傳空 tuple（except 不會攔到任何東西）。"""
    try:
        from .sim import SimUnavailable
        return SimUnavailable
    except ImportError:
        return ()


def _generic_checks(result) -> list[str]:
    """通用模擬檢查（simcheck）；simcheck 不存在時只做最基本的結束狀態檢查。"""
    try:
        from .simcheck import generic_checks
    except ImportError:
        exit_ = getattr(result, "exit", "ok")
        if exit_ == "hang":
            return ["程式在模擬時卡住沒有回應（無窮迴圈卻沒有 delay_ms／key 等待？）"]
        if exit_ == "crash":
            return [f"程式在模擬時當掉：{getattr(result, 'stderr', '')[:200]}"]
        if exit_ == "compile_error":
            return [f"模擬用的編譯失敗：{getattr(result, 'compile_error', '')}"]
        return []
    return generic_checks(result)


def verify_feedback(failures: list[str], result) -> str:
    """把模擬失敗項目與結束時的畫面摘要，組成回饋給模型的訊息。"""
    snap = None
    if hasattr(result, "snap_at"):
        snap = result.snap_at(getattr(result, "duration_ms", 0))
    if snap is None and getattr(result, "snapshots", None):
        snap = result.snapshots[-1]
    lines = ["程式能編譯，但在模擬執行時發現下列問題："]
    lines += [f"{i}. {f}" for i, f in enumerate(failures, 1)]
    lines += ["", "模擬結束時的畫面摘要："] + spec.snapshot_summary(snap)
    lines += ["", "請只修正這些問題、不要加沒有要求的功能，輸出完整程式，仍然只放在一個 ```c 區塊。"]
    return "\n".join(lines)


def generate(task: str, chat_fn: Callable[[list[dict]], str],
             check_fn: Callable[[str], CheckResult] | None,
             max_rounds: int = 3, log=print,
             plan_fn: "Callable[[str], spec.Plan | None] | None" = None,
             sim_fn: "Callable[[str, spec.Plan | None], object] | None" = None) -> GenResult:
    """產碼迴圈。sim_fn 有給時，編譯通過後再做模擬驗證（通用檢查 + 需求清單），失敗同樣回饋給模型。"""
    messages = build_messages(task)
    app_code = main_c = last_output = ""
    ok = ran_check = False
    rounds = 0
    plan: spec.Plan | None = None
    plan_done = False
    verify_failures: list[str] = []
    for rounds in range(1, max_rounds + 1):
        verify_failures = []
        log(f"[第 {rounds}/{max_rounds} 輪] 請模型產生程式…")
        reply = chat_fn(messages)
        messages.append({"role": "assistant", "content": reply})

        code = extract_c(reply)
        if code is None:
            last_output = "回覆裡找不到 C 程式碼區塊"
            log(f"  {last_output}")
            messages.append({"role": "user", "content": "你的回覆沒有程式碼。請只輸出一個 ```c 程式碼區塊，內含完整程式。"})
            continue
        app_code = code

        try:
            bundled = bundle(code)
        except ValueError as e:
            last_output = str(e)
            log(f"  合併失敗：{last_output}")
            messages.append({"role": "user", "content": f"程式有問題：{last_output}。請輸出修正後的完整程式，仍然只放在一個 ```c 區塊。"})
            continue
        main_c = bundled.text

        if check_fn is not None:
            log("  編譯檢查中…")
            ran_check = True
            res = check_fn(main_c)
            if not res.ok:
                last_output = error_feedback(res.output, bundled.user_line_offset)
                log("  編譯失敗，把錯誤訊息回饋給模型")
                messages.append({"role": "user", "content": (
                    "編譯失敗，錯誤訊息如下（行號是你的程式 app.c 的行號）：\n"
                    f"{last_output}\n\n請修正後輸出完整的程式碼，仍然只放在一個 ```c 區塊。")})
                continue
            log("  編譯通過")
            last_output = res.output
        else:
            last_output = ""

        if sim_fn is None:
            return GenResult(True, app_code, main_c, rounds, last_output, ran_check)

        # ---- 模擬驗證
        if plan_fn is not None and not plan_done:
            plan_done = True                       # 整個任務只規劃一次
            log("  請模型整理需求檢查清單…")
            try:
                plan = plan_fn(task)
            except Exception as e:                 # 規劃失敗只降級，不中斷產碼
                log(f"  需求清單產生失敗（{e}），只做通用模擬檢查")
                plan = None
            if plan is None:
                log("  沒有取得需求清單，只做通用模擬檢查")
            else:
                for line in spec.plan_summary_lines(plan):
                    log(f"  {line}")
        log("  模擬執行中…")
        try:
            result = sim_fn(app_code, plan)
        except _sim_unavailable_cls() as e:
            log(f"  無法做模擬驗證（{e}），略過")
            return GenResult(True, app_code, main_c, rounds, last_output, ran_check,
                             plan=plan.to_dict() if plan else None)
        except Exception as e:
            log(f"  模擬器發生錯誤（{e}），略過模擬驗證")
            return GenResult(True, app_code, main_c, rounds, last_output, ran_check,
                             plan=plan.to_dict() if plan else None)
        failures = _generic_checks(result)
        if plan is not None:
            failures = failures + spec.evaluate(plan, result)
        if not failures:
            log("  模擬驗證通過")
            return GenResult(True, app_code, main_c, rounds, last_output, ran_check,
                             verified=True, plan=plan.to_dict() if plan else None)
        verify_failures = failures
        last_output = "模擬驗證未通過：\n" + "\n".join(failures)
        log(f"  模擬驗證發現 {len(failures)} 個問題，回饋給模型")
        messages.append({"role": "user", "content": verify_feedback(failures, result)})
    return GenResult(False, app_code, main_c, rounds, last_output, ran_check,
                     verify_failures=verify_failures, plan=plan.to_dict() if plan else None)


def make_plan_fn(chat_json: Callable[[list[dict], "dict | None"], str], log=print):
    """建立 plan_fn。chat_json(messages, response_format) -> 回覆文字（溫度請設 0）。

    先帶 JSON schema 約束；伺服器回錯誤（例如不支援）就退回不帶約束重試一次，再用容錯解析。
    解析不了回傳 None（呼叫端會降級成只做通用檢查）。
    """
    def plan_fn(task: str) -> "spec.Plan | None":
        messages = spec.plan_messages(task)
        try:
            text = chat_json(messages, spec.PLAN_RESPONSE_FORMAT)
        except Exception as e:
            log(f"  約束輸出格式失敗（{e}），改用一般模式重試")
            try:
                text = chat_json(messages, None)
            except Exception as e2:
                log(f"  需求清單請求失敗：{e2}")
                return None
        try:
            return spec.parse_plan(text)
        except spec.PlanError as e:
            log(f"  無法解析需求清單：{e}")
            return None
    return plan_fn


DEFAULT_SIM_DURATION_MS = 3000


def make_sim_fn(timeout: float = 15, cc: "list[str] | str | None" = None):
    """建立 sim_fn：用 sim.run_sim 執行；按鍵、長度、快照時間點由需求清單決定。"""
    def sim_fn(app_src: str, plan: "spec.Plan | None"):
        from . import sim
        if plan is not None:
            keys, duration, snaps = spec.plan_times(plan)
        else:
            keys, duration, snaps = [], DEFAULT_SIM_DURATION_MS, []
        snaps = sorted(set(snaps) | {max(duration - 1, 0)})      # 一律多拍一張結束時的畫面
        return sim.run_sim(app_src, keys=keys, duration_ms=duration, snapshots=snaps,
                           timeout=timeout, cc=cc)
    return sim_fn
