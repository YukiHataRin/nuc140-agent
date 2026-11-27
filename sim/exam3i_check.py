#!/usr/bin/env python3
"""第三次上機考模擬題 I【Code Duel】PC 模擬自動驗收（模擬器扮演對方板子）：python3 exam3i_check.py answer.c"""
import sys, os, itertools
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, region

POINTS = {'A1': 10, 'A2': 15, 'A3': 20, 'A4': 20, 'A5': 15, 'A6': 10, 'EX': 10}
CANDS = [''.join(p) for p in itertools.permutations('123456789', 4)]


def tx(s): return ''.join(v for t, k, v in s.events if k == 'UART')
def tones(s, t0, t1=1 << 40): return [v for t, k, v in s.events if k in ('PWM', 'TONE') and t0 <= t < t1 and v]
def line(d, i): return ink(d, 0, i * 16, 127, i * 16 + 15)
def ab(sec, g):
    a = sum(1 for i in range(4) if g[i] == sec[i]); b = sum(1 for i in range(4) if g[i] != sec[i] and g[i] in sec)
    return '%dA%dB' % (a, b)
def segnum(d):
    x = d['seg'].replace('_', '')
    return int(x) if x.isdigit() else None


def start(exe, vr=0):
    s = Sim(exe); s.vr(vr); s.wait(300); s.pb15(); s.wait(100); return s


def type_send(s, g):
    for c in g: s.key(int(c))
    s.wait(40); n0 = len(tx(s)); s.pb15(); s.wait(80); return tx(s)[n0:]


def opp(s, g):
    """對方送猜測 g，回傳板子的回覆"""
    n0 = len(tx(s)); s.raw_out('uart ' + g); s.wait(80); return tx(s)[n0:]


