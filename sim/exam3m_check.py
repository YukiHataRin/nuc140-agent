#!/usr/bin/env python3
"""Codex 模擬題 M【Beacon Rescue 信標搜救】驗收（模擬器扮演助教板／終端機）：python3 exam3m_check.py answer.c"""
import sys, os, colorsys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, region, px

POINTS = {'P1': 10, 'P2': 15, 'P3': 15, 'P4': 20, 'P5': 20, 'P6': 10, 'EX': 10}


def tx(s): return ''.join(v for t, k, v in s.events if k == 'UART')
def line(d, i): return ink(d, 0, i * 16, 127, i * 16 + 15)
def until(s, t):
    if t > s.t: s.wait(t - s.t)


def bar(d):
    xs = [x for x in range(128) if px(d, x, 47)]
    return (min(xs), max(xs), len(xs)) if xs else None


def probe(d):
    xs = [x for x in range(128) if px(d, x, 53)]
    return (min(xs) + max(xs)) // 2 if xs else None


def cross(d, x):
    return x is not None and all(px(d, x, y) for y in range(37, 42)) and all(px(d, xx, 39) for xx in range(max(0, x - 2), min(127, x + 2) + 1))


def any_cross(d):
    return any(all(px(d, x, y) for y in range(37, 42)) for x in range(6, 122))


def rgb_ev(s, t0=0, t1=1 << 40):
    out = []
    for t, k, v in s.events:
        if k == 'RGBPWM' and t0 <= t < t1:
            out.append((t, (0, 0, 0) if v == 'off' else tuple(int(x) for x in v.split(','))))
    return out


def rgb_at(s, t):
    last = (0, 0, 0)
    for tt, c in rgb_ev(s):
        if tt <= t: last = c
    return last


def hue(c):
    if max(c) < 15: return None
    h, sa, v = colorsys.rgb_to_hsv(c[0] / 255, c[1] / 255, c[2] / 255)
    return round(h * 360) % 360


def is_hue(c, lo, hi):
    h = hue(c)
    if h is None: return False
    return lo <= h <= hi if lo <= hi else (h >= lo or h <= hi)


def press_n(s, k, n):
    for i in range(n): s.key(k, 30); s.wait(20)


def start(exe, vr=0):
    s = Sim(exe); s.vr(vr); s.wait(300); ts = s.t; s.pb15(); s.wait(60); return s, ts


def scan(s):
    n0 = len(tx(s)); s.pb15(); s.wait(60); return tx(s)[n0:]


