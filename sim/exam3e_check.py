#!/usr/bin/env python3
"""第三次上機考模擬題 E【Dino Run】PC 模擬自動驗收：python3 exam3e_check.py answer.c"""
import sys, os, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, blobs, near, px, hrun

POINTS = {'P1': 15, 'P2': 20, 'P3': 15, 'P4': 20, 'P5': 15, 'P6': 5, 'EX': 10}


def inverted(d, line):
    return ink(d, 0, line * 16, 127, line * 16 + 15) > 128 * 16 * 0.6


def dino_blob(d):
    if not d: return None
    for b in blobs(d, 0, 0, 40, 55):
        if b[2] - b[0] == 7 and b[3] - b[1] == 7 and b[4] >= 20 and near(b[0], 10, 1): return b
    return None


def dino(d):
    b = dino_blob(d)
    return b[1] if b else None


def obst(d):
    if not d: return None
    best = None
    for b in blobs(d, 0, 40, 127, 55):
        w, h = b[2] - b[0] + 1, b[3] - b[1] + 1
        if h == 8 and 1 <= w <= 6 and b[1] == 48 and not near(b[0], 10, 1): best = b
        if h == 8 and w == 6 and b[1] == 48: best = b
    if not best: return None
    return best[2] - 5 if best[0] == 0 and best[2] < 5 else best[0]


def dim(lines):
    for l in lines:
        m = re.match(r'=== DIM LED (\d+) (\d+) (\d+) (\d+)', l)
        if m: return [int(v) for v in m.groups()]
    return None


def go_title_to_game(s, vr):
    s.vr(vr); s.wait(100); s.key(5); s.wait(60)


def autoplay(s, target, lead=34, limit_ms=60000):
    """一直跳過障礙物直到 七段分數 >= target；回傳 (分數, 期間 dump)"""
    t_end = s.t + limit_ms; sc = 0
    while s.t < t_end:
        d = s.dump('ap')
        x, y = obst(d), dino(d)
        sc = int(d['seg'].replace('_', '') or 0) if d['seg'].replace('_', '').isdigit() else sc
        if sc >= target: return sc, d
        if x is not None and y == 48 and 18 <= x <= lead: s.key(5, 30)
        else: s.wait(10)
    return sc, None


