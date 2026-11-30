"""產碼迴圈：模型寫程式 -> 合併成單檔 -> 實際編譯 -> 失敗就把錯誤餵回去重寫。"""
import inspect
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
    plan: dict | None = None               # 需求規格（Plan.to_dict()）
    notes: list[str] = field(default_factory=list)   # 不影響通過與否的提醒（例如繪圖超出螢幕邊緣）
    gaps: list[str] = field(default_factory=list)    # 通過了但沒被任何檢查涵蓋的需求（不代表程式對）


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


def _soft_notes(result) -> list[str]:
    try:
        from .simcheck import soft_notes
    except ImportError:
        return []
    return soft_notes(result)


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


# 失敗訊息 -> 具體做法。小模型只看到「哪裡不對」常常不會改，直接告訴它怎麼改
FIX_HINTS: list[tuple[str, str]] = [
    (r"圖形亮點", "畫方塊請用 lcd_fill_rect(x, y, 6, 6, 1)（至少 3x3 的實心方塊），不要只用 lcd_pixel；"
                  "移動時每次先 lcd_clear() 再畫新位置，最後 lcd_update()。"),
    (r"超出螢幕寬度被截斷", "每行最多 21 個字元，請把那串文字縮短（或拆成兩行）。"),
    (r"預期 LCD 第 \d+ 行|列號可能放錯|列號",
     "「第 N 行」對應的 row 是 N-1：第 1 行 = row 0、第 3 行 = row 2。請把 lcd_text／lcd_printf 的第一個參數改成正確的列號。"),
    (r"只含數字|疊",
     "要更新同一行的文字，先 lcd_clear_row(row) 清掉舊內容，再 lcd_printf(row, 0, ...) 寫新內容，否則新舊文字會疊在一起。"),
    (r"LED 至少變化", "要「閃爍」就必須在迴圈裡重複 led_toggle()（或 led_write 交替 0xF 與 0）並搭配 delay_ms(200)，"
                      "亮滅各至少兩次以上，不能只亮一下。"),
    (r"預期七段顯示 0[，,]",
     "倒數到 0 時七段必須顯示 0：倒數迴圈要包含 0，例如 for (int i = 起始值; i >= 0; i--) { seg7_show(i); delay_ms(1000); }，"
     "跑完這個迴圈之後才開始閃 LED。"),
    (r"還沒開始", "要等按鍵才開始：用 key_wait() 或 while (key_get() != 1) {} 等到按鍵再開始，開機後七段不要自己變動。"),
    (r"從沒呼叫過? lcd_update|沒有呼叫 lcd_update|最後一次繪圖後", "畫完之後要呼叫 lcd_update()，畫面才會真的更新。"),
    (r"方向.*移動|沒有轉向",
     "移動要用變數記位置，每次迴圈改變位置並在碰到邊界時反向（dx = -dx）；每次移動後 lcd_clear()、重畫、lcd_update()，再 delay_ms(30~50)。"),
    (r"依序輪流亮|換一顆",
     "跑馬燈：用變數 i 記錄現在亮哪一顆，迴圈裡 led_write(1 << i); delay_ms(間隔); i = (i + 1) % 4;，一次只亮一顆，四顆都要輪到。"),
    (r"預期 LED\d 亮|預期 LED\d 滅",
     "按鍵切換 LED：用一個狀態變數 on，每次 key_get() 回傳指定的鍵就 on = !on，然後 led_set(編號, on)，"
     "同時用 lcd_clear_row(行) 清掉舊文字再顯示對應的 ON／OFF 文字；沒按鍵時不要改變 LED。"),
    (r"預期 LCD 不含",
     "那段文字只能在指定的時機（例如倒數到 0 之後）才顯示，之前不能出現在 LCD 上；時機到了再 lcd_text，不要一開始就畫。"),
    (r"卡住|沒有呼叫 delay_ms", "主迴圈裡一定要有 delay_ms() 或 key_get()／key_wait()，否則程式會卡住。"),
]
MAX_HINTS = 5
UNKNOWN_FUNC_RE = re.compile(r"undefined reference to [`']([A-Za-z_]\w*)'|implicit declaration of function [`']([A-Za-z_]\w*)'")


def hints_for(failures: list[str]) -> list[str]:
    """依失敗訊息挑出具體的修改做法（去重、最多 MAX_HINTS 條）。"""
    text = "\n".join(failures)
    out: list[str] = []
    for pattern, hint in FIX_HINTS:
        if re.search(pattern, text) and hint not in out:
            out.append(hint)
    return out[:MAX_HINTS]


def compile_hints(output: str) -> list[str]:
    """編譯錯誤裡的「不存在的函式」：明講只能用 API 文件列出的函式。"""
    names: list[str] = []
    for m in UNKNOWN_FUNC_RE.finditer(output):
        n = m.group(1) or m.group(2)
        if n not in names:
            names.append(n)
    out = [f"{n}() 不是 HAL 的函式，不存在。只能使用上面 API 文件列出的函式（要清除 LCD 某一行用 lcd_clear_row(row)）。"
           for n in names[:3]]
    if re.search(r"too many arguments to function [`']lcd_text[`']", output):
        out.append("lcd_text(row, col, s) 只接受一個字串，不能帶格式參數；要顯示變數的值請用 lcd_printf(row, col, \"%02d\", 變數)。")
    return out