def check(src):
    s0, err = Sim.build(src, 'e3m')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []

    # ---------- P1、P2
    s = Sim(exe); s.vr(0); s.wait(300); b0 = s.dump('b0'); rgb0 = rgb_at(s, s.t)
    ts = s.t; s.pb15(); s.wait(80); g = s.dump('g')
    res.append(('P1 開機 "Beacon Rescue"／"PB15 TO START"、七段 ----、LED 與 RGB 全暗（%d/%d 點、七段 %s、LED %s、RGB %s）' % (line(b0, 0), line(b0, 2), b0['seg'], b0['led'], rgb0),
                line(b0, 0) > 30 and line(b0, 2) > 30 and b0['seg'] == '----' and b0['led'] == '0000' and max(rgb0) < 15))
    res.append(('P1 按 PB15 開始：七段 0240、探頭中心 x=64、掃描條、上下界線（七段 %s、探頭 %s、掃描條 %s）' % (g['seg'], probe(g), bar(g)),
                g['seg'] in ('0240', '0239') and probe(g) == 64 and bar(g) == (58, 70, 13) and sum(1 for x in range(8, 120) if px(g, x, 18)) >= 100 and sum(1 for x in range(8, 120) if px(g, x, 57)) >= 100))
    press_n(s, 6, 3); p1 = probe(s.dump('p1')); press_n(s, 6, 20); p2 = probe(s.dump('p2')); press_n(s, 4, 40); p3 = probe(s.dump('p3'))
    res.append(('P2 按 4/6 每次移 4 格、停在 x=8～119（右 3 次 %s 應 76；到右邊界 %s 應 119；到左邊界 %s 應 8）' % (p1, p2, p3), p1 == 76 and p2 == 119 and p3 == 8))
    press_n(s, 6, 14)                                    # 回到 x=64
    bars = []
    for v in (1023, 1024, 3071, 3072):
        s.vr(v); s.wait(60); bars.append(bar(s.dump('r')))
    res.append(('P2 VR1 三段半徑 6/12/20、掃描條含中心和兩端（VR 1023/1024/3071/3072 → %s）' % bars,
                [b[2] if b else None for b in bars] == [13, 25, 25, 41]))
    s.close()

    # ---------- P3 遮蔽
    s, ts = start(exe, 0); s.wait(500)
    tS = s.t; s.key(8, 30); s.wait(60); h1 = s.dump('h1')
    press_n(s, 6, 2); s.vr(4095); s.wait(60); h2 = s.dump('h2')
    n0 = len(tx(s)); s.pb15(); s.key(8, 30); s.wait(60); shade_tx = tx(s)[n0:]
    until(s, tS + 600); s.raw_out('uart T1070'); s.wait(60); h3 = s.dump('h3'); quiet = tx(s)[n0:]
    until(s, tS + 1500); h4 = s.dump('h4')
    until(s, tS + 1750); h5 = s.dump('h5')
    res.append(('P3 按 8 遮蔽 1.6 秒：顯示 SHADE、時間／探頭／半徑凍結、按鍵無效（七段 %s→%s、探頭 %s→%s、掃描條 %s→%s、PB15 送出 %r）' % (h1['seg'], h4['seg'], probe(h1), probe(h4), bar(h1), bar(h4), shade_tx),
                h1['seg'] == h4['seg'] and probe(h1) == probe(h4) == 64 and bar(h1) == bar(h4) == (58, 70, 13) and shade_tx == '' and line(h1, 0) > 10))
    res.append(('P3 遮蔽中收得到信標、解除後時間續走、半徑依 VR1 更新（遮蔽中十字 %s、解除後七段 %s、掃描條 %s 應半徑 20）' % (cross(h3, 70), h5['seg'], bar(h5)),
                cross(h3, 70) and quiet == '' and h5['seg'] != h4['seg'] and bar(h5) is not None and bar(h5)[2] == 41))
    r_sc = scan(s)
    res.append(('P4 遮蔽後掃描成功回 "R11"（%r）' % r_sc, r_sc == 'R11'))
    s.close()

    # ---------- P4 判定、冷卻，P5 RGB
    s = Sim(exe); s.vr(0); s.wait(300); s.raw_out('uart T1070'); s.wait(80); s.pb15(); s.wait(120); nob = s.dump('nb'); s.close()
    s, ts = start(exe, 0)
    until(s, ts + 400); none = scan(s)
    until(s, ts + 500); s.raw_out('uart T1071'); s.wait(80); c1 = s.dump('c1')
    s.raw_out('uart T2050'); s.wait(60); c1b = s.dump('c1b')
    tF = s.t; r1 = scan(s); s.wait(60); f1 = s.dump('f1')
    s.wait(150); r2 = scan(s); s.key(8, 30); s.wait(60); cd = s.dump('cd')
    orange = [rgb_at(s, t) for t in (tF + 150, tF + 450)]
    until(s, tF + 760); r3 = scan(s)
    res.append(('P4 收 "T1071" 顯示十字、前一個沒找到前不收下一個、沒信標按 PB15 不掃描（十字 %s、送 T2050 後只有 x=71 %s、沒信標時送出 %r）' % (cross(c1, 71), cross(c1b, 71) and not cross(c1b, 50), none),
                cross(c1, 71) and cross(c1b, 71) and not cross(c1b, 50) and none == ''))
    res.append(('P4 掃描條外失敗回 "R10"、信標留著、700ms 冷卻不能再掃描也不能遮蔽（%r、十字 %s、冷卻中 %r、按 8 後第 0 行 %d 點、700ms 後 %r）' % (r1, cross(f1, 71), r2, line(cd, 0), r3),
                r1 == 'R10' and cross(f1, 71) and r2 == '' and r3 == 'R10'))
    res.append(('P5 掃描失敗後 700ms 顯示固定亮度的橙色（%s）' % orange, all(is_hue(c, 15, 50) for c in orange) and orange[0] == orange[1]))
    # 成功
    s.wait(800); press_n(s, 6, 2); s.wait(100); r4 = scan(s); s.wait(60); sc = s.dump('sc')   # 冷卻中能不能移動題目不要求，等冷卻過了再移
    res.append(('P4 中心在掃描條內（含端點）成功回 "R11"、清除信標、LED 從左邊亮（探頭 72 半徑 6 掃 x=71 → %r、十字清除 %s、LED %s）' % (r4, not any_cross(sc), sc['led']),
                r4 == 'R11' and not any_cross(sc) and sc['led'] == '1000'))
    s.close()
    res.append(('P4 待機時不受理信標（開始後沒有十字 %s）' % (not any_cross(nob)), not any_cross(nob)))

    # 呼吸燈
    s, ts = start(exe, 0)
    s.wait(1700)
    ev = [c for t, c in rgb_ev(s, ts) if max(c) > 0]
    t0 = next((t for t, c in rgb_ev(s, ts) if max(c) > 0), ts)
    samp = [rgb_at(s, t0 + k * 25) for k in range(64)]
    bri = [max(c) for c in samp]
    blue = all(is_hue(c, 220, 260) for c in samp if max(c) >= 15)
    lo1, hi, lo2 = (max(ev[0]) if ev else 999), max(bri[12:20]), min(bri[28:36])
    res.append(('P5 任務中藍色呼吸：0.8 秒一個循環、25%%→100%%→25%%（藍色 %s；開始 %d、約 0.4 秒 %d、約 0.8 秒 %d）' % (blue, lo1, hi, lo2),
                blue and lo1 <= 100 and hi >= 230 and lo2 <= 110 and min(bri) >= 40))
    tS = s.t; s.key(8, 30); s.wait(1000); sh = [rgb_at(s, tS + 80 + k * 60) for k in range(15)]
    purple = all(is_hue(c, 270, 320) for c in sh if max(c) >= 15) and max(max(c) for c in sh) - min(max(c) for c in sh) > 60
    res.append(('P5 遮蔽時改紫色並繼續呼吸（%s）' % sh[::3], purple))
    s.close()

    # ---------- P6 結算、EEPROM；EX 邊界
    def mission(delay1):
        s, ts = start(exe, 0)
        until(s, ts + delay1); s.raw_out('uart T1064'); s.wait(150); a = scan(s)
        s.wait(100); s.raw_out('uart T2064'); s.wait(150); b = scan(s)
        s.wait(100); s.raw_out('uart T3064'); s.wait(150); c = scan(s); s.wait(150)
        return s, a + b + c
    s, rs = mission(500); w = s.dump('w'); rgbw = rgb_at(s, s.t)
    best = w['seg']
    s.pb15(); s.wait(150); bb = s.dump('bb')['seg']; s.cmd('reboot'); s.wait(300); rb = s.dump('rb')['seg']; s.close()
    res.append(('P6 找到 3 個：RESCUED、Found:3、綠燈、七段停住，紀錄存 EEPROM（回傳 %r、第 0/2 行 %d/%d 點、RGB %s、七段 %s、回開機 %s、重開機 %s）' % (rs, line(w, 0), line(w, 2), rgbw, best, bb, rb),
                rs == 'R11R21R31' and line(w, 0) > 30 and line(w, 2) > 20 and is_hue(rgbw, 100, 140) and best == bb == rb and best not in ('----', '0240')))
    s, ts = start(exe, 0); s.wait(24300); to = s.dump('to'); rgbt = rgb_at(s, s.t)
    s.pb15(); s.wait(150); tb = s.dump('tb')['seg']; s.close()
    res.append(('P6 時間用完：TIME OUT、七段 0000、紅燈、失敗不改紀錄（第 0 行 %d 點、七段 %s、RGB %s；新機開機 %s 應 ----）' % (line(to, 0), to['seg'], rgbt, tb),
                line(to, 0) > 30 and to['seg'] == '0000' and is_hue(rgbt, 340, 20) and tb == '----'))
    s, ts = start(exe, 4095); press_n(s, 4, 16); e = s.dump('e'); bE = bar(e)
    wrap = any(px(e, x, 47) for x in range(100, 128))
    s.raw_out('uart T1008'); s.wait(80); rE = scan(s)
    res.append(('EX 掃描條超出範圍只畫 x=8~119 內、不繞到另一邊；信標在 x=8 也找得到（探頭 %s、掃描條 %s、右邊有沒有繞過去 %s、掃 x=8 → %r）' % (probe(e), bE, wrap, rE),
                probe(e) == 8 and bE is not None and bE[0] == 8 and bE[1] == 28 and not wrap and rE == 'R11'))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