def check(src):
    s0, err = Sim.build(src, 'e3e')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []
    def new(): return Sim(exe)

    # ---------- S1：開機選單、遊戲畫面、跳躍、得分、UART、亮度 ----------
    s = new(); s.vr(0); s.wait(300); t0 = s.dump('t0')
    res.append(('P1 第 0 行標題、第 1～3 行選單（%d/%d/%d/%d 點）' % tuple(ink(t0, 0, i * 16, 127, i * 16 + 15) for i in range(4)),
                all(ink(t0, 0, i * 16, 127, i * 16 + 15) > 20 for i in range(4))))
    s.vr(2048); s.wait(100); t1 = s.dump('t1'); s.vr(4095); s.wait(100); t2 = s.dump('t2')
    res.append(('P1 VR1 選難度：選到的那行反白（VR0→%s、2048→%s、4095→%s）' % ([inverted(t0, i) for i in (1, 2, 3)], [inverted(t1, i) for i in (1, 2, 3)], [inverted(t2, i) for i in (1, 2, 3)]),
                [inverted(t0, i) for i in (1, 2, 3)] == [True, False, False] and [inverted(t1, i) for i in (1, 2, 3)] == [False, True, False]
                and [inverted(t2, i) for i in (1, 2, 3)] == [False, False, True] and not inverted(t0, 0)))
    res.append(('P1 開機七段顯示最高分 0（%s）、LED 0000' % t0['seg'], t0['seg'] == '___0' and t0['led'] == '0000'))
    s_t0_lcd = t0['lcd']
    s.vr(0); s.wait(60); s.key(5); s.wait(100); g = s.dump('g')
    res.append(('P1 按 5 離開開機選單、開始遊戲', not any(inverted(g, i) for i in (1, 2, 3)) and g['lcd'] != s_t0_lcd))
    res.append(('P2 地面線 y=56、恐龍 8×8 在 (10,48)（地面 %d 點、恐龍 y=%s）' % (hrun(g, 56), dino(g)), hrun(g, 56) >= 120 and dino(g) == 48))
    res.append(('P2 按 5 開始時恐龍不能同時跳起來（開始後 0.1 秒恐龍 y=%s）' % dino(g), dino(g) == 48))
    db = dino_blob(g)
    res.append(('P2 恐龍要實心（%s 點，實心應該 64 點）' % (db[4] if db else None), db is not None and db[4] >= 60))
    x0 = obst(g); s.wait(400); x1 = obst(s.dump('g2'))
    res.append(('P2 障礙物從右邊往左（Easy 400ms 走 %s 格）' % (None if x0 is None or x1 is None else x0 - x1),
                x0 is not None and x1 is not None and 18 <= x0 - x1 <= 22))
    # 跳躍
    tw0 = s.t
    while s.t - tw0 < 8000:
        x = obst(s.dump('w'))
        if x is not None and 60 <= x <= 100: break
        s.wait(20)
    tj = s.t; s.key(5, 30); ys = []
    for i in range(60):
        d = s.dump('j'); ys.append((s.t - tj, dino(d) if dino(d) is not None else -1)); s.wait(20)
    air = [y for _, y in ys if 0 <= y < 48]
    land = next((t for t, y in ys if t > 300 and y == 48), None)
    res.append(('P2 按 5 跳起約 37 格、約 1 秒落地（最高 y=%s、%s ms 回到地面）' % (min(air) if air else None, land),
                air and 8 <= min(air) <= 14 and land is not None and 850 <= land <= 1150))
    s.close()

    s = new(); s.vr(0); s.wait(100); s.key(5); s.wait(50)
    tw = s.t
    while s.t - tw < 8000:
        d = s.dump('w'); x = obst(d)
        if x is not None and 60 <= x <= 90: break
        s.wait(20)
    s.key(5, 30); s.wait(100); s.key(5, 30); s.wait(150)
    yy = []
    for i in range(30): yy.append(dino(s.dump('dj'))); s.wait(20)
    ok_air = [y for y in yy if y is not None]
    res.append(('P2 空中不能再跳（第二次按 5 後最高 y=%s）' % (min(ok_air) if ok_air else None), bool(ok_air) and min(ok_air) >= 8 and min(ok_air) < 48))
    s.close()

    s = new(); s.vr(0); s.wait(100); s.key(5); s.wait(50)
    sc, d = autoplay(s, 3)
    res.append(('P3 跳過障礙物分數 +1、七段顯示分數（自動玩到 %s 分）' % sc, sc >= 3))
    ut = [v for t, k, v in s.events if k == 'UART']
    res.append(('P4 得分時 UART 送 "S分數"（%s）' % ut[:4], 'S1\n' in ut and 'S2\n' in ut and 'S3\n' in ut))
    tones = [(t, v) for t, k, v in s.events if k == 'PWM']
    hz = set(v for _, v in tones)
    res.append(('P6 跳躍 880Hz、得分 1320Hz PWM 音效（%s）' % sorted(hz), 880 in hz and 1320 in hz))
    # UART 暫停
    s.uart('pause'); s.wait(50); a = s.dump('p1'); s.wait(300); b = s.dump('p2')
    res.append(('P4 收到 "pause" 暫停：障礙物不動、中間顯示 PAUSE（%s→%s、%d 點）' % (obst(a), obst(b), ink(b, 40, 16, 88, 31)),
                obst(a) is not None and obst(a) == obst(b) and ink(b, 40, 16, 88, 31) > 30))
    s.uart('RESUME'); s.wait(300); c = s.dump('p3')
    res.append(('P4 收到 "RESUME" 繼續（%s→%s）' % (obst(b), obst(c)), obst(c) is not None and obst(c) != obst(b) and ink(c, 40, 16, 88, 31) < 10))
    # 亮度
    lines = s.cmd('vr 0\nwait 200\ndump L0'); d0 = dim(s.cmd('wait 100\ndump L0b'))
    s.cmd('vr 4095'); s.wait(100); s.cmd('dump L1'); s.wait(100); d1 = dim(s.cmd('dump L1b'))
    s.cmd('vr 2048'); s.wait(100); s.cmd('dump L2'); s.wait(100); d2 = dim(s.cmd('dump L2b'))
    res.append(('P6 遊戲中 LED 亮度跟著 VR1（0→%s、4095→%s、2048→%s）' % (d0, d1, d2),
                d0 is not None and d1 is not None and d2 is not None and max(d0) <= 10 and min(d1) >= 90 and all(30 <= v <= 70 for v in d2)))
    # 撞到 → 結算
    t_hit = s.t; over = None
    for i in range(400):
        d = s.dump('h')
        if dino(d) is None and hrun(d, 56) < 60: over = d; break
        s.wait(20)
    res.append(('P3 撞到障礙物進結算畫面', over is not None))
    res.append(('P6 撞到 220Hz PWM 音效', any(v == 220 for t, v in [(t, v) for t, k, v in s.events if k == 'PWM'] if t >= t_hit)))
    if over:
        res.append(('P5 結算畫面：大字、Score、前三名（第 0 行 %d、y24 %d、y40/48/56 %d/%d/%d 點）' % (ink(over, 0, 0, 127, 15), ink(over, 0, 24, 60, 31), ink(over, 0, 40, 60, 47), ink(over, 0, 48, 60, 55), ink(over, 0, 56, 60, 63)),
                    ink(over, 0, 0, 127, 15) > 40 and all(ink(over, 0, y, 60, y + 7) > 15 for y in (24, 40, 48, 56)) and ink(over, 0, 32, 127, 39) == 0))
        res.append(('P5 結算七段停在分數 3（%s）、LED 0000（%s）' % (over['seg'], over['led']), over['seg'] == '___3' and over['led'] == '0000'))
    else:
        res.append(('P5 結算畫面：大字、Score、前三名', False)); res.append(('P5 結算七段停在分數', False))
    s.uart('BEST'); s.wait(30)
    ut = [v for t, k, v in s.events if k == 'UART']
    res.append(('P4 收到 "BEST" 回傳最高分（%s）' % ut[-1:], 'BEST 3\n' in ut))
    s.key(9); s.wait(100); t3 = s.dump('back')
    res.append(('P5 按 9 回開機、七段顯示最高分 3（%s）' % t3['seg'], t3['seg'] == '___3' and any(inverted(t3, i) for i in (1, 2, 3))))
    s.cmd('reboot'); s.wait(200); rb = s.dump('reboot')
    res.append(('P5 重新開機後最高分還在（EEPROM，七段 %s）' % rb['seg'], rb['seg'] == '___3'))
    # 第二局 1 分 → 排名第二
    s.key(5); s.wait(50); sc2, _ = autoplay(s, 1)
    over2 = None
    for i in range(400):
        d = s.dump('h2')
        if dino(d) is None and hrun(d, 56) < 60: over2 = d; break
        s.wait(20)
    s.key(9); s.wait(100); t4 = s.dump('t4')
    res.append(('P5 第二局分數低：最高分仍是 3（%s）' % t4['seg'], over2 is not None and t4['seg'] == '___3'))
    s.close()

    # ---------- EX：每 5 分變快（Easy） ----------
    s = new(); s.vr(0); s.wait(100); s.key(5); s.wait(50)
    sc, _ = autoplay(s, 5, limit_ms=90000)
    sp = None
    if sc >= 5:
        for i in range(200):
            x = obst(s.dump('e'))
            if x is not None and 50 <= x <= 120: break
            s.wait(10)
        xa = obst(s.dump('ea')); s.wait(360); xb = obst(s.dump('eb'))
        sp = None if xa is None or xb is None else xa - xb
    res.append(('EX 5 分後變快為每 18 ms 一步（360 ms 走 %s 格，應約 20）' % sp, sp is not None and 19 <= sp <= 21))
    s.close()
    s = new(); s.vr(4095); s.wait(100); s.key(5); s.wait(50)
    xa = obst(s.dump('ha')); s.wait(300); xb = obst(s.dump('hb'))
    res.append(('P2 Hard 難度每 10 ms 一步（300 ms 走 %s 格）' % (None if xa is None or xb is None else xa - xb), xa is not None and xb is not None and 28 <= xa - xb <= 32))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


