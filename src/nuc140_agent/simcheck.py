"""不需要理解需求的通用模擬檢查：只看軌跡裡有沒有明顯的錯誤，訊息寫給產碼的模型看。"""
from .sim import SimResult

# 只提醒、不算失敗的警告：例如方塊滑到邊緣有幾個像素被截掉，在動畫裡很常見，不該逼模型修改。
# 真的什麼都沒畫出來，需求規格的「圖形亮點」檢查會另外抓到。
SOFT_PREFIXES = ("有繪圖座標超出",)


def _is_soft(msg: str) -> bool:
    return msg.startswith(SOFT_PREFIXES)


def soft_notes(result: SimResult) -> list[str]:
    """不影響通過與否、只顯示給使用者看的提醒（去重）。"""
    out: list[str] = []
    for e in result.events_of("warn"):
        m = e.get("msg", "")
        if m and _is_soft(m) and m not in out:
            out.append(m)
    return out


LCD_IDLE_MS = 500          # 最後這段時間內沒有 lcd_update 且仍有未更新的繪圖，才算「忘了更新」


def generic_checks(result: SimResult) -> list[str]:
    msgs: list[str] = []

    def add(m: str) -> None:
        if m not in msgs:
            msgs.append(m)

    if result.exit == "compile_error":
        add(f"程式在模擬器編譯失敗：{(result.compile_error or '').strip() or '（沒有訊息）'}")
        return msgs
    if result.exit == "hang":
        add("程式在模擬時完全卡住（沒有呼叫 delay_ms／key_get 等讓時間前進的函式的無窮迴圈）")
        return msgs
    if result.exit == "crash":
        detail = result.stderr.strip().splitlines()[-1] if result.stderr.strip() else ""
        add("程式在模擬時崩潰了（常見原因：陣列索引超出範圍、使用空指標、除以 0）"
            + (f"：{detail}" if detail else ""))
        return msgs

    for e in result.events_of("warn"):
        if not _is_soft(e.get("msg", "")):
            add(e.get("msg", ""))

    updates = result.events_of("lcd_update")
    last = result.snapshots[-1] if result.snapshots else None
    if last and last.get("lcd_pending"):
        if not updates:
            add("你有畫東西到 LCD，但從沒呼叫 lcd_update() 或 lcd_update_row()，螢幕不會顯示")
        elif max(e["t"] for e in updates) < result.duration_ms - LCD_IDLE_MS:
            add("最後一次繪圖後沒有再 lcd_update，最新內容沒有顯示")
    return [m for m in msgs if m]
