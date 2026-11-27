#!/usr/bin/env python3
"""第三次上機考模擬題 G【Link Meter】PC 模擬自動驗收：python3 exam3g_check.py answer.c"""
import sys, os, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, px, region

POINTS = {'P1': 15, 'P2': 20, 'P3': 15, 'P4': 20, 'P5': 15, 'P6': 5, 'EX': 10}


def bar(d, y):
    """從 x=0 往右連續亮的長度"""
    n = 0
    while n < 128 and px(d, n, y): n += 1
    return n


def vr_of(v): return round(v * 4095 / 100)


def tx(s): return [v for t, k, v in s.events if k == 'UART']


def hold(s, ms, remote=None, step=200):
    """等 ms 毫秒；remote 不是 None 時每 step 送一次 "L對方值" 保持連線"""
    end = s.t + ms
    while s.t < end:
        if remote is not None: s.uart('L%d' % remote)
        s.wait(min(step, end - s.t))


def leds(s, ms, remote=None):
    out = []; end = s.t + ms; k = 0
    while s.t < end:
        if remote is not None and k % 8 == 0: s.uart('L%d' % remote)
        out.append(s.dump('l', lcd=False)['led']); s.wait(25); k += 1
    return out


def blinking(seq):
    tr = sum(1 for a, b in zip(seq, seq[1:]) if a != b)
    half = seq[len(seq) // 2:]
    return '1111' in half and '0000' in half and all(x in ('1111', '0000') for x in seq) and tr >= 2, tr


def check(src):
    s0, err = Sim.build(src, 'e3g')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []
    def new(): return Sim(exe)

    s = new(); s.vr(0); s.wait(400); d0 = s.dump('d0')
    t_reg0, a_reg0 = region(d0, 0, 56, 38, 63), region(d0, 40, 56, 86, 63)
    s.vr(2048); s.wait(300); d1 = s.dump('d1'); s.vr(4095); s.wait(300); d2 = s.dump('d2')
    res.append(('P1 第 0 行 "Link Meter"（%d 點）' % ink(d0, 0, 0, 127, 15), ink(d0, 0, 0, 127, 15) > 30))
    res.append(('P1 本機數值 0～100：七段 VR0→%s、2048→%s、4095→%s（應 0、50、100）' % (d0['seg'], d1['seg'], d2['seg']),
                d0['seg'] == '___0' and d1['seg'] == '__50' and d2['seg'] == '_100'))
    res.append(('P1 本機長條 (0,20) 寬＝數值：%s/%s/%s（應 0、50、100）' % (bar(d0, 24), bar(d1, 24), bar(d2, 24)),
                bar(d0, 24) == 0 and bar(d1, 24) == 50 and bar(d2, 24) == 100 and px(d2, 50, 20) and px(d2, 50, 27) and not px(d2, 50, 19) and not px(d2, 50, 28)))
    ut = tx(s)
    res.append(('P2 開機送一次、改變時送 "L數值"（%s）' % ut[:6], bool(ut) and ut[0] in ('L0\n', 'L50\n') and 'L0\n' in ut and 'L50\n' in ut and 'L100\n' in ut))
    n0 = len(tx(s)); s.wait(1000); n1 = len(tx(s))
    res.append(('P2 數值沒變時不送（1 秒內送了 %d 筆）' % (n1 - n0), n1 == n0))
    t_a = s.t; n0 = len(tx(s)); v = 0
    for i in range(100):
        v = (v + 37) % 4096; s.vr(v); s.wait(10)
    s.wait(250); sent = tx(s)[n0:]
    res.append(('P2 最快每 100 ms 送一次、最後送出最新值（1 秒連續轉動送了 %d 筆，最後 %s，應 L%d）' % (len(sent), sent[-1:], round(v * 100 / 4095)),
                5 <= len(sent) <= 12 and sent[-1:] == ['L%d\n' % round(v * 100 / 4095)]))
    # P3 接收
    res.append(('P3 開機還沒收到資料顯示 "NoLink"（(88,56) %d 點、對方長條 %d）' % (ink(d0, 88, 56, 127, 63), bar(d0, 40)), ink(d0, 88, 56, 127, 63) > 15 and bar(d0, 40) == 0))
    s.vr(0); s.uart('L60'); s.wait(100); r1 = s.dump('r1')
    s.uart('L35'); s.wait(100); r2 = s.dump('r2')
    res.append(('P3 收到 "L60"／"L35" 顯示對方長條 (0,36)：寬 %s/%s、NoLink %d 點' % (bar(r1, 40), bar(r2, 40), ink(r1, 88, 56, 127, 63)),
                bar(r1, 40) == 60 and bar(r2, 40) == 35 and px(r1, 30, 36) and px(r1, 30, 43) and not px(r1, 30, 35) and ink(r1, 88, 56, 127, 63) == 0))
    s.wait(1500); r3 = s.dump('r3'); s.wait(1000); r4 = s.dump('r4')
    res.append(('P3 超過 2 秒沒資料顯示 "NoLink"、對方長條消失（1.6 秒：%d 點／長條 %d；2.6 秒：%d 點／長條 %d）' % (ink(r3, 88, 56, 127, 63), bar(r3, 40), ink(r4, 88, 56, 127, 63), bar(r4, 40)),
                ink(r3, 88, 56, 127, 63) == 0 and bar(r3, 40) == 35 and ink(r4, 88, 56, 127, 63) > 15 and bar(r4, 40) == 0))
    # P4 警報（門檻 80）
    s.vr(vr_of(85)); hold(s, 400, 70); q = leds(s, 600, 70)
    res.append(('P4 只有一邊超過門檻不警報（本機 85、對方 70：LED %s）' % sorted(set(q)), set(q) == {'0000'}))
    t_al = s.t; q = leds(s, 1200, 90); ok, tr = blinking(q)
    res.append(('P4 兩邊都 > 80 警報：LED 每 250 ms 全亮／全暗（1.2 秒換 %d 次、%s）' % (tr, sorted(set(q))), ok and 3 <= tr <= 6))
    beeps = [t for t, k, v in s.events if k == 'PWM' and v == 2000 and t >= t_al - 50]
    t_ex = s.t
    # EX 遲滯
    s.vr(vr_of(78)); q1 = leds(s, 1000, 90); ok1, _ = blinking(q1)
    s.vr(vr_of(74)); hold(s, 100, 90); q2 = leds(s, 500, 90)
    res.append(('EX 遲滯：本機降到 78 仍警報（%s）、降到 74 才解除（%s）' % (ok1, sorted(set(q2))), ok1 and set(q2) == {'0000'}))
    quiet = [t for t, k, v in s.events if k == 'PWM' and v == 2000 and t >= s.t - 400]
    res.append(('P6 警報中每 500 ms pwm_beep(2000)：1.2 秒響 %d 聲；解除後 0.4 秒內 %d 聲' % (len([t for t in beeps if t <= t_ex]), len(quiet)),
                2 <= len([t for t in beeps if t <= t_ex]) <= 4 and len(quiet) == 0))
    # 斷線不警報
    s.vr(vr_of(90)); q3 = leds(s, 600, 95); s.wait(2600); q4 = leds(s, 400)
    ok3, _ = blinking(q3)
    res.append(('P4 斷線（NoLink）時不算警報（連線中 %s → 斷線後 LED %s）' % (ok3, sorted(set(q4))), ok3 and set(q4) == {'0000'}))
    # 門檻按鍵
    s.key(1); s.wait(80); s.vr(vr_of(78)); q5 = leds(s, 600, 77); ok5, _ = blinking(q5)
    hold(s, 50, 10); s.wait(300)
    for i in range(6): s.key(1); s.wait(80)
    s.vr(vr_of(52)); q6 = leds(s, 500, 52); ok6, _ = blinking(q6)
    hold(s, 50, 10); s.wait(300)
    for i in range(12): s.key(2); s.wait(80)
    s.vr(vr_of(100)); q7 = leds(s, 500, 95); hold(s, 50, 96); q8 = leds(s, 500, 96); ok8, _ = blinking(q8)
    res.append(('P4 按 1 門檻 −5（75：78/77 警報 %s）、最低 50（52/52 警報 %s）、按 2 最高 95（100/95 不警報 %s、100/96 警報 %s）' % (ok5, ok6, sorted(set(q7)), ok8),
                ok5 and ok6 and set(q7) == {'0000'} and ok8))
    hold(s, 50, 10); s.wait(200)
    for i in range(4): s.key(1); s.wait(80)   # 門檻 75
    s.wait(200); dA = s.dump('A'); a_reg1, t_reg1 = region(dA, 40, 56, 86, 63), region(dA, 0, 56, 38, 63)
    res.append(('P5 (0,56) "T:門檻"、(40,56) "A:次數" 有顯示並會改變（T 改變 %s、A 改變 %s）' % (t_reg1 != t_reg0, a_reg1 != a_reg0),
                ink(dA, 0, 56, 38, 63) > 8 and ink(dA, 40, 56, 86, 63) > 8 and t_reg1 != t_reg0 and a_reg1 != a_reg0))
    s.cmd('reboot'); s.wait(400); rb = s.dump('rb')
    same = region(rb, 0, 56, 86, 63) == region(dA, 0, 56, 86, 63)
    s.vr(vr_of(78)); q9 = leds(s, 600, 77); ok9, _ = blinking(q9)
    res.append(('P5 重新開機後門檻 75 和警報次數還在（畫面相同 %s；78/77 警報 %s）' % (same, ok9), same and ok9))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


SAY = [
    ('P1 第 0 行', '第 0 行 print_line(0, "Link Meter")（{v}）'),
    ('P1 本機數值', '本機數值 = map_range(vr_read(), 0, 4095, 0, 100)，七段 seg_show(本機數值)（{v}）'),
    ('P1 本機長條', '本機長條 fill_rect(0, 20, 本機數值, 8, 1)：左上 (0,20)、寬＝數值、高 8、實心（{v}）'),
    ('P2 開機送一次', '開機先 link_send(\'L\', 本機數值) 送一次，之後數值改變才送 "L數值\\n"（{v}）'),
    ('P2 數值沒變時不送', '只有數值和上次送出的不同才送：記住 last_sent，if (local != last_sent) { link_send(\'L\', local); last_sent = local; }（{v}）'),
    ('P2 最快每 100 ms', '送出放在 if (every(&t_send, 100)) 裡面，每 100 ms 最多送一次，送的是最新數值（{v}）'),
    ('P3 開機還沒收到資料', '用 uart_rx_age() > 2000 判斷斷線（開機還沒收到過也算斷線），斷線時 draw_text5x7(88, 56, "NoLink")，不畫對方長條（{v}）'),
    ('P3 收到 "L60"', '收：char tag; int v; while (link_recv(&tag, &v)) { if (tag == \'L\') remote = v; }；有連線時 fill_rect(0, 36, remote, 8, 1)（{v}）'),
    ('P3 超過 2 秒沒資料', '超過 2000 ms 沒收到資料才顯示 "NoLink"（uart_rx_age() > 2000），不要太早顯示（{v}）'),
    ('P4 只有一邊超過門檻', '警報條件是「本機 > 門檻 而且 對方 > 門檻 而且有連線」，只有一邊超過不警報（{v}）'),
    ('P4 兩邊都 > 80 警報', '警報中 LED 每 250 ms 全亮／全暗交替：if (every(&t_blink, 250)) blink = !blink; led_mask(blink ? 0xF : 0)；不是警報時 led_mask(0)（{v}）'),
    ('P4 斷線', '斷線（uart_rx_age() > 2000）時立刻解除警報、LED 全暗（{v}）'),
    ('P4 按 1 門檻', '門檻預設 80，按鍵 1 減 5、按鍵 2 加 5，限制在 50～95（{v}）'),
    ('EX 遲滯', '進入警報後要等本機或對方 < 門檻 − 5 才解除：if (!alarm) alarm = local > thr && remote > thr; else alarm = !(local < thr - 5 || remote < thr - 5);（{v}）'),
    ('P6 警報中每 500 ms', '進入警報時立刻 pwm_beep(2000, 100)，之後 if (every(&t_beep, 500)) pwm_beep(2000, 100)；解除後不再響（{v}）'),
    ('P5 (0,56)', '5×7 小字：sprintf(b, "T:%d", 門檻); draw_text5x7(0, 56, b); sprintf(b, "A:%d", 次數); draw_text5x7(40, 56, b);（{v}）'),
    ('P5 重新開機後', '門檻 eeprom_write_int(0, 門檻)、警報次數 eeprom_write_int(4, 次數)，改變時才寫；app_init 用 eeprom_read_int(0, 80)、eeprom_read_int(4, 0) 讀回（{v}）'),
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