SAY = [
    ('P1 第 0 行標題', '開機畫面第 0 行要印 "Dino Run"，第 1～3 行印 "Easy"、"Normal"、"Hard"（{v}）'),
    ('P1 VR1 選難度', '選到的難度那一行要整行反白（print_line_invert），由 vr_zone(3) 決定：VR1 0→Easy、2048→Normal、4095→Hard（{v}）'),
    ('P1 開機七段', '開機七段要顯示排行榜第 1 名（沒有紀錄是 0，seg_show），LED 全暗（{v}）'),
    ('P1 按 5 離開開機選單', '開機畫面按 5 要離開選單、進入遊戲畫面（選單和反白要消失）'),
    ('P2 地面線', '遊戲畫面 y=56 要有地面線，恐龍 8×8 在 (10,48)（{v}）'),
    ('P2 按 5 開始時', '按 5 開始遊戲的同一次按鍵不能也讓恐龍跳：app_key 用 if (state == 開機) {...} else if (state == 遊戲中) {...}，不要寫成兩個獨立的 if；開始遊戲（start_game）裡也不要呼叫 body_jump，body_jump 是「立刻跳」，只在按 5 跳躍時呼叫（{v}）'),
    ('P2 恐龍要實心', '恐龍要畫實心方塊 fill_rect(10, y, 8, 8, 1)，不是 draw_rect 外框（{v}）'),
    ('P2 障礙物從右邊往左', '障礙物 6×8 在 y=48，從 x=128 往左，Easy 每 20 ms 走 1 格（{v}）'),
    ('P2 按 5 跳起', '按 5 恐龍要往上跳：初速每秒 150 格、重力每秒每秒 300 格（body_jump(&p,150)、body_gravity(&p,300)、body_land(&p,56)），最高約 y=11、1 秒落地（{v}）'),
    ('P2 空中不能再跳', '恐龍在空中時按 5 不能再跳（只有 p.grounded 時才 body_jump）（{v}）'),
    ('P2 Hard 難度', 'Hard 難度障礙物每 10 ms 走 1 格（Normal 15 ms）（{v}）'),
    ('P3 跳過障礙物', '障礙物右邊（x+5）第一次小於 10 時分數 +1，七段 seg_show(分數)（{v}）'),
    ('P3 撞到障礙物', '恐龍和障礙物重疊時要進結算畫面'),
    ('P4 得分時 UART', '每得 1 分要用 UART 送出 "S分數\\n"（link_send(\'S\', score)），在分數 +1 的地方呼叫（模擬器收到的 UART 輸出：{v}；[] 代表完全沒送出：app_init 要 uart_begin(0, 115200)，而且 link_send 要真的有執行到）'),
    ('P4 收到 "pause"', '收到 PAUSE（大小寫都要）要暫停：game_pause(1)、(44,16) 顯示 "PAUSE"、障礙物停住（{v}）。收指令：char w[16]; int a[4]; int n = uart_read_cmd(w, 16, a, 4); if (n >= 0) { if (str_is(w, "PAUSE")) ... }，注意 PAUSE 沒有數字 n = 0，寫 n > 0 會收不到'),
    ('P4 收到 "RESUME"', '收到 RESUME 要繼續，"PAUSE" 消失（{v}）'),
    ('P4 收到 "BEST"', '收到 BEST 要回傳 "BEST 最高分\\n"（{v}）'),
    ('P5 結算畫面', '結算畫面：第 0 行大字 "Game Over"，5×7 小字 (0,24) "Score:n"、(0,40) "1st:"、(0,48) "2nd:"、(0,56) "3rd:"（{v}）'),
    ('P5 結算七段', '結算七段停在這局分數、LED 全暗（{v}）'),
    ('P5 按 9 回開機', '結算按 9 回開機畫面，七段顯示新的最高分（{v}）'),
    ('P5 重新開機後', '最高分要存在 EEPROM：rank_insert 後 eeprom_save(0, top, sizeof top)，開機 eeprom_load（{v}）'),
    ('P5 第二局分數低', '分數比較低的那局不能蓋掉第 1 名（rank_insert）（{v}）'),
    ('P6 跳躍 880Hz', '跳躍 pwm_beep(880, 50)、得分 pwm_beep(1320, 30)（{v}）'),
    ('P6 撞到 220Hz', '撞到障礙物 pwm_beep(220, 300)'),
    ('P6 遊戲中 LED 亮度', '遊戲中每次 app_tick 呼叫 led_bright_all(vr_percent())（{v}）'),
    ('EX 5 分後變快', '每 5 分間隔少 2 ms：Easy 0～4 分 20 ms、5～9 分 18 ms（{v}）'),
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
