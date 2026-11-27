"""用 arm-none-eabi-gcc 實際編譯合併後的 main.c，確認能過再給使用者。

後端：
  - 本機：PATH 上有 arm-none-eabi-gcc，且環境變數 NUC140_BSP 指向 NUC100BSP
  - 遠端：--remote HOST（或環境變數 NUC140_REMOTE），透過 ssh/scp 在該主機編譯
"""
import os
import shutil
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path

from .paths import data_dir

REMOTE_DIR = "nuc140/_agent_check"


@dataclass
class CheckResult:
    ok: bool
    output: str


def _tail(text: str, lines: int = 60) -> str:
    rows = text.strip().splitlines()
    return "\n".join(rows[-lines:])


def check_local(main_c: str, bsp: str | None = None) -> CheckResult:
    bsp = bsp or os.environ.get("NUC140_BSP")
    if not shutil.which("arm-none-eabi-gcc") or not bsp:
        return CheckResult(False, "本機沒有 arm-none-eabi-gcc 或沒設定 NUC140_BSP")
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / "src").mkdir()
        (Path(d) / "src" / "main.c").write_text(main_c, encoding="utf-8")
        shutil.copy(data_dir() / "Makefile", Path(d) / "Makefile")
        p = subprocess.run(["make", "all", f"BSP={bsp}"], cwd=d, capture_output=True, text=True)
    return CheckResult(p.returncode == 0, _tail(p.stdout + p.stderr))


def check_remote(main_c: str, host: str) -> CheckResult:
    def run(cmd: list[str]) -> subprocess.CompletedProcess:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=180)

    try:
        p = run(["ssh", "-o", "ConnectTimeout=15", host, f"mkdir -p {REMOTE_DIR}/src"])
        if p.returncode:
            return CheckResult(False, f"連不上 {host}：{p.stderr.strip()}")
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "main.c").write_text(main_c, encoding="utf-8")
            for src, dst in ((Path(d) / "main.c", f"{REMOTE_DIR}/src/main.c"),
                             (data_dir() / "Makefile", f"{REMOTE_DIR}/Makefile")):
                p = run(["scp", "-q", str(src), f"{host}:{dst}"])
                if p.returncode:
                    return CheckResult(False, f"傳檔失敗：{p.stderr.strip()}")
        p = run(["ssh", host, f"cd {REMOTE_DIR} && make clean >/dev/null && make all 2>&1"])
    except subprocess.TimeoutExpired:
        return CheckResult(False, "遠端編譯逾時")
    return CheckResult(p.returncode == 0, _tail(p.stdout + p.stderr))


def make_checker(remote: str | None):
    """依設定挑後端，回傳 check(main_c) -> CheckResult；沒有可用後端時回傳 None。"""
    remote = remote or os.environ.get("NUC140_REMOTE")
    if remote:
        return lambda text: check_remote(text, remote)
    if shutil.which("arm-none-eabi-gcc") and os.environ.get("NUC140_BSP"):
        return check_local
    return None