def check(src):
    s0, err = Sim.build(src, 'e3i')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []

    # ---- A1 開機
    s = Sim(exe); s.vr(0); s.wait(300); t0 = s.dump('t0'); s.vr(2048); s.wait(100); t1 = s.dump('t1'); s.vr(4095); s.wait(100); t2 = s.dump('t2')
    secs = []
    for v in (0, 2048, 4095):
        x = start(exe, v); secs.append(x.dump('c')['seg']); x.close()
    res.append(('A1 開機畫面名稱與回合時間，VR1 切換 10/20/30 秒（第 0 行 %d 點、第 2 行三個位置不同 %s；開始後七段 %s）' % (line(t0, 0), len({str(region(d, 0, 32, 127, 47)) for d in (t0, t1, t2)}) == 3, secs),
                line(t0, 0) > 30 and len({str(region(d, 0, 32, 127, 47)) for d in (t0, t1, t2)}) == 3 and secs == ['__10', '__20', '__30']))
    res.append(('A1 沒有紀錄時七段 "----"（%s）、LED %s' % (t0['seg'], t0['led']), t0['seg'] == '----' and t0['led'] == '0000'))
    s.vr(0); s.wait(60); s.pb15(); s.wait(100); g0 = s.dump('g0')
    res.append(('A1 按 PB15 開始遊戲（開機文字消失 %s）' % (region(g0, 0, 0, 100, 47) != region(t0, 0, 0, 100, 47)), region(g0, 0, 0, 100, 47) != region(t0, 0, 0, 100, 47) and g0['seg'] == '__10'))
    # ---- A2 密碼、輸入、送出
    sec_ink = ink(g0, 100, 0, 127, 8)
    in0 = ink(g0, 0, 48, 127, 63)
    s.key(1); s.key(1); s.key(2); s.wait(40); d1 = s.dump('d1')
    n0 = len(tx(s)); s.pb15(); s.wait(80); short = tx(s)[n0:]
    s.key(3); s.key(4); s.key(5); s.wait(40); n0 = len(tx(s)); t_s = s.t; s.pb15(); s.wait(80); out = tx(s)[n0:]; d2 = s.dump('d2')
    res.append(('A2 右上角小字顯示自己的密碼（%d 點）' % sec_ink, sec_ink > 15))
    res.append(('A2 Keypad 輸入顯示在最下面一行、重複的不加入、不足 4 位不能送（輸入 1,1,2 後 %d 點；不足送出 %r；1,1,2,3,4,5 → %r 應 "1234"；送出後清空 %s）' % (ink(d1, 0, 48, 127, 63), short, out, abs(ink(d2, 0, 48, 127, 63) - in0) <= 2),
                ink(d1, 0, 48, 127, 63) > in0 and short == '' and out == '1234' and abs(ink(d2, 0, 48, 127, 63) - in0) <= 2))
    res.append(('A6 送出猜測短嗶一聲（%s）' % sorted(set(tones(s, t_s, t_s + 100))), len(tones(s, t_s, t_s + 100)) >= 1))
    # ---- A3 倒數
    s.wait(3200); c1 = s.dump('c1')
    res.append(('A3 七段顯示這回合剩下秒數，送出後重新計時（送出後 3.2 秒七段 %s，應 7）' % c1['seg'], c1['seg'] == '___7'))
    # ---- A4 收到結果
    t_r = s.t; s.raw_out('uart 1A2B'); s.wait(80); h1 = s.dump('h1')
    res.append(('A4 收到結果時把自己猜的數字和結果顯示在畫面上（送出 "1234"、對方回 "1A2B" 後第 0 行 %d 點，應該出現 "1234 1A2B"）' % line(h1, 0), line(h1, 0) > 40))
    hz = tones(s, t_r, t_r + 150)
    type_send(s, '5678'); s.raw_out('uart 0A0B'); s.wait(80); type_send(s, '9876'); s.raw_out('uart 2A1B'); s.wait(80); h3 = s.dump('h3')
    type_send(s, '2468'); t_r2 = s.t; s.raw_out('uart 3A0B'); s.wait(80); h4 = s.dump('h4'); hz3 = tones(s, t_r2, t_r2 + 150)
    res.append(('A4 最多顯示最近 3 筆、最新在最下面（3 筆後第 2 行 %d 點；第 4 筆後往上捲 %s）' % (line(h3, 2), region(h4, 0, 0, 95, 15) == region(h3, 0, 16, 95, 31)),
                line(h3, 1) > 40 and line(h3, 2) > 40 and region(h4, 0, 0, 95, 15) == region(h3, 0, 16, 95, 31) and region(h4, 0, 0, 95, 15) != region(h3, 0, 0, 95, 15)))
    res.append(('A6 收到結果 A 越多音越高（1A → %s，應 600Hz；3A → %s，應 1000Hz）' % (sorted(set(hz)), sorted(set(hz3))), 600 in hz and 1000 in hz3))
    # ---- A3 作廢
    s.wait(200); c2 = s.dump('c2'); t_to = s.t; s.wait(10300); c3 = s.dump('c3'); to_hz = tones(s, t_to, s.t)
    res.append(('A3 時間到沒送出：作廢、提示音、重新計時（10.3 秒後七段 %s，音效 %s）' % (c3['seg'], sorted(set(to_hz))), c3['seg'] in ('__10', '___9') and len(set(to_hz) - {2000}) >= 1))
    # ---- EX 最後 5 秒
    s.wait(5400); seq = []
    t_ex = s.t
    for i in range(40): seq.append(s.dump('x', lcd=False)['seg']); s.wait(25)
    blank = sum(1 for x in seq if x == '____'); digit = sum(1 for x in seq if x.replace('_', '').isdigit())
    beeps = [t for t, k, v in s.events if k in ('PWM', 'TONE') and t >= t_ex and v]
    res.append(('EX 剩 5 秒以內七段閃爍、每秒提示音（1 秒內 暗 %d 次／亮 %d 次、提示音 %d 聲）' % (blank, digit, len(beeps)), blank >= 8 and digit >= 8 and 1 <= len(beeps) <= 3))
    # ---- A4 對方猜測 + LED，A5 失敗
    cands = list(CANDS); led_ok = True; reply_ok = True; lose = None; guesses = 0; t_l = None; seen = []
    while cands and guesses < 12:
        g = cands[0]; t_g = s.t; r = opp(s, g); guesses += 1; d = s.dump('o'); seen.append('%s→%r LED %s' % (g, r, d['led']))
        if len(r) != 4 or r[1] != 'A' or r[3] != 'B': reply_ok = False; break
        a = int(r[0])
        if a == 4: lose = d; t_l = t_g; break
        if d['led'] != ('1' * a + '0' * (4 - a)): led_ok = False
        cands = [c for c in cands if ab(c, g) == r]
    res.append(('A4 收到對方猜測回傳 "?A?B"、LED 亮的顆數＝對方猜中幾個 A（對方送出→收到的回覆：%s）' % '；'.join(seen[:3]), reply_ok and led_ok and lose is not None))
    if lose:
        s.wait(600); l2 = s.dump('l2'); lz = tones(s, t_l, s.t)
        res.append(('A5 密碼被猜中顯示失敗畫面（第 0 行 %d 點、七段 %s、LED %s）' % (line(l2, 0), l2['seg'], l2['led']), line(l2, 0) > 20 and line(l2, 2) > 20 and segnum(l2) is not None and l2['led'] == '0000'))
        res.append(('A6 失敗一聲長的低音（%s）' % sorted(set(lz)), any(v <= 300 for v in lz)))
        s.pb15(); s.wait(100); b1 = s.dump('b1')
        res.append(('A5 失敗畫面按 PB15 回到開機（%s）' % b1['seg'], b1['seg'] == '----' and region(b1, 0, 0, 127, 15) == region(t0, 0, 0, 127, 15)))
    else:
        res.append(('A5 密碼被猜中顯示失敗畫面', False)); res.append(('A6 失敗一聲長的低音', False)); res.append(('A5 失敗畫面按 PB15 回到開機', False))
    s.close()
    # ---- A5 勝利、次數、最佳紀錄
    s = start(exe, 0)
    type_send(s, '1234'); s.raw_out('uart 0A1B'); s.wait(80)
    s.wait(10200)                                    # 作廢一回合
    type_send(s, '5678'); t_w = s.t; s.raw_out('uart 4A0B'); s.wait(700); w = s.dump('w'); wz = tones(s, t_w, s.t)
    res.append(('A5 收到 4A0B 顯示勝利畫面、猜的次數含作廢（第 0 行 %d 點、七段 %s 應 3、LED %s）' % (line(w, 0), w['seg'], w['led']), line(w, 0) > 20 and line(w, 2) > 20 and w['seg'] == '___3' and w['led'] == '0000'))
    res.append(('A6 勝利播放 Do Mi Sol 三個由低到高的音（%s）' % wz, [v for v in wz if v > 300][:3] == sorted([v for v in wz if v > 300][:3]) and len(set(v for v in wz if v > 300)) >= 3))
    s.pb15(); s.wait(100); bb = s.dump('bb'); s.cmd('reboot'); s.wait(300); rb = s.dump('rb')
    s.vr(0); s.wait(50); s.pb15(); s.wait(100)
    for g in ('1234', '2345', '3456', '4567'): type_send(s, g)
    s.raw_out('uart 4A0B'); s.wait(700); w2 = s.dump('w2'); s.pb15(); s.wait(100); bb2 = s.dump('bb2')
    res.append(('A5 最佳紀錄存 EEPROM（回開機 %s、重開機 %s 應 3；之後 4 次猜中的局不覆蓋：%s）' % (bb['seg'], rb['seg'], bb2['seg']), bb['seg'] == '___3' and rb['seg'] == '___3' and w2['seg'] == '___4' and bb2['seg'] == '___3'))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


