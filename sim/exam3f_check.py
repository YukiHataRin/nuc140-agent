#!/usr/bin/env python3
"""第三次上機考模擬題 F【Catch Star】PC 模擬自動驗收：python3 exam3f_check.py answer.c"""
import sys, os, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, blobs, near, px, hrun

POINTS = {'P1': 15, 'P2': 20, 'P3': 15, 'P4': 20, 'P5': 15, 'P6': 5, 'EX': 10}


def basket(d):
    """籃子 (x, 寬, 點數)：y 58～61 的區塊"""
    if not d: return None
    for b in blobs(d, 0, 56, 127, 63):
        if b[1] >= 57 and b[3] <= 62 and b[2] - b[0] + 1 >= 6: return (b[0], b[2] - b[0] + 1, b[4])
    return None


def star(d):
    """星星 (x, y, 點數)：籃子以外、寬高 3～4 的區塊"""
    if not d: return None
    for b in blobs(d, 0, 0, 127, 63):
        w, h = b[2] - b[0] + 1, b[3] - b[1] + 1
        if 3 <= w <= 4 and 1 <= h <= 4 and not (b[1] >= 57 and w > 4): return (b[0], b[1], b[4])
    return None


def segn(d):
    s = d['seg'].replace('_', '')
    return int(s) if s.isdigit() else None


def uart_out(s):
    return [v for t, k, v in s.events if k == 'UART']


def place(s, bx, w=16):
    rng = 128 - w
    bx = max(0, min(rng, bx))
    s.vr(round(bx * 4095 / rng))


