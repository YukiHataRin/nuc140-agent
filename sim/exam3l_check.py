#!/usr/bin/env python3
"""Codex 模擬題 L【Flow Bench 流量校驗台】驗收（模擬器扮演助教板／終端機）：python3 exam3l_check.py answer.c"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, region

POINTS = {'P1': 10, 'P2': 15, 'P3': 25, 'P4': 15, 'P5': 15, 'P6': 10, 'EX': 10}


def tx(s): return ''.join(v for t, k, v in s.events if k == 'UART')
def tones(s, t0, t1): return [v for t, k, v in s.events if k in ('PWM', 'TONE') and t0 <= t < t1 and v]
def line(d, i): return ink(d, 0, i * 16, 127, i * 16 + 15)
def until(s, t):
    if t > s.t: s.wait(t - s.t)


def vr_of(f): return min(4095, int(round(f * 4095 / 60)))


def q(s):
    n0 = len(tx(s)); s.raw_out('uart Q'); s.wait(40); r = tx(s)[n0:]
    return r


def cnt(s):
    x = s.dump('c', lcd=False)['seg'][2:]
    return int(x) if x.isdigit() else None


def run(s, flows, limit=900):
    """依序在每一筆取樣前把流量設好，等取樣筆數 +1；回傳每筆取樣後的 (時間, LED)"""
    out = []
    for f in flows:
        s.vr(vr_of(f)); c0 = cnt(s); end = s.t + limit
        while s.t < end:
            s.wait(10)
            c = cnt(s)
            if c is not None and c0 is not None and c > c0: break
        out.append((s.t, s.dump('r', lcd=False)['led']))
    return out


def check(src):
    s0, err = Sim.build(src, 'e3l')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []

    # ---------- P1、P2
    s = Sim(exe); s.vr(vr_of(30)); s.wait(300); b0 = s.dump('b0'); q0 = q(s)
    tg = []
    for k in (1, 3, 2): s.key(k); s.wait(60); tg.append(q(s)[1:4])
    res.append(('P1 待機：Flow Bench、目標 30、Best:--、LED 全暗，按 1/3/2 目標變 15/45/30（第 0/1/2 行 %d/%d/%d 點、LED %s、查詢 %r、按鍵後 %s）' % (line(b0, 0), line(b0, 1), line(b0, 2), b0['led'], q0, tg),
                line(b0, 0) > 30 and line(b0, 1) > 30 and line(b0, 2) > 20 and b0['led'] == '0000' and q0[:4] == 'T030' and tg == ['015', '045', '030']))
    segs = []; qs = []
    for v in (0, 1023, 2048, 4095):
        s.vr(v); s.wait(60); segs.append(s.dump('v', lcd=False)['seg']); qs.append(q(s)[4:6])
    res.append(('P2 VR1 線性換成流量 0~60 四捨五入，七段左兩位流量、右兩位筆數（VR 0/1023/2048/4095 → 七段 %s、查詢即時流量 %s，應 0000/1500/3000/6000）' % (segs, qs),
                segs == ['0000', '1500', '3000', '6000'] and qs == ['00', '15', '30', '60']))
    s.close()

    # ---------- P3 取樣節奏、合格、LED、暫停
    s = Sim(exe); s.vr(vr_of(30)); s.wait(300); ts = s.t; s.pb15()
    until(s, ts + 460); c_a = cnt(s); until(s, ts + 560); c_b = cnt(s); until(s, ts + 1060); c_c = cnt(s)
    qa = q(s)
    s.key(1); s.wait(60); qk = q(s)
    res.append(('P3 每 500ms 取一筆（開始後約 0.46/0.56/1.06 秒筆數 %s/%s/%s，應 0/1/2）；校驗中按 1 不改目標（查詢 %r）' % (c_a, c_b, c_c, qk),
                (c_a, c_b, c_c) == (0, 1, 2) and qk[:4] == 'T130'))
    # 暫停：在第 2 筆後約 250ms 按 5
    until(s, ts + 1250); tp = s.t; s.key(5, 30)
    s.wait(100); h = s.dump('h'); qh = q(s); s.vr(vr_of(45)); s.wait(60); qh2 = q(s); s.vr(vr_of(30))
    dots = []
    for i in range(6): dots.append(ink(s.dump('dt'), 121, 2, 123, 4)); s.wait(125)
    s.key(5, 30)                                   # 暫停中再按不延長
    until(s, tp + 1700); c_p1 = cnt(s)     # 恢復後約 180ms：還沒到下一筆（剩 250ms）
    until(s, tp + 1860); c_p2 = cnt(s)
    res.append(('P3 按 5 暫停 1.5 秒：HOLD、查詢狀態 2、即時流量仍會變、提示點 250ms 亮暗不中斷（查詢 %r→%r、提示點 %s）' % (qh, qh2, dots),
                qh[:2] == 'T2' and qh[4:6] == '30' and qh2[4:6] == '45' and line(h, 0) > 10 and max(dots) >= 8 and min(dots) == 0))
    res.append(('P3 恢復後保留原本剩下的時間、不補取（恢復後 0.2 秒筆數 %s、0.35 秒 %s，應 2→3）' % (c_p1, c_p2), c_p1 == 2 and c_p2 == 3))
    s.close()
    # 合格判定與 LED
    s = Sim(exe); s.vr(vr_of(30)); s.wait(300); s.pb15()
    r = run(s, [30, 35, 25, 36, 24, 30, 31, 29])          # 合格：30 35 25 ✓✓✓、36 24 ✗✗、30 31 29 ✓✓✓ → 6 筆
    leds = [x[1] for x in r]; qn = q(s)
    res.append(('P3 差 5 以內合格、每 2 筆合格多亮一顆 LED（流量 30,35,25,36,24,30,31,29 → 每筆後 LED %s；最後查詢 %r 應合格 6）' % (leds, qn),
                leds[:7] == ['0000', '1000', '1000', '1000', '1000', '1100', '1100'] and qn[:1] == 'T' and qn[-2:] == '86'))
    s.close()

    # ---------- P4 遠端、P5 報告與音效
    s = Sim(exe); s.vr(vr_of(45)); s.wait(300)
    n0 = len(tx(s)); s.raw_out('uart S45'); s.wait(80); q1 = q(s)
    t_r = s.t; rr = run(s, [45, 45, 45, 10, 45, 45, 45, 45])
    s.wait(200); rep = tx(s)[n0:]; fin = s.dump('fin')
    reports = [rep[i:i + 5] for i in range(len(rep) - 4) if rep[i] == 'R' and rep[i + 1:i + 5].isdigit()]
    res.append(('P4 收到 "S45" 開始校驗、查詢回 "T" 狀態、第 8 筆後主動送 "R" 報告（查詢 %r；報告 %s，應一次 "R4571"）' % (q1, reports),
                q1[:4] == 'T145' and len(q1) == 8 and reports == ['R4571']))
    sound_fail = tones(s, t_r, rr[4][0])
    pass_t = tones(s, rr[-1][0] - 30, rr[-1][0] + 300)
    res.append(('P5 合格 7 筆 PASS、七段停在最後流量和 08、PB15 回待機（第 0 行 %d 點、七段 %s 應 4508）' % (line(fin, 0), fin['seg']),
                line(fin, 0) > 15 and fin['seg'] == '4508'))
    s.pb15(); s.wait(100); qb = q(s)
    res.append(('P5 報告畫面按 PB15 回待機並清空（查詢 %r 應 T0 開頭、筆數 0）' % qb, qb[:2] == 'T0' and qb[-2:] == '00'))
    s.vr(vr_of(30)); s.key(2); s.wait(50); s.pb15(); t_f = s.t
    rf = run(s, [30, 50, 50, 50, 50, 50, 50, 50]); s.wait(200); ff = s.dump('ff')
    fail_t = tones(s, rf[-1][0] - 30, rf[-1][0] + 300)
    res.append(('P5 音效：不合格的前 7 筆 330Hz、通過 880Hz、失敗 220Hz（第 4 筆不合格 %s、通過時 %s、失敗時 %s）' % (sorted(set(sound_fail)), sorted(set(pass_t)), sorted(set(fail_t))),
                330 in sound_fail and 880 in pass_t and 330 not in pass_t and 220 in fail_t))
    # ---------- P6 EEPROM 最佳紀錄
    s.pb15(); s.wait(100); bA = region(s.dump('bA'), 0, 32, 127, 47)            # 7/45 那次是第一筆紀錄
    s.cmd('reboot'); s.wait(300); bB = region(s.dump('bB'), 0, 32, 127, 47)
    s.vr(vr_of(15)); s.key(1); s.wait(50); s.pb15(); run(s, [15, 15, 15, 15, 15, 15, 15, 40]); s.wait(100); s.pb15(); s.wait(100)
    s.cmd('reboot'); s.wait(300); bC = region(s.dump('bC'), 0, 32, 127, 47)  # 同分 7 不改
    s.vr(vr_of(30)); s.key(2); s.wait(50); s.pb15(); run(s, [30] * 8); s.wait(100); s.pb15(); s.wait(100)
    s.cmd('reboot'); s.wait(300); bD = region(s.dump('bD'), 0, 32, 127, 47)  # 8 筆 → 更新
    res.append(('P6 通過且合格筆數更多才存 EEPROM（7/45 後重開一樣 %s；同分 7/15 不改 %s；失敗局不改 %s；8/30 更新 %s）' % (bA == bB, bC == bB, bB != region(b0, 0, 32, 127, 47), bD != bC),
                bA == bB and bC == bB and bB != region(b0, 0, 32, 127, 47) and bD != bC))
    s.close()

    # ---------- EX 忙碌
    s = Sim(exe); s.vr(vr_of(30)); s.wait(300); ts = s.t; s.pb15()
    until(s, ts + 700); n0 = len(tx(s)); s.raw_out('uart S15'); s.wait(60); busy = tx(s)[n0:]; qe = q(s)
    until(s, ts + 960); e1 = cnt(s); until(s, ts + 1060); e2 = cnt(s)
    res.append(('EX 校驗中收到 "S15" 回 "B"、目標和取樣時間不變（回覆 %r、查詢 %r、第 2 筆時間 %s→%s）' % (busy, qe, e1, e2), busy == 'B' and qe[:4] == 'T130' and e1 == 1 and e2 == 2))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


SAY = [
    ('P1 待機', '待機畫面：第 0 行 "Flow Bench"、第 1 行 "Set:30 Now:流量"、第 2 行 "Best:--"，LED 全暗；按 1/2/3 目標變 15/30/45（查詢 "Q" 回覆的目標要跟著變）。看到的情況：{v}'),
    ('P2 VR1', 'VR1 0~4095 線性換成流量 0~60（四捨五入）：七段左兩位流量、右兩位已取樣筆數；查詢回覆的即時流量也一樣。看到的情況：{v}'),
    ('P3 每 500ms', '開始後第 500ms 取第一筆、之後每 500ms 一筆（七段右兩位）；校驗中按 1/2/3 不能改目標。看到的情況：{v}'),
    ('P3 按 5 暫停', '校驗中按 5 暫停 1.5 秒：第 0 行 "HOLD"、查詢狀態為 2、即時流量照常變、右上角提示點照常每 250ms 亮暗；暫停中再按 5 不延長。看到的情況：{v}'),
    ('P3 恢復後', '暫停前距離下一筆還剩多少時間，恢復後就再等多少時間（第 2 筆後 250ms 按 5 → 恢復後 250ms 取第 3 筆），不補取暫停期間的資料。看到的情況：{v}'),
    ('P3 差 5 以內', '取樣當下流量和目標差 5 以內（含 5）算合格；每累積 2 筆合格，LED 從左邊多亮一顆。看到的情況：{v}'),
    ('P4 收到', '待機時收到 "S45" 要用目標 45 開始校驗；收到 "Q" 回 8 byte 狀態 "T"＋狀態＋目標 2 位＋流量 2 位＋筆數＋合格；第 8 筆後主動送一次 5 byte "R"＋目標＋合格＋1/0。看到的情況：{v}'),
    ('P5 合格 7 筆', '8 筆取完：合格 7 筆以上第 0 行 "PASS"，否則 "FAIL"；七段停在最後一次取樣的流量、右兩位 "08"。看到的情況：{v}'),
    ('P5 報告畫面按 PB15', '報告畫面按 PB15 回待機並清空本次統計（查詢應回狀態 0、筆數 0）。看到的情況：{v}'),
    ('P5 音效', '前 7 筆不合格時各 330Hz 80ms；第 8 筆只播報告音：通過 880Hz 180ms、失敗 220Hz 250ms。看到的情況：{v}'),
    ('P6 通過且合格', '只有通過而且合格筆數比紀錄多（或沒有紀錄）才把「筆數＋目標」存 EEPROM；同分、較差、失敗都不能改；重開機待機第 2 行要顯示紀錄。看到的情況：{v}'),
    ('EX 校驗中收到', '校驗中或暫停時收到 "S" 派工要回 1 byte "B"，目標、筆數、下一筆時間都不能變。看到的情況：{v}'),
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