SAY = [
    ('P1 開機', '開機畫面：第 0 行 "Beacon Rescue"、第 2 行 "PB15 TO START"，七段 "----"，紅 LED 和 RGB 全暗。看到的情況：{v}'),
    ('P1 按 PB15 開始', '按 PB15 開始：七段 "0240"（24.0 秒），探頭中心 x=64（y=52~54 的 3×3），掃描條 y=46~48，y=18 和 y=57 各一條界線（x=8~119）。看到的情況：{v}'),
    ('P2 按 4/6', '按 4／6 探頭中心每次移 4 格，最左 x=8、最右 x=119，超過停在邊界。看到的情況：{v}'),
    ('P2 VR1 三段半徑', 'VR1 0~1023 半徑 6、1024~3071 半徑 12、3072~4095 半徑 20；掃描條含中心和兩端（寬 = 2×半徑+1）。看到的情況：{v}'),
    ('P3 按 8 遮蔽', '按 8 遮蔽 1.6 秒：顯示 "SHADE"，時間、探頭、半徑都凍結，按 4/6、PB15、8 都沒作用。看到的情況：{v}'),
    ('P3 遮蔽中收得到', '遮蔽中仍要收 UART 信標（十字出現、不回傳）；解除後時間從原本的剩餘時間續走、半徑依當下 VR1 更新。看到的情況：{v}'),
    ('P4 遮蔽後掃描', '遮蔽結束後掃描成功要回 3 byte "R11"。看到的情況：{v}'),
    ('P4 收 "T1071"', '收到 5 byte "T"＋編號＋x 三位的信標要在 (x,39) 畫 5×5 十字；前一個還沒找到時收到下一個不受理；沒有信標時按 PB15 不掃描、不回傳。看到的情況：{v}'),
    ('P4 掃描條外失敗', '信標中心不在掃描條內：回 "R"＋編號＋"0"，信標留著；之後 700ms 內按 PB15 不能再掃描、按 8 不能遮蔽。看到的情況：{v}'),
    ('P5 掃描失敗後', '掃描失敗後 700ms RGB 顯示固定亮度的橙色。看到的情況：{v}'),
    ('P4 中心在掃描條內', '信標中心在掃描條內（含兩端）：回 "R"＋編號＋"1"、清掉十字、紅 LED 從左邊多亮一顆。看到的情況：{v}'),
    ('P4 待機時不受理', '待機（還沒按 PB15）時收到的信標不能顯示。看到的情況：{v}'),
    ('P5 任務中藍色呼吸', '任務中 RGB 藍色呼吸：每 0.8 秒一個循環，亮度 25%→100%→25%，從 25% 開始（用 PWM 控制 RGB 亮度）。看到的情況：{v}'),
    ('P5 遮蔽時改紫色', '遮蔽時 RGB 改紫色，而且繼續呼吸（不重新開始）。看到的情況：{v}'),
    ('P6 找到 3 個', '找到 3 個：第 0 行 "RESCUED"、第 2 行 "Found:3"、RGB 綠色、七段停在剩餘時間；成功且剩餘時間比紀錄多才存 EEPROM，回開機和重新開機都顯示。看到的情況：{v}'),
    ('P6 時間用完', '24 秒用完：第 0 行 "TIME OUT"、七段 "0000"、RGB 紅色；失敗不能寫入紀錄。看到的情況：{v}'),
    ('EX 掃描條超出', '探頭在 x=8、半徑 20 時，掃描條只畫 x=8~28，不能繞到右邊；信標在 x=8 也要找得到。看到的情況：{v}'),
]

if __name__ == '__main__':
    r = check(sys.argv[1])
    if r is None: sys.exit(1)
    pts = {}
    for n, ok in r:
        print(('PASS ' if ok else 'FAIL ') + n)
        st = stage_of(n); pts.setdefault(st, True); pts[st] = pts[st] and bool(ok)
    total = sum(POINTS[k] for k, v in pts.items() if v and k in POINTS)
    print(' '.join('%s=%d' % (k, POINTS[k] if pts.get(k) else 0) for k in POINTS), 'total=%d/100' % total)