def autoplay(s, target, limit_ms=60000, w=16):
    t_end = s.t + limit_ms; sc = segn(s.dump('a0')) or 0
    while s.t < t_end and sc < target:
        d = s.dump('ap'); st = star(d); bk = basket(d)
        if bk: w = bk[1]
        if st: place(s, st[0] + 2 - w // 2, w)
        s.wait(20)
        sc = segn(s.dump('a1')) or sc
    return sc


def miss_one(s, limit_ms=8000):
    lives_led = s.dump('m0')['led']; t_end = s.t + limit_ms
    while s.t < t_end:
        d = s.dump('m'); st = star(d)
        if st: place(s, 0 if st[0] > 60 else 112)
        if d['led'] != lives_led: return d
        s.wait(20)
    return None


def check(src):
    s0, err = Sim.build(src, 'e3f')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []
    def new(): return Sim(exe)

    s = new(); s.vr(0); s.wait(300); t0 = s.dump('t0')
    res.append(('P1 開機第 0 行 "Catch Star"、第 2 行 "Press 5"（%d/%d 點，第 1 行 %d 點）' % (ink(t0, 0, 0, 127, 15), ink(t0, 0, 32, 127, 47), ink(t0, 0, 16, 127, 31)),
                ink(t0, 0, 0, 127, 15) > 30 and ink(t0, 0, 32, 127, 47) > 20 and ink(t0, 0, 16, 127, 31) == 0))
    res.append(('P1 開機七段顯示最高分 0（%s）、LED 0000（%s）' % (t0['seg'], t0['led']), t0['seg'] == '___0' and t0['led'] == '0000'))
    s.key(5); s.wait(100); g = s.dump('g')
    bk, st = basket(g), star(g)
    res.append(('P1 按 5 開始遊戲（籃子 %s、星星 %s）' % (bk, st), bk is not None and st is not None and ink(g, 0, 0, 127, 15) < 40))
    res.append(('P3 開始時生命 3：LED 1110（%s）' % g['led'], g['led'] == '1110'))
    # 籃子跟著 VR1
    xs = []
    for v in (0, 2048, 4095):
        s.vr(v); s.wait(60); b = basket(s.dump('v'))
        xs.append(b[0] if b else None)
    res.append(('P2 籃子 16×4 實心在 y=58（%s）' % (bk,), bk is not None and bk[1] == 16 and bk[2] >= 60))
    res.append(('P2 籃子跟著 VR1：0→%s、2048→%s、4095→%s（應 0、約 56、112）' % tuple(xs),
                xs[0] == 0 and xs[1] is not None and 52 <= xs[1] <= 60 and xs[2] == 112))
    # 星星往下掉
    a = star(s.dump('fa')); s.wait(300); b = star(s.dump('fb'))
    dy = None if not a or not b else b[1] - a[1]
    res.append(('P2 星星 4×4 實心、每 30 ms 往下 1 格（300 ms 走 %s 格，星星 %s）' % (dy, a),
                a is not None and a[2] >= 15 and dy is not None and 9 <= dy <= 11))
    # 接 3 顆
    sc = autoplay(s, 3)
    ut = uart_out(s)
    res.append(('P3 接到星星分數 +1、七段顯示分數（接到 %s 顆）' % sc, sc >= 3))
    res.append(('P4 接到星星 UART 送 "C分數"（%s）' % ut[:4], 'C1\n' in ut and 'C2\n' in ut and 'C3\n' in ut))
    hz = set(v for t, k, v in s.events if k == 'PWM')
    # 指令
    s.uart('speed 5'); s.wait(60)
    a = star(s.dump('sa')); s.wait(200); b = star(s.dump('sb'))
    dy5 = None if not a or not b or b[1] < a[1] else b[1] - a[1]
    ut = uart_out(s)
    res.append(('P4 收到 "speed 5" 回 "OK 5"、下落變每 10 ms 一格（回覆 %s，200 ms 走 %s 格）' % (ut[-1:], dy5), 'OK 5\n' in ut and dy5 is not None and 17 <= dy5 <= 22))
    s.uart('SPEED 9'); s.wait(60); ut = uart_out(s)
    res.append(('P4 收到 "SPEED 9" 回 "ERR"（%s）' % ut[-1:], ut[-1:] == ['ERR\n']))
    s.uart('SPEED 3'); s.wait(60)
    s.uart('life'); s.wait(60); ut = uart_out(s)
    res.append(('P4 收到 "LIFE" 回 "LIFE 3"（%s）' % ut[-1:], 'LIFE 3\n' in ut))
    # 漏接
    t_m = s.t; d1 = miss_one(s)
    ut = uart_out(s)
    res.append(('P3 漏接生命 −1：LED 1100（%s）' % (d1['led'] if d1 else None), d1 is not None and d1['led'] == '1100'))
    res.append(('P4 漏接 UART 送 "M剩下生命"（%s）' % ut[-2:], 'M2\n' in ut))
    pw = [v for t, k, v in s.events if k == 'PWM' and t >= t_m]
    res.append(('P6 接到 1000 Hz、漏接 300 Hz PWM 音效（%s / %s）' % (sorted(hz), sorted(set(pw))), 1000 in hz and 300 in pw))
    d2 = miss_one(s); d3 = miss_one(s); s.wait(100); ov = s.dump('over')
    res.append(('P3 生命歸 0 進結算畫面（LED %s→%s，第 0 行 %d 點）' % (d2['led'] if d2 else None, ov['led'], ink(ov, 0, 0, 127, 15)),
                d2 is not None and d2['led'] == '1000' and ov['led'] == '0000' and star(ov) is None and basket(ov) is None and ink(ov, 0, 0, 127, 15) > 30))
    res.append(('P5 結算畫面 "Game Over"、(0,24) Score、(0,40) Best（%d/%d/%d 點，y32 %d 點）' % (ink(ov, 0, 0, 127, 15), ink(ov, 0, 24, 60, 31), ink(ov, 0, 40, 60, 47), ink(ov, 0, 32, 127, 39)),
                ink(ov, 0, 0, 127, 15) > 30 and ink(ov, 0, 24, 60, 31) > 15 and ink(ov, 0, 40, 60, 47) > 15 and ink(ov, 0, 32, 127, 39) == 0))
    res.append(('P5 結算七段停在這局分數 3（%s）' % ov['seg'], ov['seg'] == '___3'))
    s.uart('LIFE'); s.wait(60); ut = uart_out(s)
    res.append(('P4 結算畫面也回應 "LIFE"（%s）' % ut[-1:], 'LIFE 0\n' in ut))
    s.key(9); s.wait(100); t1 = s.dump('t1')
    res.append(('P5 按 9 回開機、七段顯示最高分 3（%s）' % t1['seg'], t1['seg'] == '___3' and ink(t1, 0, 0, 127, 15) > 30))
    s.cmd('reboot'); s.wait(200); rb = s.dump('rb')
    res.append(('P5 重新開機後最高分還在（EEPROM，七段 %s）' % rb['seg'], rb['seg'] == '___3'))
    s.key(5); s.wait(60); autoplay(s, 1); miss_one(s); miss_one(s); miss_one(s); s.wait(100); s.key(9); s.wait(100); t2 = s.dump('t2')
    res.append(('P5 第二局分數低不能蓋掉最高分（七段 %s）' % t2['seg'], t2['seg'] == '___3'))
    s.close()

    # EX：5 分後籃子寬 12
    s = new(); s.vr(0); s.wait(100); s.key(5); s.wait(60)
    sc = autoplay(s, 5, limit_ms=90000); s.wait(40); bk = basket(s.dump('ex'))
    s.vr(4095); s.wait(60); bk2 = basket(s.dump('ex2'))
    res.append(('EX 5 分後籃子變窄成 12、最右貼齊 x=127（分數 %s，寬 %s，最右左上 %s）' % (sc, bk[1] if bk else None, bk2[0] if bk2 else None),
                sc >= 5 and bk is not None and bk[1] == 12 and bk2 is not None and bk2[0] == 116))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


SAY = [
    ('P1 開機第 0 行', '開機畫面第 0 行靠左印 "Catch Star"，第 2 行印 "Press 5"，第 1 行空白（{v}）'),
    ('P1 開機七段', '開機七段顯示 EEPROM 裡的最高分（沒有紀錄是 0，seg_show），LED 全暗 led_mask(0)（{v}）'),
    ('P1 按 5 開始', '按 5 進入遊戲畫面：開機文字消失，畫面上有籃子和星星（{v}）'),
    ('P3 開始時生命 3', '開始遊戲生命 3，LED 靠左亮 3 顆 led_count(3) → 1110（{v}）'),
    ('P2 籃子 16×4', '籃子 16×4 實心 fill_rect(x, 58, 寬, 4, 1)（{v}）'),
    ('P2 籃子跟著 VR1', '籃子左上 x = vr_pos(籃子寬)：VR1 0 → 0、4095 → 112，中間等比例，每次畫都重新讀（{v}）'),
    ('P2 星星 4×4', '星星 4×4 實心 fill_rect(x, y, 4, 4, 1)，從 y=0、x=rand_int(0,124) 出發，速度 3 時每 30 ms 往下 1 格（every(&t, 60 - 10*speed)）（{v}）'),
    ('P3 接到星星', '星星矩形和籃子矩形重疊（rect_overlap）就算接到：分數 +1、seg_show(分數)、星星回到 y=0 新的隨機 x（{v}）'),
    ('P4 接到星星 UART', '接到星星時 link_send(\'C\', 分數)，送出 "C3\\n" 這種格式（{v}）'),
    ('P4 收到 "speed 5"', '收指令：char w[16]; int a[2]; int n = uart_read_cmd(w, 16, a, 2); if (n >= 0) { if (str_is(w, "SPEED")) ... }。SPEED n（1～5）→ 間隔 60 − 10×n ms，回 uart_printf("OK %d\\n", n)；n 是數字個數，a[0] 才是速度（{v}）'),
    ('P4 收到 "SPEED 9"', 'SPEED 後面的數字不在 1～5 → 不改速度，回 "ERR\\n"（{v}）'),
    ('P4 收到 "LIFE"', 'LIFE → uart_printf("LIFE %d\\n", 生命)。注意 LIFE 沒有數字，uart_read_cmd 回傳 0，要用 n >= 0 判斷（{v}）'),
    ('P3 漏接生命', '星星左上 y 超過 63 算漏接：生命 −1、led_count(生命)、星星回到上方（{v}）'),
    ('P4 漏接 UART', '漏接時 link_send(\'M\', 剩下的生命)（{v}）'),
    ('P6 接到 1000 Hz', '接到 pwm_beep(1000, 40)、漏接 pwm_beep(300, 200)（{v}）'),
    ('P3 生命歸 0', '生命 0 → 結算畫面：清掉籃子和星星，LED 全暗 led_mask(0)（{v}）'),
    ('P5 結算畫面', '結算畫面：第 0 行 print_line(0, "Game Over")，draw_text5x7(0, 24, "Score:n")、draw_text5x7(0, 40, "Best:n")（{v}）'),
    ('P5 結算七段', '結算七段停在這局分數 seg_show(分數)（{v}）'),
    ('P4 結算畫面也回應', 'UART 指令在任何畫面都要處理：uart_read_cmd 放在 app_tick 最前面，不要放在只有遊戲中才會執行的地方（{v}）'),
    ('P5 按 9 回開機', '結算按 9 回開機畫面，七段顯示新的最高分（{v}）'),
    ('P5 重新開機後', '最高分存在 EEPROM 位址 0：破紀錄時 eeprom_write_int(0, best)，app_init 用 best = eeprom_read_int(0, 0) 讀回（{v}）'),
    ('P5 第二局分數低', '分數比最高分低時不能寫入 EEPROM（if (score > best)）（{v}）'),
    ('EX 5 分後籃子變窄', '籃子寬 = 16 − 4 × (分數 / 5)，最少 8；位置用 vr_pos(目前寬度)，最右時左上 x = 128 − 寬（{v}）'),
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