def _call_chat(chat_fn, messages: list[dict], temperature: float | None) -> str:
    """chat_fn 若支援 temperature 參數就傳進去（重試時升溫避免模型重複同一個答案）；不支援就照舊呼叫。"""
    if temperature is not None:
        try:
            params = inspect.signature(chat_fn).parameters
        except (TypeError, ValueError):
            params = {}
        if "temperature" in params or any(p.kind is inspect.Parameter.VAR_KEYWORD for p in params.values()):
            return chat_fn(messages, temperature=temperature)
    return chat_fn(messages)


def _norm(code: str) -> str:
    return re.sub(r"\s+", "", code)


DERIVED_NOTE = ("（以上期望由需求規格推導；若你確信程式符合需求，"
                "請維持原本正確的部分，只修改確實不符的地方）")


def verify_feedback(failures: list[str], result, derived: bool = False, plan: "spec.Plan | None" = None) -> str:
    """把模擬失敗項目與結束時的畫面摘要，組成回饋給模型的訊息。

    failures 只放真正失敗的項目；derived=True 表示其中有由需求規格推導的檢查，會加註一句提醒。"""
    snap = None
    if hasattr(result, "snap_at"):
        snap = result.snap_at(getattr(result, "duration_ms", 0))
    if snap is None and getattr(result, "snapshots", None):
        snap = result.snapshots[-1]
    lines = ["程式能編譯，但在模擬執行時發現下列問題："]
    lines += [f"{i}. {f}" for i, f in enumerate(failures, 1)]
    if derived:
        lines.append(DERIVED_NOTE)
    hints = spec.site_hints(plan, result, failures)           # 先放「指到哪一行程式碼」的具體指示
    hints += [h for h in hints_for(failures) if h not in hints]
    hints = hints[:MAX_HINTS + 3]
    if hints:
        lines += ["", "具體做法："] + [f"- {h}" for h in hints]
    lines += ["", "模擬結束時的畫面摘要："] + spec.snapshot_summary(snap)
    lines += ["", "請只修正這些問題、不要加沒有要求的功能，輸出完整程式，仍然只放在一個 ```c 區塊。"]
    return "\n".join(lines)


def _as_list(feedback) -> list[str]:
    if not feedback:
        return []
    items = [feedback] if isinstance(feedback, str) else list(feedback)
    return [f.strip() for f in items if f and f.strip()]


def user_feedback_message(feedbacks: list[str]) -> str:
    """使用者看過程式後的意見，轉成給模型的訊息。最後一則是這次要改的，前面的是先前已提過、不能改壞的。"""
    lines = ["使用者實際看過、跑過上面這份程式後，說有問題："]
    lines.append(feedbacks[-1])
    if len(feedbacks) > 1:
        lines += ["", "使用者先前也提過這些意見（應該已經改好，不要改回去）："]
        lines += [f"- {f}" for f in feedbacks[:-1]]
    lines += ["", "請依使用者的意見修改程式；沒被指出有問題的部分保持原樣，不要加沒有要求的功能。",
              "輸出完整程式，仍然只放在一個 ```c 區塊。"]
    return "\n".join(lines)


