#!/usr/bin/env python3
"""第三次上機考模擬題 B【Piano Hero】PC 模擬自動驗收：python3 exam3b_check.py answer.c"""
import sys, os, hashlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, bitmap_match, near, has_freq, px, hrun

POINTS = {'P1': 20, 'P2': 20, 'P3': 15, 'P4': 10, 'P5': 20, 'P6': 5, 'EX': 10}
HZ = [523, 587, 659, 698, 784, 880, 988]

def notes(d):
    """[(lane, top, bottom)]：每條軌道 16 格整列都亮的列，連續幾列＝一個音符（y=56 判定線那列看上下）"""
    out = []
    for i in range(7):
        x0 = 1 + 18 * i
        full = [y for y in range(8, 64) if all(px(d, x, y) for x in range(x0, x0 + 16))]
        rows = set(full)
        if 56 in rows and 55 not in rows and 57 not in rows: rows.discard(56)
        ys = sorted(rows); grp = []
        for y in ys:
            if grp and y == grp[-1][1] + 1: grp[-1][1] = y
            else: grp.append([y, y])
        for a, b in grp:
            if 2 <= b - a + 1 <= 6: out.append((i, a, b))
    return out

def h(d, x0, y0, x1, y1): return hashlib.md5(''.join(d['lcd'][y][x0:x1 + 1] for y in range(y0, y1 + 1)).encode()).hexdigest()
def segv(d):
    s = d['seg'].replace('_', '')
    return int(s) if s.isdigit() else None

def play(s, until_ms, target=(52, 54), stop_fn=None, hit_log=None):
    """自動按鍵：某條軌道最下面的音符底部進入 target 範圍就按那個鍵。回傳最後一次 dump"""
    d = None; tend = s.t + until_ms
    while s.t < tend:
        s.wait(10); d = s.dump('p')
        if stop_fn and stop_fn(d): return d
        low = {}
        for ln, a, b in notes(d):
            if ln not in low or b > low[ln]: low[ln] = b
        for ln, b in sorted(low.items(), key=lambda kv: -kv[1]):
            if target[0] <= b <= target[1]:
                before = segv(d); s.key(ln + 1, 50); d2 = s.dump('k')
                if hit_log is not None: hit_log.append((s.t, ln, b, before, segv(d2), d2))
                d = d2
                break
    return d

