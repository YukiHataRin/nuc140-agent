#!/usr/bin/env python3
"""第三次上機考模擬題 J【Hue Master】PC 模擬自動驗收：python3 exam3j_check.py answer.c"""
import sys, os, colorsys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink

POINTS = {'A1': 10, 'A2': 15, 'A3': 20, 'A4': 20, 'A5': 15, 'A6': 10, 'EX': 10}


def rgbev(s, t0=0, t1=1 << 40):
    out = []
    for t, k, v in s.events:
        if k == 'RGBPWM' and t0 <= t < t1:
            out.append((t, None if v == 'off' else tuple(int(x) for x in v.split(','))))
    return out


def hue(c):
    if not c or max(c) < 20: return None
    h, sat, val = colorsys.rgb_to_hsv(c[0] / 255, c[1] / 255, c[2] / 255)
    return round(h * 360) % 360


def hdiff(a, b): d = abs(a - b) % 360; return 360 - d if d > 180 else d
def tones(s, t0, t1): return [v for t, k, v in s.events if k in ('PWM', 'TONE') and t0 <= t < t1 and v]
def line(d, i): return ink(d, 0, i * 16, 127, i * 16 + 15)
def vr_for(h): return min(4095, int(round((h % 360) * 4096 / 360)) + 5)


def watch_target(s, t_start):
    """t_start 之後 2 秒內最亮那一筆的色相、亮度最大／最小"""
    allev = rgbev(s, 0, t_start + 1900)
    before = [e for e in allev if e[0] < t_start + 100]
    ev = [(t, c) for t, c in allev if t >= t_start + 100 and c] + ([(t_start, before[-1][1])] if before and before[-1][1] else [])
    if not ev: return None, 0, 0
    br = [max(c) for t, c in ev]
    best = max(ev, key=lambda e: max(e[1]))
    return hue(best[1]), max(br), min(br)


def play_round(s, offset, press=True):
    """一回合：等目標→設 VR（目標＋offset）→按 5 或等自動鎖定；回傳資訊"""
    t0 = s.t; s.wait(2100); tg, bmax, bmin = watch_target(s, t0)
    s.wait(450)
    info = {'target': tg, 'bmax': bmax, 'bmin': bmin, 'dark': None}
    dark = [c for t, c in rgbev(s, t0 + 2150, t0 + 2450)]
    info['dark'] = all((c is None or max(c) < 20) for c in dark)
    s.vr(vr_for((tg or 0) + offset)); s.wait(200); a1 = s.dump('a1')
    ev = [c for t, c in rgbev(s, t0 + 2450, s.t + 1)]
    info['adj_hue'] = hue(ev[-1]) if ev else None
    info['seg_adj'] = a1['seg']; info['led'] = a1['led']; info['adj_line1'] = line(a1, 1)
    if press:
        s.wait(900); info['seg_adj2'] = s.dump('a2')['seg']; t_l = s.t; s.key(5, 30)
    else:
        s.wait(t0 + 2500 + 5000 - s.t + 100); t_l = t0 + 2500 + 5000
        info['last_beeps'] = [v for v in tones(s, t0 + 2500 + 3900, t_l + 50) if v == 2000]
    s.wait(150); sh = s.dump('sh')
    info['show'] = sh; info['lock_tones'] = [v for v in tones(s, t_l - 150, t_l + 500) if v != 2000]
    s.wait(max(0, t_l + (1530 if press else 1500) - s.t))
    return info


