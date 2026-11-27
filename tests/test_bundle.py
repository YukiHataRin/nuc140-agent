import pytest

from nuc140_agent.bundle import INCLUDE_RE, bundle, remap_errors
from nuc140_agent.paths import read_data

APP = '#include "nuc140_hal.h"\n\nint main(void)\n{\n    hal_init();\n    for (;;);\n}\n'


def stripped(src: str) -> str:
    """bundle 實際放進合併檔的使用者程式：先移除 include，再去掉前後空行。"""
    return src.replace('#include "nuc140_hal.h"', "").strip("\n")


def test_include_is_removed_and_main_kept():
    b = bundle(APP)
    assert '#include "nuc140_hal.h"' not in b.text.split("使用者程式")[-1]
    assert "int main(void)" in b.text


@pytest.mark.parametrize("inc", ['#include "nuc140_hal.h"', '#include <nuc140_hal.h>',
                                 '  #  include   "nuc140_hal.h"  '])
def test_include_variants(inc):
    b = bundle(f"{inc}\nint main(void){{return 0;}}\n")
    user = b.text.split("使用者程式 =====")[-1]
    assert "nuc140_hal.h" not in user


def test_missing_main_raises():
    with pytest.raises(ValueError):
        bundle('#include "nuc140_hal.h"\nvoid f(void){}\n')


def test_hal_part_matches_data_file_and_offset():
    hal = read_data("nuc140_hal.h")
    b = bundle(APP)
    assert b.text.startswith(hal.rstrip("\n"))
    lines = b.text.splitlines()
    # user_line_offset 之後就是使用者程式；include 那行只清空內容、行數不變，行號才與原檔一致
    assert lines[b.user_line_offset:] == INCLUDE_RE.sub("", APP).rstrip("\n").splitlines()
    assert len(lines[b.user_line_offset:]) == len(APP.rstrip("\n").splitlines())


def test_remap_errors_converts_user_lines():
    out = "src/main.c:105:3: error: 'x' undeclared\nmain.c:106:1: warning: foo"
    got = remap_errors(out, 100)
    assert "app.c:5:3: error" in got and "app.c:6:1: warning" in got
    assert "main.c:105" not in got


def test_remap_errors_marks_hal_lines():
    got = remap_errors("main.c:10:5: error: bar", 100)
    assert "nuc140_hal.h" in got and "app.c" not in got


def test_remap_errors_real_roundtrip():
    app = APP.replace("hal_init();", "hal_init(); undefined_fn();")
    b = bundle(app)
    bad_line = next(i for i, l in enumerate(b.text.splitlines(), 1) if "undefined_fn" in l)
    got = remap_errors(f"main.c:{bad_line}:20: error: implicit declaration", b.user_line_offset)
    assert "app.c:" in got
    n = int(got.split("app.c:")[1].split(":")[0])
    assert "undefined_fn" in app.splitlines()[n - 1]        # 行號與使用者原本的程式一致
