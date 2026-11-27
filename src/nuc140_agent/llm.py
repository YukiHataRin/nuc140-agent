"""本機 llama-server（OpenAI 相容 API）的最小客戶端：只用標準函式庫，方便打包成 exe。"""
import json
import os
import subprocess
import time
import urllib.error
import urllib.request
from urllib.parse import urlparse

DEFAULT_URL = "http://127.0.0.1:8080"


def chat(messages: list[dict], url: str = DEFAULT_URL, model: str = "local",
         temperature: float = 0.2, max_tokens: int = 2048, timeout: float = 600,
         response_format: dict | None = None) -> str:
    """送出一次對話（非串流），回傳模型的文字回覆。

    response_format 有值時原樣放進請求（例如 llama-server 的 json_schema 約束輸出）。
    """
    payload = {
        "model": model,
        "messages": messages,
        "temperature": temperature,
        "max_tokens": max_tokens,
        "stream": False,
    }
    if response_format is not None:
        payload["response_format"] = response_format
    body = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(
        url.rstrip("/") + "/v1/chat/completions", data=body,
        headers={"Content-Type": "application/json"}, method="POST")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            data = json.loads(resp.read().decode("utf-8"))
    except urllib.error.HTTPError as e:
        raise RuntimeError(f"模型伺服器回傳 HTTP {e.code}：{e.read().decode('utf-8', 'replace')[:300]}") from e
    except (urllib.error.URLError, OSError) as e:
        raise RuntimeError(f"連不上模型伺服器 {url}：{e}") from e
    try:
        return data["choices"][0]["message"]["content"] or ""
    except (KeyError, IndexError, TypeError) as e:
        raise RuntimeError(f"模型伺服器回應格式不符：{str(data)[:300]}") from e


def server_alive(url: str = DEFAULT_URL) -> bool:
    """伺服器是否可用：/health 或 /v1/models 任一個回 200 就算。"""
    for path in ("/health", "/v1/models"):
        try:
            with urllib.request.urlopen(url.rstrip("/") + path, timeout=2) as resp:
                if resp.status == 200:
                    return True
        except (urllib.error.URLError, OSError, ValueError):
            continue
    return False


def ensure_server(url: str, engine: str | None, model: str | None, log=print,
                  wait_seconds: float = 180) -> "subprocess.Popen | None":
    """確保 llama-server 可用。

    已經活著 -> 回傳 None。沒活且有 engine 與 model -> 啟動它並等到可用，回傳 Popen（呼叫端結束時要 terminate）。
    沒活又沒給 engine/model、或啟動逾時／提前結束 -> 丟 RuntimeError。
    """
    if server_alive(url):
        return None
    if not engine or not model:
        raise RuntimeError(
            f"{url} 沒有模型伺服器在執行。請先啟動 llama-server，或用 --engine 與 --model 讓我幫你啟動。")
    port = urlparse(url).port or 8080
    cmd = [engine, "-m", model, "--port", str(port), "--host", "127.0.0.1",
           "-c", "8192", "-t", str(os.cpu_count() or 4)]
    log(f"啟動模型伺服器：{' '.join(cmd)}")
    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.time() + wait_seconds
    while time.time() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(f"模型伺服器啟動後立刻結束（exit code {proc.returncode}），請檢查 engine 與 model 路徑。")
        if server_alive(url):
            log("模型伺服器已就緒")
            return proc
        time.sleep(0.5)
    proc.terminate()
    raise RuntimeError(f"等了 {wait_seconds:.0f} 秒模型伺服器仍未就緒（模型太大或載入太慢？）")
