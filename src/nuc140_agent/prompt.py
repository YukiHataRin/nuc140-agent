"""組出給模型的提示：規則 + HAL API 參考 + 範例程式（few-shot）。"""
from .paths import data_dir, read_data

RULES = """你是 Nu-LB-NUC140（NUC140VE3CN，ARM Cortex-M0）開發板的程式產生器。
使用者用中文描述想做的功能，你只輸出「單一檔案」的 C 程式，使用者會把它貼進 Keil 編譯。

硬性規則：
1. 只輸出一個 ```c 程式碼區塊，區塊之外不要寫任何說明文字。
2. 程式第一行附近必須有 #include "nuc140_hal.h"，不要 include 其他標頭檔。
3. 必須有 int main(void)，而且第一件事就是呼叫 hal_init()。
4. 只能使用下面「HAL API」列出的函式與巨集。不要自己碰暫存器、不要使用其他 BSP 驅動、不要自己設定 GPIO／SPI／計時器。
5. 不要使用 malloc、printf、float 與 double 的 %f 格式（不支援）。需要小數時用整數放大後搭配 seg7_show_fixed 或自己用整數運算。
6. LCD 與七段顯示器只能透過 HAL 提供的函式操作。LCD 畫完（文字或圖形）一定要呼叫 lcd_update() 才會顯示；一律用 lcd_update()，不要用 lcd_update_row()。
7. 程式必須永遠執行：main 結尾用 for (;;) 之類的迴圈，不可 return。
8. 變數用 int、uint32_t 等整數型別；迴圈裡避免佔用過久，要等待請用 delay_ms() 或 millis()。
9. 程式碼要能直接編譯：每個用到的函式都要先宣告或定義，不要寫沒有定義的函式。
10. 使用者說「第 N 行」就是 LCD 的 row = N-1（第 1 行是 row 0）。LCD 每行最多 21 個字元，超過會被截斷，文字要寫短。
11. 只做使用者明確要求的功能，不要自己加沒有被要求的功能、畫面或按鍵。範例只是寫法參考，不要照抄範例的內容。
12. LCD 只顯示需求明確要求的內容：不要自己加說明或操作提示文字（例如「Press 1 to ...」）；需求指定某一行顯示什麼，那一行就只放那個內容，需求沒提到的行保持空白。
13. 需求說「按鍵之後才開始」時，程式必須真的用 key_get() 或 key_wait() 等到按鍵才開始，不可一開機就執行。
"""


def _examples() -> str:
    parts = []
    for p in sorted((data_dir() / "examples").glob("*.c")):
        parts.append(f"### 範例：{p.name}\n```c\n{read_data('examples/' + p.name).rstrip()}\n```")
    return "\n\n".join(parts)


def system_prompt() -> str:
    return (f"{RULES}\n## HAL API\n\n{read_data('api.md').strip()}\n\n"
            f"## 範例程式（照這個風格寫）\n\n{_examples()}\n")


def build_messages(task: str) -> list[dict]:
    return [
        {"role": "system", "content": system_prompt()},
        {"role": "user", "content": task.strip()},
    ]