def generate(task: str, chat_fn: Callable[[list[dict]], str],
             check_fn: Callable[[str], CheckResult] | None,
             max_rounds: int = 3, log=print,
             plan_fn: "Callable[[str], spec.Plan | None] | None" = None,
             sim_fn: "Callable[[str, spec.Plan | None], object] | None" = None,
             prior_code: str | None = None,
             feedback: "list[str] | str | None" = None) -> GenResult:
    """產碼迴圈。sim_fn 有給時，編譯通過後再做模擬驗證（通用檢查 + 需求規格），失敗同樣回饋給模型。

    prior_code + feedback：接續修改。從已經有的程式出發，把使用者的意見（可以是好幾則，最後一則是這次的）
    告訴模型，再照一樣的流程編譯、模擬驗證、自動回饋；使用者的意見也會併進需求規格的來源文字。"""
    messages = build_messages(task)
    feedbacks = _as_list(feedback)
    plan_task = task
    seen: set[str] = set()                         # 已經試過的程式（去空白後），偵測模型重複同一個答案
    if prior_code and feedbacks:
        messages.append({"role": "assistant", "content": f"```c\n{prior_code.rstrip()}\n```"})
        messages.append({"role": "user", "content": user_feedback_message(feedbacks)})
        seen.add(_norm(prior_code))
        plan_task = task.strip() + "\n使用者補充／修正：" + "；".join(feedbacks)
    app_code = main_c = last_output = ""
    ok = ran_check = False
    rounds = 0
    plan: spec.Plan | None = None
    plan_done = False
    verify_failures: list[str] = []
    notes: list[str] = []
    repeats = 0
    cands: list[tuple[int, str, str, list[str]]] = []      # 能編譯的候選：(失敗項數, app, main, 失敗項)
    for rounds in range(1, max_rounds + 1):
        verify_failures = []
        log(f"[第 {rounds}/{max_rounds} 輪] 請模型產生程式…")
        temp = None if rounds == 1 else min(0.9, 0.5 + 0.15 * (rounds - 2) + 0.2 * repeats)   # 重試升溫
        reply = _call_chat(chat_fn, messages, temp)
        messages.append({"role": "assistant", "content": reply})

        code = extract_c(reply)
        if code is None:
            last_output = "回覆裡找不到 C 程式碼區塊"
            log(f"  {last_output}")
            messages.append({"role": "user", "content": "你的回覆沒有程式碼。請只輸出一個 ```c 程式碼區塊，內含完整程式。"})
            continue
        if seen and _norm(code) in seen:               # 和之前某一版完全一樣：不必再編譯模擬，直接要求它改
            repeats += 1                                # last_output 保留上一輪真正的錯誤訊息，不要蓋掉
            log("  模型重複輸出同一份程式，要求它依回饋修改")
            messages.append({"role": "user", "content": (
                "你這次輸出的程式和之前某一版完全一樣，上面列出的問題完全沒有修正。"
                "請務必照「具體做法」修改程式碼（改變實作方式），不要重複同樣的答案；輸出完整程式，仍然只放在一個 ```c 區塊。")})
            continue
        seen.add(_norm(code))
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
                ch = compile_hints(res.output)
                hint_text = ("\n具體做法：\n" + "\n".join(f"- {h}" for h in ch) + "\n") if ch else ""
                messages.append({"role": "user", "content": (
                    "編譯失敗，錯誤訊息如下（行號是你的程式 app.c 的行號）：\n"
                    f"{last_output}\n{hint_text}\n請修正後輸出完整的程式碼，仍然只放在一個 ```c 區塊。")})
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
            log("  請模型整理需求規格…")
            try:
                plan = plan_fn(plan_task)
            except Exception as e:                 # 規劃失敗只降級，不中斷產碼
                log(f"  需求規格產生失敗（{e}），只做通用模擬檢查")
                plan = None
            if plan is None:
                log("  沒有取得需求規格，只做通用模擬檢查")
            else:
                for a in plan.adjustments:
                    log(f"  依題目修正規格：{a}")
                for line in spec.plan_summary_lines(plan):
                    log(f"  {line}")
                for gp in plan.gaps:
                    log(f"  ！未驗證：{gp}")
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
        notes = _soft_notes(result)
        failures = _generic_checks(result)
        plan_failures = spec.evaluate(plan, result) if plan is not None else []
        failures = failures + plan_failures
        if not failures:
            log("  模擬驗證通過")
            return GenResult(True, app_code, main_c, rounds, last_output, ran_check,
                             verified=True, plan=plan.to_dict() if plan else None, notes=notes,
                             gaps=list(plan.gaps) if plan else [])
        verify_failures = failures
        cands.append((len(failures), app_code, main_c, failures))
        last_output = "模擬驗證未通過：\n" + "\n".join(failures)
        log(f"  模擬驗證發現 {len(failures)} 個問題，回饋給模型")
        messages.append({"role": "user", "content": verify_feedback(failures, result, derived=bool(plan_failures), plan=plan)})
    if cands:                                      # 用完輪數：輸出「能編譯且失敗項最少」的那一版（同分取較新的），而不是最後一版
        best = min(enumerate(cands), key=lambda t: (t[1][0], -t[0]))[1]
        if best[1] != app_code:
            log(f"  改輸出失敗項最少的一版（{best[0]} 項未通過），最後一輪的版本比較差")
        return GenResult(False, best[1], best[2], rounds, "模擬驗證未通過：\n" + "\n".join(best[3]), ran_check,
                         verify_failures=best[3], plan=plan.to_dict() if plan else None, notes=notes)
    return GenResult(False, app_code, main_c, rounds, last_output, ran_check,
                     verify_failures=verify_failures, plan=plan.to_dict() if plan else None)


def make_plan_fn(chat_json: Callable[[list[dict], "dict | None"], str], log=print):
    """建立 plan_fn。chat_json(messages, response_format) -> 回覆文字（溫度請設 0）。

    模型只填行為規格（spec.parse_spec 容錯解析），驗收檢查由 spec.derive_plan 推導。
    先帶 JSON schema 約束；伺服器回錯誤（例如不支援）就退回不帶約束重試一次。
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
                log(f"  需求規格請求失敗：{e2}")
                return None
        try:
            fixed, adjustments = spec.reconcile_spec(task, spec.parse_spec(text))
            plan = spec.derive_plan(fixed)
            plan.adjustments = adjustments
            plan.gaps = spec.coverage_gaps(task, plan)
            return plan
        except spec.PlanError as e:
            log(f"  無法解析行為規格：{e}")
            return None
    return plan_fn


DEFAULT_SIM_DURATION_MS = 3000


def make_sim_fn(timeout: float = 15, cc: "list[str] | str | None" = None):
    """建立 sim_fn：用 sim.run_sim 執行；按鍵、長度、快照時間點由需求規格決定。"""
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
