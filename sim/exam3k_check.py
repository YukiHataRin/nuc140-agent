#!/usr/bin/env python3
"""Codex 模擬題 K【Rail Relay 雙板貨運接力】驗收（模擬器扮演助教板）：python3 exam3k_check.py answer.c"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, blobs, px, region

POINTS = {'P1': 10, 'P2': 15, 'P3': 15, 'P4': 20, 'P5': 20, 'P6': 10, 'EX': 10}
TRACK_Y = {1: 22, 2: 36, 3: 50}


def tx(s): return ''.join(v for t, k, v in s.events if k == 'UART')
def tones(s, t0, t1): return [v for t, k, v in s.events if k in ('PWM', 'TONE') and t0 <= t < t1 and v]
def line(d, i): return ink(d, 0, i * 16, 127, i * 16 + 15)
def bottom(d): return region(d, 0, 56, 127, 63)


def car(d):
    if not d: return None
    for b in blobs(d, 0, 19, 91, 54):
        if b[3] - b[1] == 3 and ((b[2] - b[0] == 5 and b[4] >= 22) or (b[2] == 91 and b[2] - b[0] == 4 and b[4] >= 18)): return (b[0], b[1])   # 到站時右緣貼著 x=92 掃描線
    return None


def send(s, pkt): s.raw_out('uart ' + pkt); s.wait(60)


def at(c, y): return c is not None and c[0] in (86, 87) and c[1] == y


def wait_arrive(s, limit=4000):
    """等貨車停在掃描線（x=87），回傳到站時間"""
    end = s.t + limit
    while s.t < end:
        c = car(s.dump('w'))
        if c and c[0] >= 86:          # 「右緣碰到 x=92」：停在 x=86（貼著）或 x=87（壓到）都算
            s.wait(40); c2 = car(s.dump('w2'))
            if c2 == c: return s.t - 40
            continue
        s.wait(20)
    return None


def start(exe, vr=500):
    s = Sim(exe); s.vr(vr); s.wait(300); s.pb15(); t = s.t; s.wait(60); return s, t


def check(src):
    s0, err = Sim.build(src, 'e3k')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []

    # ---------- P1、P2
    s = Sim(exe); s.vr(500); s.wait(300); b0 = s.dump('b0')
    s.pb15(); t0 = s.t; s.wait(80); g = s.dump('g')
    lines_ok = all(sum(1 for x in range(8, 92) if px(g, x, y)) >= 80 for y in (27, 41, 55)) and sum(1 for y in range(20, 57) if px(g, 92, y)) >= 34
    c0 = car(g)
    res.append(('P1 開機 "Rail Relay"／"PB15 TO START"、七段 ----、LED 全暗（第 0/2 行 %d/%d 點、七段 %s、LED %s）' % (line(b0, 0), line(b0, 2), b0['seg'], b0['led']),
                line(b0, 0) > 30 and line(b0, 2) > 30 and b0['seg'] == '----' and b0['led'] == '0000'))
    res.append(('P1 按 PB15 開始：三條軌道線、掃描線、第一輛車，七段 0020（軌道線 %s、車 %s、七段 %s）' % (lines_ok, c0, g['seg']), lines_ok and c0 is not None and g['seg'] == '0020'))
    s.wait(400); a = car(s.dump('a')); s.wait(250); b = car(s.dump('b'))
    spd = None if not a or not b else b[0] - a[0]
    ys = []
    for v in (1364, 1365, 2729, 2730, 0, 4095):
        s.vr(v); s.wait(60); c = car(s.dump('v')); ys.append(c[1] if c else None)
    s.vr(500)
    res.append(('P2 貨車 6×4 每 25ms 右移 1 格（250ms 走 %s 格，應 10）' % spd, spd is not None and 9 <= spd <= 11 and c0 is not None and 8 <= c0[0] <= 8 + (g['t'] - t0 + 120) // 25))
    res.append(('P2 VR1 三段換軌只改高度（1364/1365/2729/2730/0/4095 → 車頂 y=%s，應 22/36/36/50/22/50）' % ys, ys == [22, 36, 36, 50, 22, 50]))
    ta = wait_arrive(s); arr = car(s.dump('ar')); tsend = tx(s)
    s.vr(4095); s.wait(320); hold = car(s.dump('h')); seg_h = s.dump('h2')['seg']
    res.append(('P2 碰到掃描線停住等待、等待時不能換軌（到站 %s ms 後、位置 %s → 300ms 後轉 VR1 %s）' % (None if ta is None else ta - t0, arr, hold),
                ta is not None and 1850 <= ta - t0 <= 2150 and at(arr, 22) and hold == arr))
    s.close()
    # 倒數規則
    s, ts = start(exe, 500); s.wait(1200 - 60); sa = s.dump('s1')['seg']; s.close()
    res.append(('P2 七段右兩位倒數、未滿一秒顯示一秒（開始後 1.2 秒 %s，應 0019）' % sa, sa == '0019'))

    # ---------- P3 煞車
    s, ts = start(exe, 2048); s.wait(600 - 60)
    s.key(5, 30); tb = s.t; s.wait(40); k1 = s.dump('k1'); c1 = car(k1)
    dots = []
    for i in range(6): s.wait(100); dots.append(ink(s.dump('dot'), 121, 2, 123, 4))
    s.key(5, 30)                                     # 煞車中再按不延長
    s.wait(200); send(s, 'D072'); rep = tx(s)[-4:]
    s.wait(max(0, tb + 1150 - s.t)); k2 = s.dump('k2'); c2 = car(k2)
    s.wait(150); k3 = s.dump('k3'); c3 = car(k3)
    res.append(('P3 煞車 1.2 秒：車和倒數停住、顯示 BRAKE、提示點 200ms 亮暗（車 %s→%s→%s，七段 %s→%s，提示點 %s）' % (c1, c2, c3, k1['seg'], k2['seg'], dots),
                c1 is not None and c2 == c1 and c3 is not None and c3[0] > c1[0] and k1['seg'] == k2['seg'] and max(dots) >= 8 and min(dots) == 0))
    res.append(('P3 煞車中仍收得到交貨並回覆（助教送 D072 → %r）' % rep, rep == 'A071'))
    ta = wait_arrive(s); s.wait(100); ws = s.dump('ws')['seg']; s.key(5, 30); s.wait(max(0, (ta or s.t) + 1120 - s.t)); w2 = s.dump('w2')
    res.append(('P3 解除後保留剩下時間、等待時按 5 無效（到站 %s ms，應約 1975+1200；等待中按 5 後車 %s、七段 %s→%s）' % (None if ta is None else ta - ts, car(w2), ws, w2['seg']),
                ta is not None and 3050 <= ta - ts <= 3350 and at(car(w2), 36) and w2['seg'] != ws))
    s.close()

    # ---------- P4、P5、P6
    s, ts = start(exe, 2048); ta = wait_arrive(s); s.wait(300); d1 = tx(s)
    res.append(('P4 到站送一次交貨 "D" 貨號 2 位 軌道（第 2 軌，300ms 內收到 %r，應只有 "D012"）' % d1, d1 == 'D012'))
    t_a = ta or s.t
    arr_t = tones(s, t_a - 100, t_a + 200)
    bt0 = bottom(s.dump("bt0"))
    send(s, 'D072'); r1 = tx(s)[-4:]; bt1 = bottom(s.dump('bt1'))
    send(s, 'D081'); r2 = tx(s)[-4:]; m2 = s.dump('m2'); bt2 = bottom(m2)
    res.append(('P4 收到助教交貨依當下軌道回覆原貨號（D072 → %r 應 A071；D081 → %r 應 A080；最近收貨欄有更新 %s）' % (r1, r2, bt0 != bt1 and bt1 != bt2),
                r1 == 'A071' and r2 == 'A080' and bt0 != bt1 and bt1 != bt2))
    res.append(('P4 收到的交貨不算自己的件數（七段左兩位 %s、LED %s）' % (m2['seg'][:2], m2['led']), m2['seg'][:2] == '00' and m2['led'] == '0000'))
    # P5：錯貨號、失敗、逾時
    send(s, 'A021'); x1 = s.dump('x1')
    t_f = s.t; send(s, 'A010'); s.wait(150); x2 = s.dump('x2'); fail_t = tones(s, t_f, t_f + 200)
    ok_wrong = x1['seg'][:2] == '00' and at(car(x1), 36)
    ok_fail = x2['seg'][:2] == '00' and car(x2) is not None and car(x2)[0] < 20
    ta2 = wait_arrive(s); d2 = tx(s)[-4:]
    s.wait(1150 - 20); y1 = car(s.dump('y1')); s.wait(250); y2 = car(s.dump('y2')); t_to = (ta2 or s.t)
    to_t = tones(s, t_to + 1100, t_to + 1500)
    send(s, 'A021'); z = s.dump('z')
    ta3 = wait_arrive(s); d3 = tx(s)[-4:]
    res.append(('P5 只採計目前貨號：錯貨號 A021 不理（%s）、A010 失敗不加分並放下一輛（%s）、第 2 輛 %r 不回 1.2 秒後放新車（1150ms %s、1400ms %s）、晚到的 A021 不加分（%s）、下一筆 %r 應 D031' % (ok_wrong, ok_fail, d2, y1, y2, z['seg'][:2], d3),
                ok_wrong and ok_fail and d2 == 'D022' and at(y1, 36) and y2 is not None and y2[0] < 20 and z['seg'][:2] == '00' and d3 == 'D032'))
    t_s = s.t; s.wait(200); send(s, 'A031'); s.wait(100); o1 = s.dump('o1'); ok_t = tones(s, t_s, s.t + 50)
    leds = [o1['led']]; lefts = [o1['seg'][:2]]
    for n in (4, 5):
        wait_arrive(s); s.wait(200); send(s, 'A%02d1' % n); s.wait(100); o = s.dump('o'); leds.append(o['led']); lefts.append(o['seg'][:2])
    t_end = s.t; s.wait(200); fin = s.dump('fin'); el = (t_end - 200 - ts) // 100
    try: shown = int(fin['seg'])
    except ValueError: shown = None
    res.append(('P5 成功 3 件：LED %s、七段左兩位 %s，第 3 件後 COMPLETE、Sent:3、七段經過時間 %s（應約 %d）' % (leds, lefts[:2], fin['seg'], el),
                leds == ['1000', '1100', '1110'] and lefts[:2] == ['01', '02'] and line(fin, 0) > 30 and line(fin, 2) > 20 and shown is not None and abs(shown - el) <= 3))
    res.append(('P6 音效：到站 440Hz、成功 880Hz、失敗與未回覆 220Hz（到站 %s、成功 %s、失敗 %s、未回覆 %s）' % (sorted(set(arr_t)), sorted(set(ok_t)), sorted(set(fail_t)), sorted(set(to_t))),
                440 in arr_t and 880 in ok_t and 220 in fail_t and 220 in to_t))
    best1 = fin['seg']
    s.pb15(); s.wait(200); bb = s.dump('bb'); s.cmd('reboot'); s.wait(300); rb = s.dump('rb')
    # 失敗局不能改寫
    s.vr(2048); s.wait(50); s.pb15(); s.wait(20500); ff = s.dump('ff')
    s.pb15(); s.wait(200); fb = s.dump('fb')
    res.append(('P5 時間用完不足 3 件：FAILED、Sent:0、七段 0200，按 PB15 回開機（%d 點、七段 %s；回開機第 0 行 %d 點）' % (line(ff, 0), ff['seg'], line(fb, 0)),
                line(ff, 0) > 30 and ff['seg'] == '0200' and line(fb, 0) > 30))
    res.append(('P6 最佳時間存 EEPROM：回開機 %s、重開機 %s（應 %s），失敗局後仍 %s' % (bb['seg'], rb['seg'], best1, fb['seg']), bb['seg'] == best1 == rb['seg'] == fb['seg'] and best1 != '----'))
    s.close()

    # ---------- EX 重複交貨
    s, ts = start(exe, 2048); s.wait(300)
    send(s, 'D072'); e1 = tx(s)[-4:]
    s.vr(0); s.wait(60); send(s, 'D082'); e2 = tx(s)[-4:]; q = s.dump('q'); bq = bottom(q)
    send(s, 'D072'); e3 = tx(s)[-4:]; q2 = s.dump('q2')
    res.append(('EX 重複的交貨回覆原結果、最近收貨欄不被蓋掉（D072 → %r；轉到第 1 軌後 D082 → %r；重送 D072 → %r 應 A071；收貨欄不變 %s）' % (e1, e2, e3, bottom(q2) == bq),
                e1 == 'A071' and e2 == 'A080' and e3 == 'A071' and bottom(q2) == bq))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


SAY = [
    ('P1 開機', '開機畫面：第 0 行 "Rail Relay"、第 2 行 "PB15 TO START"，七段 "----"（沒有紀錄），LED 全暗。看到的情況：{v}'),
    ('P1 按 PB15 開始', '按 PB15 開始後要出現三條軌道底線（y=27/41/55，x=8~91）、掃描線（x=92，y=20~56）和第一輛 6×4 貨車，七段 "0020"。看到的情況：{v}'),
    ('P2 貨車 6×4', '貨車從 x=8 出發，每 25ms 右移 1 格（250ms 應走 10 格）。看到的情況：{v}'),
    ('P2 VR1 三段換軌', 'VR1 0~1364 第 1 軌（車頂 y=22）、1365~2729 第 2 軌（y=36）、2730~4095 第 3 軌（y=50），換軌時 x 照常前進。看到的情況：{v}'),
    ('P2 碰到掃描線', '貨車右緣碰到 x=92 要停住等待（約 1975ms 到站），等待時轉 VR1 不能換軌。看到的情況：{v}'),
    ('P2 七段右兩位倒數', '七段右兩位是剩餘秒數，未滿一秒算一秒：開始後 1.2 秒應顯示 "0019"。看到的情況：{v}'),
    ('P3 煞車 1.2 秒', '移動中按 5 煞車 1.2 秒：貨車和倒數停住、第 0 行小字 "BRAKE"、(121,2) 的 3×3 點每 200ms 亮暗；煞車中再按 5 不延長，解除後車繼續走。看到的情況：{v}'),
    ('P3 煞車中仍收得到', '煞車中助教板送 "D072"，考生板仍要回 "A071"。看到的情況：{v}'),
    ('P3 解除後保留', '煞車 1.2 秒不算進行駛時間（到站時間應延後約 1.2 秒）；到站等待時按 5 沒有作用，倒數繼續。看到的情況：{v}'),
    ('P4 到站送一次交貨', '到站時只送一次 4 byte 交貨封包 "D"＋貨號 2 位＋軌道 1 位（第一輛、第 2 軌 = "D012"），不加換行、不重送。看到的情況：{v}'),
    ('P4 收到助教交貨', '收到助教板 "D" 封包時，用當下 VR1 的軌道比對，回覆 "A"＋原貨號＋1/0（4 byte），並更新底部最近收貨欄。看到的情況：{v}'),
    ('P4 收到的交貨不算', '收到助教的交貨不能增加自己的成功件數（七段左兩位、LED 不變）。看到的情況：{v}'),
    ('P5 只採計目前貨號', '等待時只認目前貨號的 "A" 結果：別的貨號不理；失敗或 1.2 秒沒回覆就放下一輛（從 x=8）；逾時後才到的結果不能加分；貨號每輛加 1。看到的情況：{v}'),
    ('P5 成功 3 件', '每成功一件 LED 從左邊多亮一顆、七段左兩位加 1；第 3 件後第 0 行 "COMPLETE"、第 2 行 "Sent:3"、七段改為本局經過時間（0.1 秒、四位補零、不含煞車）。看到的情況：{v}'),
    ('P5 時間用完', '20 秒用完不足 3 件：第 0 行 "FAILED"、七段 "0200"；按 PB15 回開機畫面。看到的情況：{v}'),
    ('P6 音效', '到站 440Hz 60ms、收到自己的成功 880Hz 100ms、失敗或 1.2 秒沒回覆 220Hz 160ms。看到的情況：{v}'),
    ('P6 最佳時間', '完成 3 件且時間比紀錄好才存 EEPROM；回開機、重新開機七段都要顯示這個時間；失敗局不能改寫。看到的情況：{v}'),
    ('EX 重複的交貨', '同一局收到重複的交貨（同貨號）要回覆第一次的結果，即使 VR1 已轉到別軌；底部最近收貨欄不能被重複的那筆蓋掉。看到的情況：{v}'),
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
