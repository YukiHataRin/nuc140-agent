#!/usr/bin/env python3
"""把 alex_check.py 的輸出換算成分數（EX 沒有自動檢查，滿分 90）。用法：python3 alex_points.py final.c"""
import subprocess, sys, os
here = os.path.dirname(os.path.abspath(__file__))
out = subprocess.run([sys.executable, os.path.join(here, 'alex_check.py'), sys.argv[1]], capture_output=True, text=True).stdout
lines = [l for l in out.splitlines() if l.startswith(('PASS', 'FAIL'))]
def stage(keys, pts, skip=()):
    L = [l for l in lines if any(k in l for k in keys) and not any(s in l for s in skip)]
    return pts if L and all(l.startswith('PASS') for l in L) else 0
S = [('P1', stage(['P1 開機上方', 'P1 圖下方', 'P1 文字在', 'P1 按任意鍵'], 20)),
     ('P2', stage(['P1/P2', 'P2 '], 20)), ('P3', stage(['P3 '], 15)), ('P4', stage(['P4 '], 10)),
     ('P5', stage(['P5 ', '恢復後還能移動'], 20)), ('P6', stage(['P6 '], 5))]
print(' '.join('%s=%d' % s for s in S), 'total=%d/90' % sum(v for _, v in S))