def check(src):
    s0, err = Sim.build(src, 'e3j')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []
    s = Sim(exe); s.vr(0); s.wait(300); t0d = s.dump('t0')
    s.vr(1365); s.wait(80); s.vr(2731); s.wait(80); s.vr(0); s.wait(80)
    hs = [hue(c) for t, c in rgbev(s) if c]
    res.append(('A1 開機畫面名稱、RGB LED 隨 VR1 改變顏色（第 0 行 %d 點；看到的色相 %s）' % (line(t0d, 0), sorted(set(h for h in hs if h is not None))),
                line(t0d, 0) > 30 and any(h is not None and hdiff(h, 0) <= 10 for h in hs) and any(h is not None and hdiff(h, 120) <= 10 for h in hs) and any(h is not None and hdiff(h, 240) <= 10 for h in hs)))
    res.append(('A1 七段顯示最高分，沒有紀錄是 0（%s）' % t0d['seg'], t0d['seg'] == '___0'))
    s.key(5, 30)
    r1 = play_round(s, 0, True)
    r2 = play_round(s, 40, True)
    r3 = play_round(s, 100, False)
    r4 = play_round(s, -20, True)
    s.wait(200); ov = s.dump('ov')
    rs = [r1, r2, r3, r4]
    tg_ok = all(r['target'] is not None and min(hdiff(r['target'], h) for h in (0, 60, 120, 180, 240, 300)) <= 8 for r in rs)
    res.append(('A2 每回合先顯示 2 秒目標顏色（六色之一）、熄滅 0.5 秒、再跟著 VR1（目標 %s、熄滅 %s、調色時色相跟 VR1 %s）' % ([r['target'] for r in rs], [r['dark'] for r in rs], [r['adj_hue'] for r in rs]),
                tg_ok and all(r['dark'] for r in rs) and all(r['adj_hue'] is not None for r in rs) and r1['adj_line1'] > 20))
    res.append(('A3 調色時七段倒數剩下秒數（剛開始 %s、約 1.3 秒後 %s，應 5→4）' % (r1['seg_adj'], r1.get('seg_adj2')), r1['seg_adj'] == '___5' and r1.get('seg_adj2') == '___4'))
    segs = [r['show']['seg'] for r in rs]
    res.append(('A3 依差距計分（差 0/40/100（不按自動鎖定）/20 → 3+1+0+2；顯示時七段累計 %s，應 3、4、4、6）' % segs, segs == ['___3', '___4', '___4', '___6']))
    res.append(('A4 鎖定後顯示差距與得分（第 1、2 行 %d/%d 點）' % (line(r2['show'], 1), line(r2['show'], 2)), line(r2['show'], 1) > 20 and line(r2['show'], 2) > 8))
    res.append(('A4 LED 亮的顆數＝剩下回合數（%s，應 1111、1110、1100、1000）' % [r['led'] for r in rs], [r['led'] for r in rs] == ['1111', '1110', '1100', '1000']))
    res.append(('A5 4 回合後結算畫面總分 6（第 0 行 %d 點、七段 %s、LED %s）' % (line(ov, 0), ov['seg'], ov['led']), line(ov, 0) > 30 and line(ov, 2) > 20 and ov['seg'] == '___6' and ov['led'] == '0000'))
    s.key(5, 30); s.wait(200); b1 = s.dump('b1'); s.cmd('reboot'); s.wait(300); b2 = s.dump('b2')
    s.key(5, 30)
    for off in (180, 180, 180, 180): play_round(s, off, True)
    s.wait(200); s.key(5, 30); s.wait(200); b3 = s.dump('b3')
    res.append(('A5 結算按 5 回開機、最高分存 EEPROM（回開機 %s、重開機 %s、0 分那局後 %s，都應 6）' % (b1['seg'], b2['seg'], b3['seg']), b1['seg'] == b2['seg'] == b3['seg'] == '___6' and line(b1, 0) > 30))
    lt = [r['lock_tones'][:1] for r in rs]
    res.append(('A6 鎖定音效依得分（%s，應 [1568] [784] [262] [1047]）' % lt, lt == [[1568], [784], [262], [1047]]))
    res.append(('A6 最後 1 秒每 0.2 秒嗶一聲（自動鎖定那回合 %d 聲）' % len(r3.get('last_beeps', [])), 4 <= len(r3.get('last_beeps', [])) <= 6))
    res.append(('EX 目標顏色呼吸燈：由暗變亮再變暗（亮度最小 %s、最大 %s）' % ([r['bmin'] for r in rs], [r['bmax'] for r in rs]), all(r['bmin'] <= 60 and r['bmax'] >= 200 for r in rs)))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


SAY = [
    ('A1 開機畫面名稱', '開機畫面轉 VR1 時，RGB LED 要跟著變色：最左紅色、約 1/3 綠色、約 2/3 藍色（VR1 一圈＝色相一圈）。看到的情況：{v}'),
    ('A1 七段顯示最高分', '第一次開機七段要顯示 0（最高分）。看到的情況：{v}'),
    ('A2 每回合先顯示', '按 5 開始後：RGB LED 先顯示目標顏色 2 秒（紅黃綠青藍紫其中一種），然後熄滅 0.5 秒，再變成跟著 VR1 的顏色；調色時第 1 行 "Turn & Press 5"。看到的情況：{v}'),
    ('A3 調色時七段倒數', '進入調色時七段要從 5 開始倒數，約 1.3 秒後應該是 4。看到的情況：{v}'),
    ('A3 依差距計分', '測試：第 1 回合轉到和目標一樣按 5（3 分）、第 2 回合差 40 度按 5（1 分）、第 3 回合差 100 度不按等自動鎖定（0 分）、第 4 回合差 20 度按 5（2 分），每回合顯示結果時七段應該是累計分數 3、4、4、6。看到的情況：{v}'),
    ('A4 鎖定後顯示', '鎖定後第 1 行要顯示 "Diff:差距"、第 2 行 "+得分"，持續 1.5 秒。看到的情況：{v}'),
    ('A4 LED 亮的顆數', '4 顆 LED 亮的顆數要等於剩下幾回合（第 1 回合 4 顆、第 2 回合 3 顆…，從右邊熄滅）。看到的情況：{v}'),
    ('A5 4 回合後', '第 4 回合結束後要出現結算畫面（第 0 行 Game Over、第 2 行 Total）、七段顯示總分、LED 全暗。看到的情況：{v}'),
    ('A5 結算按 5', '結算按 5 要回開機畫面，七段顯示最高分；重新開機後還是同一個最高分；之後分數比較低的局不能把它蓋掉。看到的情況：{v}'),
    ('A6 鎖定音效', '鎖定時的音效：3 分 1568Hz、2 分 1047Hz、1 分 784Hz、0 分 262Hz。看到的情況：{v}'),
    ('A6 最後 1 秒', '調色最後 1 秒要每 0.2 秒嗶一聲（2000Hz）。看到的情況：{v}'),
    ('EX 目標顏色呼吸燈', '顯示目標顏色的 2 秒內，RGB LED 要從很暗慢慢變亮再慢慢變暗（同一個顏色）。看到的情況：{v}'),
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
