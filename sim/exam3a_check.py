#!/usr/bin/env python3
"""第三次上機考模擬題 A【Brick Breaker】PC 模擬自動驗收：python3 exam3a_check.py answer.c"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, blobs, bitmap_match, near, has_freq, px

POINTS = {'P1': 20, 'P2': 20, 'P3': 15, 'P4': 10, 'P5': 20, 'P6': 5, 'EX': 10}

def paddle(d):
    best = None
    for y in (60, 61):
        xs = [x for x in range(128) if px(d, x, y)]
        runs = []; s = None
        for x in range(129):
            on = x < 128 and px(d, x, y)
            if on and s is None: s = x
            if not on and s is not None: runs.append((s, x - 1)); s = None
        for a, b in runs:
            if 12 <= b - a + 1 <= 20: best = a
        if best is not None: return best
    return None

def bricks(d):
    return sorted((b[0], b[1]) for b in blobs(d, 0, 0, 127, 22) if 11 <= b[2] - b[0] + 1 <= 17 and 3 <= b[3] - b[1] + 1 <= 5)

def ball(d):
    c = [b for b in blobs(d, 0, 0, 127, 59) if b[2] - b[0] <= 2 and b[3] - b[1] <= 2 and b[4] <= 6]
    return (c[0][0], c[0][1]) if len(c) == 1 else None

def vr_for(x):  # 讓 vr_map(0,112) 得到 x 的 VR1 值
    return min(4095, (x * 4095 + 111) // 112)

def check(src):
    s0, err = Sim.build(src, 'e3a')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []
    def new(): return Sim(exe)

    # ---------- S1：開機、P2 畫面、擋板 ----------
    s = new(); s.vr(2048); s.wait(300); boot = s.dump('boot')
    res.append(('P1 開機上方有 brick_logo 圖（相符 %d%%）' % int(bitmap_match(boot, 'brick_logo') * 100), bitmap_match(boot, 'brick_logo') >= 0.9))
    res.append(('P1 文字在第 2、3 行（%d 點）' % ink(boot, 0, 32, 127, 63), ink(boot, 0, 32, 127, 47) > 30 and ink(boot, 0, 48, 127, 63) > 30))
    res.append(('P1 開機七段全暗、LED 全暗', boot['seg'] == '____' and boot['led'] == '0000'))
    s.key(7); s.wait(200); st = s.dump('start')
    B = bricks(st)
    res.append(('P1 按任意鍵進入遊戲', bitmap_match(st, 'brick_logo') < 0.5))
    want = sorted((1 + 16 * c, 2 + 6 * r) for r in range(3) for c in range(8))
    okb = len(B) == 24 and all(abs(a[0] - b[0]) <= 1 and abs(a[1] - b[1]) <= 1 for a, b in zip(B, want))
    res.append(('P2 3 排 8 塊磚（找到 %d 塊）' % len(B), okb))
    p_mid = paddle(st)
    s.vr(0); s.wait(100); d0 = s.dump('vr0'); s.vr(4095); s.wait(100); d1 = s.dump('vr4095')
    res.append(('P2 擋板跟著 VR1（VR=0→x %s、2048→x %s、4095→x %s）' % (paddle(d0), p_mid, paddle(d1)),
                near(paddle(d0), 0, 1) and near(p_mid, 56, 2) and near(paddle(d1), 112, 1)))
    res.append(('P2 七段分數 0、LED 1110（七段 %s LED %s）' % (st['seg'], st['led']), st['seg'] == '___0' and st['led'] == '1110'))
    bw = ball(d1)
    res.append(('P3 球在擋板正上方等待（%s）' % (bw,), bw is not None and near(bw[0], 119, 1) and near(bw[1], 58, 1)))
    s.close()

    # ---------- S2：中間發射、打磚、擋板反彈、音效 ----------
    s = new(); s.vr(2048); s.wait(200); s.key(3); s.wait(200); t0 = s.t
    s.key(5, 30); s.wait(220); a = s.dump('fly')
    ba = ball(a)
    res.append(('P3 按 5 發射往右上、每秒 40 格（0.25 秒後在 %s）' % (ba,), ba is not None and 69 <= ba[0] <= 77 and 44 <= ba[1] <= 52))
    s.wait(1200 - (s.t - t0)); b = s.dump('brick')
    Bb = bricks(b)
    gone = (97, 14) not in [(x, y) for x, y in Bb] and not any(abs(x - 97) <= 1 and abs(y - 14) <= 1 for x, y in Bb)
    res.append(('P3 球打到磚塊會消失並加分（剩 %d 塊、七段 %s）' % (len(Bb), b['seg']), len(Bb) == 23 and gone and b['seg'].strip('_') == '10'))
    snd = s.sounds(t0, s.t)
    res.append(('P4 打掉最下排磚 PWM 659Hz', has_freq(snd, 659)))
    s.vr(vr_for(100)); s.wait(2350 - (s.t - t0)); c = s.dump('bounce')
    bc = ball(c); snd2 = s.sounds(t0 + 1200, s.t)
    res.append(('P3 碰到擋板會往上反彈（%s）' % (bc,), bc is not None and bc[1] < 56 and c['led'] == '1110'))
    res.append(('P4 碰到擋板 PWM 523Hz', has_freq(snd2, 523)))
    s.wait(300); e = s.dump('after')
    res.append(('P4 音效不會一直響（80 ms 後關掉）', e['pwm'] == 0 or not has_freq([(0, 0, e['pwm'])], 523)))
    s.close()

    # ---------- S3：牆壁反彈 ----------
    s = new(); s.vr(4095); s.wait(200); s.key(2); s.wait(200)
    s.key(5, 30); s.wait(500); w = s.dump('wall'); bw2 = ball(w)
    res.append(('P3 碰到右牆反彈（0.5 秒後在 %s）' % (bw2,), bw2 is not None and 108 <= bw2[0] <= 118 and 33 <= bw2[1] <= 42))
    s.close()

    # ---------- S4：漏接、暫停 ----------
    s = new(); s.vr(2048); s.wait(200); s.key(4); s.wait(200); t0 = s.t
    s.key(5, 30); s.wait(300); s.vr(0); s.wait(2700 - (s.t - t0)); m = s.dump('miss')
    bm = ball(m); snd = s.sounds(t0, s.t)
    res.append(('P5 漏接後 LED 從右邊熄一顆（%s）' % m['led'], m['led'] == '1100'))
    res.append(('P5 漏接後球回到擋板上方等待（%s）' % (bm,), bm is not None and near(bm[0], 7, 1) and near(bm[1], 58, 1)))
    res.append(('P4 漏接 PWM 262Hz', has_freq(snd, 262)))
    s.key(5, 30); s.wait(300); s.pb15(); s.wait(30); p1 = s.dump('pause1'); s.vr(4095); s.wait(500); p2 = s.dump('pause2')
    pause_ink = ink(p1, 30, 30, 100, 49) - ink(m, 30, 30, 100, 49)
    res.append(('P5 PB15 暫停：中間顯示 PAUSE（%d 點）' % pause_ink, pause_ink >= 25))
    res.append(('P5 暫停時球和擋板都不動', ball(p1) is not None and ball(p1) == ball(p2) and paddle(p1) == paddle(p2) and p2['pwm'] == 0))
    s.pb15(); s.wait(300); p3 = s.dump('resume')
    res.append(('P5 再按 PB15 繼續', ball(p3) is not None and ball(p3) != ball(p2) and ink(p3, 30, 30, 100, 49) < pause_ink))
    s.close()

    # ---------- S6：失敗 ----------
    s = new(); s.vr(2048); s.wait(200); s.key(6); s.wait(200)
    for i in range(3):
        s.vr(2048); s.wait(100); s.key(5, 30); s.wait(300); s.vr(0); s.wait(2600)
    f = s.dump('lose')
    big = ink(f, 0, 16, 127, 31); small = ink(f, 0, 48, 127, 56)
    res.append(('P6 失敗畫面：第 1 行大字 Game Over、下方小字分數（%d/%d 點）' % (big, small), big > 40 and small > 15 and ink(f, 0, 0, 127, 15) == 0 and f['led'] == '0000'))
    seg_f = f['seg']; s.wait(1000); f2 = s.dump('lose2', lcd=False)
    res.append(('P6 結束後七段停在分數（%s）' % seg_f, seg_f.strip('_') != '' and f2['seg'] == seg_f))
    s.key(1); s.wait(200); g = s.dump('back')
    res.append(('P6 結算後按鍵回開機畫面', bitmap_match(g, 'brick_logo') >= 0.9))
    s.close()

    # ---------- S5：自動玩到全部打完（勝利、EX 球速） ----------
    s = new(); s.vr(2048); s.wait(200); s.key(8); s.wait(100)
    speeds = {0: [], 1: [], 2: []}; prev = None; won = None; jit = 0; last_n = 24
    for it in range(6000):
        s.wait(40); d = s.dump('a')
        nb = len(bricks(d))
        if ink(d, 0, 0, 127, 15) == 0 and ink(d, 0, 16, 127, 31) > 40: won = d; break
        b0 = ball(d); pd = paddle(d)
        if b0 is None: prev = None; continue
        if pd is not None and b0 == (pd + 7, 58): s.key(5, 30); prev = None; continue
        jit = (jit + 1) % 7
        s.vr(vr_for(max(0, min(112, b0[0] - 7 + (1 if jit < 3 else 0)))))
        if prev and prev[3] == nb and nb == last_n:
            dt = s.t - prev[0]; mv = max(abs(b0[0] - prev[1]), abs(b0[1] - prev[2]))
            if 40 <= dt <= 80 and 0 < mv <= 8:
                lvl = 0 if 24 - nb < 8 else (1 if 24 - nb < 16 else 2)
                speeds[lvl].append((mv, dt))
        prev = (s.t, b0[0], b0[1], nb); last_n = nb
    snd = s.sounds(0, 1 << 31, ('PWM', 'TONE'))
    if won:
        res.append(('P6 勝利畫面：第 1 行大字 Clear!、下方小字分數', ink(won, 0, 48, 127, 56) > 15))
        s.wait(2500)
        win_t = won['t']
        mel = [v for t, k, v in s.events if k in ('PWM', 'TONE') and t >= win_t - 1000 and v]
        res.append(('P6 勝利後播放音樂（%d 個音）' % len(mel), has_freq([(0, 0, v) for v in mel], 1319) and has_freq([(0, 0, v) for v in mel], 880)))
    else:
        res.append(('P6 自動遊玩打不完 24 塊磚（看不到勝利畫面）', False))
    def med(v): return (sum(a for a, _ in v) * 1000.0 / sum(b for _, b in v)) if len(v) >= 5 else None
    m0, m1, m2 = med(speeds[0]), med(speeds[1]), med(speeds[2])
    fmt = lambda v: '-' if v is None else '%d' % v
    res.append(('EX 打掉 8 塊後每秒 50 格、16 塊後約 67 格（量到 %s/%s/%s 格每秒）' % (fmt(m0), fmt(m1), fmt(m2)),
                m1 is not None and m2 is not None and 45 <= m1 <= 56 and 60 <= m2 <= 75 and (m0 is None or m0 <= 44)))
    s.close()
    return res

def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'

SAY = [
    ('P1 開機上方有 brick_logo', '開機畫面上方沒有正確顯示 128×24 的 brick_logo 圖（要畫在 (0,0)）'),
    ('P1 文字在第 2、3 行', '開機畫面第 2 行要顯示 "Brick Breaker"、第 3 行 "Press any key"（y=32、y=48，靠左）'),
    ('P1 開機七段全暗', '開機畫面七段要全暗、LED 全暗'),
    ('P1 按任意鍵進入遊戲', '開機後按任意鍵沒有進入遊戲（看不到磚塊）'),
    ('P2 3 排 8 塊磚', '磚塊位置不對：3 排各 8 塊，每塊 14×4 實心，左上角 (1+16c, 2+6r)（{v}）'),
    ('P2 擋板跟著 VR1', '擋板沒有跟著 VR1：擋板 16×2 在 y=60，x = vr_map(0,112)，VR1 最左 x=0、最右 x=112（{v}）'),
    ('P2 七段分數 0', '進入遊戲時七段要顯示分數 0（靠右）、LED 1110（{v}）'),
    ('P3 球在擋板正上方等待', '球等待發射時要在 (擋板x+7, 58)，跟著擋板動（{v}）'),
    ('P3 按 5 發射', '按 5 發射後球要往右上 45 度、每 25 ms 走 1 格（x+1、y-1）（{v}）'),
    ('P3 球打到磚塊', '球打到磚塊時那塊磚要消失、球反彈、最下排 +10 分（{v}）'),
    ('P3 碰到擋板', '球掉到擋板上（球 y=58、往下、和擋板重疊）要往上反彈，現在沒有彈起來（{v}）'),
    ('P3 碰到右牆', '球碰到右牆（x 超過 126）要反彈往左（{v}）'),
    ('P4 打掉最下排', '打掉最下排磚時要用 PWM 發出 659 Hz（pwm_tone(659)，80 ms 後 pwm_off）'),
    ('P4 碰到擋板 PWM', '球碰到擋板時要用 PWM 發出 523 Hz（80 ms）'),
    ('P4 音效不會一直響', 'PWM 音效響完 80 ms 要 pwm_off()，現在一直響'),
    ('P4 漏接 PWM', '漏接時要用 PWM 發出 262 Hz（300 ms）'),
    ('P5 漏接後 LED', '球掉到擋板下面（y>61）要扣一條命，LED 從右邊熄一顆（{v}）'),
    ('P5 漏接後球回到', '漏接後球要回到擋板上方 (擋板x+7, 58) 等待按 5（{v}）'),
    ('P5 PB15 暫停：中間顯示', '按 PB15 要暫停，並在第 2 行置中 (44,32) 顯示 "PAUSE"（{v}）'),
    ('P5 暫停時球和擋板都不動', '暫停時球、擋板（不跟 VR1）、PWM 聲音都要停住'),
    ('P5 再按 PB15 繼續', '再按一次 PB15 要繼續遊戲，"PAUSE" 消失'),
    ('P6 失敗畫面', '生命歸 0 要清空畫面，第 1 行大字 "Game Over"，(0,48) 用 5×7 小字 "Score:分數"，LED 0000（{v}）'),
    ('P6 結束後七段停在分數', '結算後七段要停在最後分數（{v}）'),
    ('P6 結算後按鍵回開機', '結算畫面按 1～9 要回到開機畫面'),
    ('P6 勝利畫面', '24 塊磚打完要清空畫面，第 1 行大字 "Clear!"，(0,48) 小字 "Score:分數"'),
    ('P6 勝利後播放音樂', '勝利時要用 melody_play 播給愛麗絲前 9 個音（1319、1245、…、880 Hz）（{v}）'),
    ('P6 自動遊玩打不完', '一直接球打了很久都沒有出現勝利畫面（24 塊磚全打掉要進勝利畫面）'),
    ('EX 打掉 8 塊後', '球速要隨打掉的磚數變快：0～7 塊每 25 ms 一步、8～15 塊每 20 ms、16 塊以上每 15 ms（{v}）'),
]

if __name__ == '__main__':
    r = check(sys.argv[1])
    if r is None: sys.exit(1)
    pts = {}
    for n, ok in r:
        print(('PASS ' if ok else 'FAIL ') + n)
        st = stage_of(n); pts.setdefault(st, True); pts[st] = pts[st] and ok
    total = sum(POINTS[k] for k, v in pts.items() if v and k in POINTS)
    print(' '.join('%s=%d' % (k, POINTS[k] if pts.get(k) else 0) for k in POINTS), 'total=%d/100' % total)