def check(src):
    s0, err = Sim.build(src, 'e3b')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []; new = lambda: Sim(exe)

    # ---------- S1：開機 ----------
    s = new(); s.vr(0); s.wait(300); b0 = s.dump('boot0')
    res.append(('P1 開機上方有 piano_logo 圖（相符 %d%%）' % int(bitmap_match(b0, 'piano_logo') * 100), bitmap_match(b0, 'piano_logo') >= 0.9))
    res.append(('P1 第 2 行 Piano Hero、第 3 行 Speed', ink(b0, 0, 32, 127, 47) > 30 and ink(b0, 0, 48, 127, 63) > 20 and b0['seg'] == '____' and b0['led'] == '0000'))
    s.vr(4095); s.wait(100); b5 = s.dump('boot5'); s.vr(2048); s.wait(100); b3 = s.dump('boot3'); s.vr(0); s.wait(100); b0b = s.dump('boot0b')
    hs = [h(x, 0, 48, 127, 63) for x in (b0, b3, b5)]
    res.append(('P1 Speed 隨 VR1 即時改變', len(set(hs)) == 3 and h(b0b, 0, 48, 127, 63) == hs[0]))
    s.key(1); s.wait(100); k1 = s.dump('k1')
    s.vr(2048); s.wait(50); s.key(9); s.wait(100); st = s.dump('start')
    res.append(('P1 按 9 開始遊戲（其他鍵不會開始）', bitmap_match(k1, 'piano_logo') >= 0.9 and bitmap_match(st, 'piano_logo') < 0.5))
    res.append(('P2 判定線 y=56、左上 Combo 小字', hrun(st, 56) >= 120 and ink(st, 0, 0, 60, 7) > 10 and ink(st, 0, 8, 127, 55) == 0))
    res.append(('P2 七段分數 0、LED 1111（七段 %s LED %s）' % (st['seg'], st['led']), st['seg'] == '___0' and st['led'] == '1111'))
    hud0 = h(st, 0, 0, 90, 7)
    # 音符產生與掉落（難度 3 → 每 30 ms 1 格）
    s.wait(850); n1 = s.dump('n1'); N1 = notes(n1)
    s.wait(600); n2 = s.dump('n2'); N2 = notes(n2)
    first = N1[0] if len(N1) == 1 else None
    moved = None
    if first:
        same = [n for n in N2 if n[0] == first[0]]
        if same: moved = max(n[1] for n in same) - first[1]
    res.append(('P2 0.8 秒產生音符、從 y=8 往下掉（第一個音符 %s、0.6 秒掉 %s 格）' % (first, moved), first is not None and first[1] <= 20 and moved is not None and 17 <= moved <= 23))
    lanes = set(); cnt = 0; seen = set()
    for i in range(10):
        s.wait(800); d = s.dump('l')
        for n in notes(d): lanes.add(n[0])
    res.append(('P2 音符出現在隨機軌道（%d 條不同軌道）' % len(lanes), len(lanes) >= 3))
    s.close()
    s = new(); s.vr(4095); s.wait(100); s.key(9); s.wait(830); a = notes(s.dump('f1')); s.wait(300); b = notes(s.dump('f2'))
    mv = (max(n[1] for n in b if n[0] == a[0][0]) - a[0][1]) if a and any(n[0] == a[0][0] for n in b) else None
    res.append(('P2 難度 5 掉落較快（0.3 秒掉 %s 格，應約 30）' % mv, mv is not None and 26 <= mv <= 33))
    s.close()

    # ---------- S2：按鍵發聲、打中、漏拍 ----------
    s = new(); s.vr(2048); s.wait(100); s.key(9); s.wait(100)
    s.press(3); s.wait(200); k = s.dump('hold', lcd=False); s.release(); s.wait(60); r = s.dump('rel', lcd=False)
    res.append(('P3 按住 3 發出 Mi 659Hz、放開停止（按住 %d、放開 %d）' % (k['pwm'], r['pwm']), near(k['pwm'], 659, 15) and r['pwm'] == 0))
    hits = []
    d = play(s, 4000, (52, 54), stop_fn=lambda d: segv(d) not in (None, 0), hit_log=hits)
    ok_hit = bool(hits) and hits[0][4] == 10 and not any(n[0] == hits[0][1] and n[2] >= 50 for n in notes(hits[0][5]))
    res.append(('P3 音符到判定區按下：消失、+10 分（%s）' % ([(x[1], x[2], x[3], x[4]) for x in hits[:1]],), ok_hit))
    hud1 = h(hits[0][5], 0, 0, 90, 7) if hits else None
    res.append(('P3 Combo 數字更新', hud1 is not None and hud1 != hud0))
    # 漏拍：之後都不按
    t0 = s.t; m = None
    for i in range(80):
        s.wait(50); m = s.dump('m')
        if m['led'] != '1111': break
    s.wait(30); m = s.dump('m2')
    res.append(('P4 漏拍 HP-1、LED 從右邊熄（%s）' % m['led'], m['led'] == '1110'))
    res.append(('P4 漏拍 Combo 歸 0', h(m, 0, 0, 90, 7) == hud0))
    s.close()

    # ---------- S3：Fever、Perfect、結算 ----------
    s = new(); s.vr(2048); s.wait(100); s.key(9); s.wait(100)
    hits = []
    d = play(s, 30000, (52, 54), stop_fn=lambda d: d['rgb'][1] == 1, hit_log=hits)
    fev = d['rgb'] == (0, 1, 0) or (d['rgb'][1] == 1)
    res.append(('P5 連續 10 次打中進入 Fever：綠燈亮、右上 FEVER（打中 %d 次）' % len(hits), fev and ink(d, 95, 0, 127, 7) > 8 and len(hits) == 10))
    h2 = []
    play(s, 3000, (52, 54), stop_fn=lambda dd: len(h2) >= 1, hit_log=h2)
    gain = (h2[0][4] - h2[0][3]) if h2 and h2[0][3] is not None and h2[0][4] is not None else None
    res.append(('P5 Fever 中打中 +20（%s）' % gain, gain == 20))
    s.wait(max(100, 5300 - (s.t - d['t']))); f = s.dump('fever_end')
    res.append(('P5 Fever 5 秒後結束（綠燈 %s）' % (f['rgb'],), f['rgb'][1] == 0 and ink(f, 95, 0, 127, 7) == 0))
    s.close()
    s = new(); s.vr(2048); s.wait(100); s.key(9); s.wait(100)
    h3 = []
    play(s, 4000, (55, 56), stop_fn=lambda dd: len(h3) >= 1, hit_log=h3)
    gain = (h3[0][4] - h3[0][3]) if h3 and h3[0][3] is not None and h3[0][4] is not None else None
    res.append(('EX 判定線上打中 Perfect +20（%s）' % gain, gain == 20))
    s.close()
    s = new(); s.vr(2048); s.wait(100); s.key(9); s.wait(100)
    endd = play(s, 40000, (52, 54), stop_fn=lambda dd: hrun(dd, 56) < 100 and ink(dd, 0, 16, 127, 31) > 30)
    ok_end = endd is not None and hrun(endd, 56) < 100 and ink(endd, 0, 16, 127, 31) > 30
    res.append(('P6 30 個音符結束顯示 Result、分數、最高連擊', ok_end and ink(endd, 0, 48, 127, 54) > 15 and ink(endd, 0, 56, 127, 63) > 15))
    if ok_end:
        s.wait(1500)
        mel = [v for t, k2, v in s.events if k2 in ('PWM', 'TONE') and t >= endd['t'] - 500 and v]
        res.append(('P6 結算播放勝利音樂', has_freq([(0, 0, v) for v in mel], 1046) and sum(1 for f in (523, 659, 784) if has_freq([(0, 0, v) for v in mel], f)) >= 2))
        seg_end = endd['seg']; e2 = s.dump('e2', lcd=False)
        res.append(('P6 七段停在最後分數（%s）' % seg_end, segv(endd) not in (None, 0) and e2['seg'] == seg_end))
    else:
        res.append(('P6 結算播放勝利音樂', False)); res.append(('P6 七段停在最後分數', False))
    s.close()
    s = new(); s.vr(4095); s.wait(100); s.key(9); fl = None
    for i in range(200):
        s.wait(100); fl = s.dump('fl')
        if fl['led'] == '0000': s.wait(100); fl = s.dump('fl2'); break
    res.append(('P6 HP 歸 0 顯示 Failed、分數、最高連擊', fl is not None and fl['led'] == '0000' and hrun(fl, 56) < 100 and ink(fl, 0, 16, 127, 31) > 30 and ink(fl, 0, 48, 127, 63) > 30))
    s.key(9); s.wait(200); bk = s.dump('back')
    res.append(('P6 結算後按 9 回開機畫面', bitmap_match(bk, 'piano_logo') >= 0.9))
    s.close()
    return res