# 回饋只描述「在板子上看到的現象」，跟考場上自己測試時能說的一樣
SAY = [
    ('A1 開機畫面名稱', '開機畫面：轉 VR1 時回合時間要在 10、20、30 秒切換（最左 10、中間 20、最右 30），開始遊戲後七段要從這個秒數開始倒數。看到的情況：{v}'),
    ('A1 沒有紀錄時七段', '第一次開機（EEPROM 沒有紀錄）七段要顯示 "----"，LED 全暗。看到的情況：{v}'),
    ('A1 按 PB15 開始', '開機畫面按 PB15 沒有進入遊戲畫面（或七段沒有顯示回合秒數）。看到的情況：{v}'),
    ('A2 右上角小字', '遊戲畫面右上角看不到自己的 4 位密碼小字。看到的情況：{v}'),
    ('A2 Keypad 輸入', '輸入測試：依序按 1、1、2，再按 PB15，再按 3、4、5、PB15，對方應該只收到一次 "1234"（重複的 1 不加入、不足 4 位按 PB15 不送、第 5 位不加入），送出後最下面一行回到 "Input:"。看到的情況：{v}'),
    ('A6 送出猜測短嗶', '按 PB15 送出猜測時沒有聽到嗶一聲。看到的情況：{v}'),
    ('A3 七段顯示這回合', '送出猜測 3.2 秒後七段應該顯示 7（10 秒回合重新開始倒數）。看到的情況：{v}'),
    ('A4 收到結果時', '對方回傳 "1A2B" 後，畫面上沒有出現「自己猜的數字＋結果」這一行。看到的情況：{v}'),
    ('A4 最多顯示最近 3 筆', '猜了 4 次之後，畫面應該只留最近 3 筆、最新在最下面，最舊的那筆往上捲掉。看到的情況：{v}'),
    ('A6 收到結果 A 越多', '收到結果的音高不對：0A 400Hz，每多 1A 加 200Hz。看到的情況：{v}'),
    ('A3 時間到沒送出', '放著不送出，10 秒到時要有提示音、七段重新從 10 開始倒數。看到的情況：{v}'),
    ('EX 剩 5 秒以內', '每回合剩 5 秒以內七段要一亮一暗閃爍，並且每秒嗶一聲。看到的情況：{v}'),
    ('A4 收到對方猜測', '對方送來猜測時要回傳 4 個字元的 "?A?B"，而且 LED 亮的顆數要等於這次的 A 數（0A 全暗、2A 亮左邊兩顆）。看到的情況：{v}'),
    ('A5 密碼被猜中', '對方猜中自己的密碼後，要換成失敗畫面（第 0 行 LOSE、第 2 行 Tries）、七段顯示猜的次數、LED 全暗。看到的情況：{v}'),
    ('A6 失敗一聲長的低音', '失敗時沒有聽到長的低音。看到的情況：{v}'),
    ('A5 失敗畫面按 PB15', '失敗畫面按 PB15 沒有回到開機畫面。看到的情況：{v}'),
    ('A5 收到 4A0B', '測試：猜一次、放一回合作廢、再猜一次後收到 4A0B → 勝利畫面七段應該顯示 3（作廢也算一次）。看到的情況：{v}'),
    ('A6 勝利播放', '勝利時要聽到 Do、Mi、Sol 三個由低到高的音。看到的情況：{v}'),
    ('A5 最佳紀錄', '最佳紀錄：3 次贏了之後回開機七段顯示 3、重新開機還是 3；之後用 4 次贏的那局不能把 3 蓋掉。看到的情況：{v}'),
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
