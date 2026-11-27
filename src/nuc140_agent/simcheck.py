"""不需要理解需求的通用模擬檢查：只看軌跡裡有沒有明顯的錯誤，訊息寫給產碼的模型看。"""
from .sim import SimResult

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
        add(e.get("msg", ""))

    updates = result.events_of("lcd_update")
    last = result.snapshots[-1] if result.snapshots else None
    if last and last.get("lcd_pending"):
        if not updates:
            add("你有畫東西到 LCD，但從沒呼叫 lcd_update() 或 lcd_update_row()，螢幕不會顯示")
        elif max(e["t"] for e in updates) < result.duration_ms - LCD_IDLE_MS:
            add("最後一次繪圖後沒有再 lcd_update，最新內容沒有顯示")
    return [m for m in msgs if m]
