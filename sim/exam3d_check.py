#!/usr/bin/env python3
"""第三次上機考 歷屆題重現【Pong】PC 模擬自動驗收：python3 exam3d_check.py answer.c"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, blobs, near, px

POINTS = {'A1': 5, 'A2': 5, 'A3': 20, 'A4': 10, 'A5': 10, 'A6': 10, 'B1': 20, 'B2': 20}


def full(d, x, y, w, h):
    return all(px(d, xx, yy) for yy in range(y, y + h) for xx in range(x, x + w))


def paddle_x(d, y0):
    """y0 = 0（上）或 56（下）：找 16×8 實心擋板的左上 x"""
    if not d: return None
    row = d['lcd'][y0 + 3]
    x = 0; cands = []
    while x < 128:
        if row[x] == '#':
            s = x
            while x < 128 and row[x] == '#': x += 1
            L = x - s
            for a in range(s, x - 15):
                if full(d, a, y0, 16, 8): cands.append((a, L)); break
        x += 1
    exact = [a for a, L in cands if L == 16]
    if exact: return exact[0]
    return cands[0][0] if cands else None


def ball(d):
    if not d: return None
    g = [list(r) for r in d['lcd']]
    for y0 in (0, 56):
        a = paddle_x(d, y0)
        if a is not None:
            for yy in range(y0, y0 + 8):
                for xx in range(a, a + 16): g[yy][xx] = '.'
    dd = dict(d); dd['lcd'] = [''.join(r) for r in g]
    c = [b for b in blobs(dd, 0, 0, 127, 63) if b[2] - b[0] == 7 and b[3] - b[1] == 7 and b[4] >= 20]
    return (c[0][0], c[0][1]) if len(c) == 1 else None


def extra_ink(d):
    """擋板和球以外還有幾個亮點（開機文字、倒數數字沒清掉）"""
    if not d: return 0
    g = [list(r) for r in d['lcd']]
    for y0 in (0, 56):
        a = paddle_x(d, y0)
        if a is not None:
            for yy in range(y0, y0 + 8):
                for xx in range(a, a + 16): g[yy][xx] = '.'
    dd = dict(d); dd['lcd'] = [''.join(r) for r in g]
    total = sum(r.count('#') for r in dd['lcd'])
    for b in blobs(dd, 0, 0, 127, 63):
        if b[2] - b[0] == 7 and b[3] - b[1] == 7: total -= b[4]
    return total


def vr_for(x):  # vr_pos(16) = map 0..4095 → 0..112（四捨五入）
    return max(0, min(4095, round(x * 4095 / 112)))


def pwm_tones(events, t0=0):
    """[(t, hz, 長度ms)]"""
    ev = [(t, v) for t, k, v in events if k == 'PWM' and t >= t0]
    out = []
    for i, (t, hz) in enumerate(ev):
        if hz > 0:
            end = ev[i + 1][0] if i + 1 < len(ev) else None
            out.append((t, hz, None if end is None else end - t))
    return out


def start_game(s, pre_ms):
    s.wait(pre_ms); t = s.t; s.key(5); return t + 20   # 按下後約 20 ms（消抖）才算開始


def check(src):
    s0, err = Sim.build(src, 'e3d')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []
    def new(): return Sim(exe)

    # ---------- S1：開機、倒數 ----------
    s = new(); s.vr(2048); s.wait(300); boot = s.dump('boot')
    l1, l2 = ink(boot, 0, 16, 127, 31), ink(boot, 0, 32, 127, 47)
    res.append(('A1 開機文字在第 1、2 行（%d、%d 點）' % (l1, l2), l1 > 40 and l2 > 25 and ink(boot, 0, 48, 127, 63) == 0))
    res.append(('A1 開機七段全暗（%s）' % boot['seg'], boot['seg'] == '____'))
    t0 = start_game(s, 10)
    s.wait(100); c3 = s.dump('cd3')
    tx, bx, bl = paddle_x(c3, 0), paddle_x(c3, 56), ball(c3)
    mid = lambda d: tuple(d['lcd'][y][52:80] for y in range(22, 42))
    res.append(('A2 按鍵後顯示兩個擋板（上 %s、下 %s）' % (tx, bx), tx == 56 and bx == 56))
    res.append(('A2 中間有倒數數字（%d 點）' % ink(c3, 52, 22, 79, 41), ink(c3, 52, 22, 79, 41) > 12 and bl is None))
    s.vr(0); s.uart('B0'); s.wait(150); lk = s.dump('lock')
    res.append(('A2 倒數期間擋板不能控制（下 %s、上 %s）' % (paddle_x(lk, 56), paddle_x(lk, 0)), paddle_x(lk, 56) == 56 and paddle_x(lk, 0) == 56))
    s.wait(t0 + 1150 - s.t); c2 = s.dump('cd2'); s.wait(t0 + 2150 - s.t); c1 = s.dump('cd1')
    res.append(('A2 倒數 3→2→1 每秒換一次', len({mid(c3), mid(c2), mid(c1)}) == 3 and ink(c1, 52, 22, 79, 41) > 6))
    s.wait(t0 + 2950 - s.t); early = s.dump('early')
    s.wait(t0 + 3060 - s.t); g0 = s.dump('go')
    b0 = ball(g0)
    res.append(('A3 3 秒後才發球（2.95 秒 %s、3.06 秒 %s）' % (ball(early), b0), ball(early) is None and b0 is not None))
    res.append(('A3 球 8×8 從中間 (60,28) 出發（%s）' % (b0,), b0 is not None and near(b0[0], 60, 4) and near(b0[1], 28, 4)))
    sol = None
    if b0:
        sol = sum(1 for yy in range(b0[1], b0[1] + 8) for xx in range(b0[0], b0[0] + 8) if px(g0, xx, yy))
    res.append(('A3 球要實心（%s 點，實心 64 點）' % sol, sol is not None and sol >= 60))
    ex = extra_ink(g0)
    res.append(('A3 遊戲畫面只有擋板和球（多了 %d 個亮點）' % ex, ex == 0))
    s.wait(100); g1 = s.dump('go+100')
    b1 = ball(g1)
    mv = (b1[0] - b0[0], b1[1] - b0[1]) if b0 and b1 else None
    res.append(('A3 斜 45 度、每 20 ms 一步（100 ms 走 %s）' % (mv,), mv is not None and 4 <= abs(mv[0]) <= 6 and 4 <= abs(mv[1]) <= 6))
    res.append(('A4 開始後擋板跟著 VR1（VR=0 → %s）' % paddle_x(g1, 56), paddle_x(g1, 56) == 0))
    s.vr(4095); s.wait(60); r1 = s.dump('vr4095'); s.vr(2048); s.wait(60); r2 = s.dump('vr2048')
    res.append(('A4 VR1 範圍剛好對應 0～112（4095 → %s、2048 → %s）' % (paddle_x(r1, 56), paddle_x(r2, 56)),
                paddle_x(r1, 56) == 112 and near(paddle_x(r2, 56), 56, 1)))
    s.close()

    # ---------- S2：每次開機方向不同 ----------
    dirs = set()
    for i in range(6):
        s = new(); s.vr(2048); t0 = start_game(s, 40 + 97 * i)
        s.wait(t0 + 3060 - s.t); a = ball(s.dump('a')); s.wait(60); b = ball(s.dump('b')); s.close()
        if a and b and a != b: dirs.add(((b[0] > a[0]) - (b[0] < a[0]), (b[1] > a[1]) - (b[1] < a[1])))
    res.append(('A3 方向隨機、每次開機不同（6 次開機出現 %d 種方向 %s）' % (len(dirs), sorted(dirs)), len(dirs) >= 2 and all(dx and dy for dx, dy in dirs)))

    # ---------- S3：下擋板追球（擋板反彈、得分、音效、UART 送出） ----------
    s = new(); s.vr(2048); t0 = start_game(s, 77)
    s.wait(t0 + 3040 - s.t)
    track = []; tx_seen = []
    for i in range(300):                         # 6 秒，每 20 ms 看一次並移動擋板
        d = s.dump('tr%d' % i)
        b = ball(d)
        if b:
            track.append((s.t, b[0], b[1], paddle_x(d, 56), d['seg']))
            s.vr(vr_for(max(0, min(112, b[0] - 4))))
        s.wait(20)
    ys = [y for _, _, y, _, _ in track]
    flips_bot = sum(1 for i in range(1, len(track) - 1) if track[i][2] >= track[i - 1][2] and track[i + 1][2] < track[i][2] and track[i][2] >= 44)
    res.append(('A5 球撞到下擋板往上反彈（反彈 %d 次、最低 y=%s）' % (flips_bot, max(ys) if ys else None), flips_bot >= 2 and ys and max(ys) <= 49))
    xs = [x for _, x, _, _, _ in track]
    flips_x = sum(1 for i in range(1, len(xs) - 1) if (xs[i] - xs[i - 1]) * (xs[i + 1] - xs[i]) < 0)
    res.append(('A5 球撞到左右牆反彈（x 範圍 %s～%s、轉向 %d 次）' % (min(xs) if xs else None, max(xs) if xs else None, flips_x),
                xs and min(xs) >= 0 and max(xs) <= 120 and flips_x >= 1))
    segs = [sg for *_, sg in track]
    bot_scores = [int(sg[2:].replace('_', '0')) for sg in segs if sg[2:].replace('_', '0').lstrip('-').isdigit()]
    res.append(('A6 撞到下擋板下方玩家 +1（七段右兩位最高 %s）' % (max(bot_scores) if bot_scores else None,), bot_scores and max(bot_scores) >= 2))
    tones = pwm_tones(s.events, t0)
    p459 = [L for _, hz, L in tones if hz == 459]
    w226 = [L for _, hz, L in tones if hz == 226]
    res.append(('B2 撞擋板 PWM 459Hz 96ms（%d 次，長度 %s）' % (len(p459), p459[:3]), len(p459) >= 2 and all(L is None or 90 <= L <= 102 for L in p459)))
    res.append(('B2 撞牆 PWM 226Hz 16ms（%d 次，長度 %s）' % (len(w226), w226[:3]), len(w226) >= 1 and all(L is None or 13 <= L <= 20 for L in w226)))
    ut = [(t, v) for t, k, v in s.events if k == 'UART' and t >= t0 + 3100]
    import re as _re
    good = [(t, int(m.group(1))) for t, v in ut for m in [_re.fullmatch(r'B(-?\d+)\n', v)] if m]
    last_bx = track[-1][3] if track else None
    per = (len(good) * 1000.0 / max(1, (s.t - t0 - 3100)))
    res.append(('B1 每 100 ms 用 UART 送出下擋板位置 "B<x>"（%d 筆、每秒 %.1f 筆、例 %s）' % (len(good), per, ut[:2]),
                len(good) >= 20 and 7 <= per <= 13 and all(0 <= v <= 112 for _, v in good)))
    match = 0
    for t, v in good[-10:]:
        cand = [bxp for tt, _, _, bxp, _ in track if tt <= t]
        if cand and cand[-1] is not None and abs(cand[-1] - v) <= 4: match += 1
    res.append(('B1 送出的數字 = 下擋板 x（最後 10 筆有 %d 筆相符）' % match, match >= 7))
    s.close()

    # ---------- S4：漏接扣分、上方 UART ----------
    s = new(); s.vr(0); t0 = start_game(s, 150)
    s.wait(t0 + 3060 - s.t)
    for v, want in (('B30', 82), ('B0', 112), ('B200', 0), ('B112', 0), ('B57', 55)):
        s.uart(v); s.wait(25); d = s.dump('u' + v)
        res.append(('B1 收到 "%s" → 上擋板 x=%d（%s）' % (v, want, paddle_x(d, 0)), paddle_x(d, 0) == want))
    # 下擋板躲開球、上擋板放在 0：讓球碰上下邊
    negs_top = negs_bot = False
    for i in range(200):
        d = s.dump('m%d' % i); b = ball(d)
        if b: s.vr(vr_for(112 if b[0] < 56 else 0)); s.uart('B%d' % (0 if b[0] < 56 else 112))
        sg = d['seg']
        if sg[:2].startswith('-'): negs_top = True
        if sg[2:].startswith('-'): negs_bot = True
        if negs_top and negs_bot: break
        s.wait(40)
    res.append(('A6 碰到上邊上方玩家 -1（七段左兩位出現負分：%s）' % negs_top, negs_top))
    res.append(('A6 碰到下邊下方玩家 -1（七段右兩位出現負分：%s）' % negs_bot, negs_bot))
    tones = pwm_tones(s.events, t0)
    p490 = [L for _, hz, L in tones if hz == 490]
    res.append(('B2 失分 PWM 490Hz 257ms（%d 次，長度 %s）' % (len(p490), p490[:3]), len(p490) >= 2 and all(L is None or 250 <= L <= 265 for L in p490)))
    d = s.dump('end'); b = ball(d); s.wait(300); b2 = ball(s.dump('end2'))
    res.append(('B2 音效不會卡住遊戲（球照常移動）', b is not None and b2 is not None and b != b2))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


SAY = [
    ('A1 開機文字', '開機畫面第 1 行要印 "Press any key"、第 2 行 "to start"（y=16、y=32，靠左 8×16）（{v}）'),
    ('A1 開機七段全暗', '開機畫面七段要全暗（{v}）'),
    ('A2 按鍵後顯示兩個擋板', '按任意鍵後要畫兩個 16×8 實心擋板：上 (56,0)、下 (56,56)（{v}）'),
    ('A2 中間有倒數數字', '倒數時畫面中間 (60,24) 要用 8×16 字印 3、2、1，倒數時不能出現球（{v}）'),
    ('A2 倒數期間擋板不能控制', '倒數期間轉 VR1 或 UART 收到資料，擋板都要留在 x=56 不動（{v}）'),
    ('A2 倒數 3→2→1', '倒數數字要每 1 秒換一次：3 → 2 → 1（cd_left_s 無條件進位）'),
    ('A3 3 秒後才發球', '倒數 3 秒結束才出現球，之前不能有球（{v}）'),
    ('A3 球 8×8 從中間', '發球時球（8×8 實心）左上角要在 (60,28)（{v}）'),
    ('A3 球要實心', '球要畫實心：ball_draw(&b) 或 fill_rect(b.x, b.y, 8, 8, 1)，不是 draw_rect 外框（{v}）'),
    ('A3 遊戲畫面只有擋板和球', '倒數結束後遊戲畫面只能畫兩個擋板和球，開機文字、倒數數字都不能再畫（app_draw 依狀態只畫目前畫面）；畫面上多餘的東西會黏住球（{v}）'),
    ('A3 斜 45 度', '球要斜 45 度走，每 20 ms 走一步（x、y 各 ±1），100 ms 應該走 5 格（{v}）'),
    ('A3 方向隨機', '發球方向要從 4 個斜方向隨機選，每次開機（按鍵時間不同）結果要不同（{v}）'),
    ('A4 開始後擋板跟著 VR1', '遊戲中下方擋板 x = vr_pos(16)：VR1=0 時 x=0（{v}）'),
    ('A4 VR1 範圍剛好對應', 'VR1 範圍要剛好對應擋板 0～112：4095 → 112、2048 → 56（{v}）'),
    ('A5 球撞到下擋板', '球碰到下擋板要往上反彈（推回 y=48、dy 反向），不能穿過擋板（{v}）。ball_paddle 回傳 1 時已經反彈好了，不要再寫 ball.dy = -ball.dy 或改 ball.y，會把反彈抵消'),
    ('A5 球撞到左右牆', '球碰到左右牆（x≤0 或 x≥120）要反彈，不能跑出畫面（{v}）。ball_walls 已經反彈好了，不要再寫 ball.dx = -ball.dx'),
    ('A6 撞到下擋板下方玩家 +1', '球撞到下擋板時下方玩家 +1，七段右兩位顯示下方分數（seg_pair_signed）（{v}）'),
    ('A6 碰到上邊', '球碰到上邊（y≤0）上方玩家要 -1，七段左兩位顯示（例 "-100"）（{v}）'),
    ('A6 碰到下邊', '球碰到下邊（y≥56）下方玩家要 -1，七段右兩位顯示（例 "00-1"）（{v}）'),
    ('B1 每 100 ms', '遊戲中每 100 ms 要用 UART 送出下擋板位置，格式 "B" 接數字接換行（link_send(\'B\', x)）（{v}）'),
    ('B1 送出的數字', 'UART 送出的數字要等於下擋板目前的 x（{v}）'),
    ('B1 收到', '收到 UART 一行 "B數字" 時上方擋板 x = 112 - 數字，超出範圍夾在 0～112（{v}）'),
    ('B2 撞擋板', '撞到擋板要 pwm_beep(459, 96)（{v}）'),
    ('B2 撞牆', '撞到左右牆要 pwm_beep(226, 16)（{v}）'),
    ('B2 失分', '碰到上下邊（扣分）要 pwm_beep(490, 257)（{v}）'),
    ('B2 音效不會卡住', '播音效時遊戲不能卡住，球要照常移動'),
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