def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'

SAY = [
    ('P1 開機上方有 piano_logo', '開機畫面上方沒有正確顯示 128×24 的 piano_logo 圖（要畫在 (0,0)）'),
    ('P1 第 2 行 Piano Hero', '開機畫面第 2 行要 "Piano Hero"、第 3 行 "Speed:n"，七段和 LED 全暗'),
    ('P1 Speed 隨 VR1', '開機畫面第 3 行的 "Speed:n" 要跟著 VR1 即時改變：n = vr_map(1,5)，每次畫面更新都重讀'),
    ('P1 按 9 開始遊戲', '開機時只有按 9 才開始遊戲，開始後要清掉開機畫面並畫出 y=56 判定線'),
    ('P2 判定線', '遊戲畫面要在 y=56 畫判定線（x 0～127），左上 (0,0) 用 5×7 小字 "Combo:0"，開始時畫面中間不要有東西'),
    ('P2 七段分數 0', '遊戲開始七段要顯示 0（靠右）、LED 1111（{v}）'),
    ('P2 0.8 秒產生音符', '音符要每 800 ms 產生一個，16×4 實心、從 y=8 出現，難度 3 時每 30 ms 往下 1 格（{v}）'),
    ('P2 音符出現在隨機軌道', '音符的軌道要用 rand()%7 隨機（{v}）'),
    ('P2 難度 5 掉落較快', '掉落速度要依難度：每 (60-10×難度) ms 往下 1 格，難度 5 是每 10 ms（{v}）'),
    ('P3 按住 3 發出', '按住按鍵要用 PWM 發出音階（3 = Mi 659 Hz），放開要 pwm_off()（{v}）'),
    ('P3 音符到判定區按下', '音符底部（y+3）在 52～60 時按對應的鍵，音符要消失、分數 +10（{v}）'),
    ('P3 Combo 數字更新', '打中後左上的 "Combo:" 數字要 +1'),
    ('P4 漏拍 HP-1', '音符掉過判定區（上緣 y>60）沒打中要 HP-1，LED 從右邊熄一顆（{v}）'),
    ('P4 漏拍 Combo 歸 0', '漏拍時 Combo 要歸 0（左上顯示 "Combo:0"）'),
    ('P5 連續 10 次打中進入 Fever', 'Combo 到 10 要進入 Fever：rgb_led(0,1,0) 綠燈亮、(98,0) 小字 "FEVER"（{v}）'),
    ('P5 Fever 中打中 +20', 'Fever 中打中分數要 2 倍（一般 +20）（{v}）'),
    ('P5 Fever 5 秒後結束', 'Fever 5 秒後要結束：綠燈關、"FEVER" 消失（{v}）'),
    ('EX 判定線上打中 Perfect', '音符底部在 55～57 時打中算 Perfect，分數 +20（{v}）'),
    ('P6 30 個音符結束', '30 個音符都結束要清空畫面，第 1 行大字 "Result"，(0,48) 小字 "Score:分數"、(0,56) "MaxCombo:最高連擊"'),
    ('P6 結算播放勝利音樂', '"Result" 時要用 melody_play 播 523、659、784、1046 Hz'),
    ('P6 七段停在最後分數', '結算後七段要停在最後分數（{v}）'),
    ('P6 HP 歸 0 顯示 Failed', 'HP 歸 0 要清空畫面，第 1 行大字 "Failed"，下面兩行小字分數和最高連擊，LED 0000'),
    ('P6 結算後按 9', '結算畫面按 9 要回到開機畫面'),
]

if __name__ == '__main__':
    r = check(sys.argv[1])
    if r is None: sys.exit(1)
    pts = {}
    for n, ok in r:
        print(('PASS ' if ok else 'FAIL ') + n)
        st = stage_of(n); pts.setdefault(st, True); pts[st] = pts[st] and ok
    print(' '.join('%s=%d' % (k, POINTS[k] if pts.get(k) else 0) for k in POINTS), 'total=%d/100' % sum(POINTS[k] for k, v in pts.items() if v and k in POINTS))
