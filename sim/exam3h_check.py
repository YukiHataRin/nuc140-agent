#!/usr/bin/env python3
"""第三次上機考模擬題 H【1A2B 雙板對戰】PC 模擬自動驗收：python3 exam3h_check.py answer.c"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, region

POINTS = {'P1': 15, 'P2': 15, 'P3': 20, 'P4': 15, 'P5': 20, 'P6': 5, 'EX': 10}


def tx(s): return ''.join(v for t, k, v in s.events if k == 'UART')


def pwm(s, t0): return [v for t, k, v in s.events if k == 'PWM' and t >= t0]


def secret_of(d):
    x = d['seg']
    return x if len(x) == 4 and x.isdigit() and '0' not in x and len(set(x)) == 4 else None


def ab(sec, g):
    a = sum(1 for i in range(4) if g[i] == sec[i]); b = sum(1 for i in range(4) if g[i] != sec[i] and g[i] in sec)
    return '%dA%dB' % (a, b)


def a_guess(sec, avoid_4a=True):
    """一個不重複 1~9、不是秘密的猜測（換掉第一位）"""
    rest = [c for c in '123456789' if c not in sec]
    return rest[0] + sec[1:]


def line(d, i): return ink(d, 0, i * 16, 127, i * 16 + 15)


def send_raw(s, text): s.raw_out('uart ' + text); s.wait(80)


def check(src):
    s0, err = Sim.build(src, 'e3h')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []
    s = Sim(exe); s.wait(300); d0 = s.dump('d0')
    sec = secret_of(d0)
    res.append(('P1 開機七段顯示 4 位不重複 1～9 的秘密（%s）、LED %s' % (d0['seg'], d0['led']), sec is not None and d0['led'] == '0000'))
    in0 = ink(d0, 0, 48, 85, 63)
    s.key(1); s.key(2); s.wait(60); d1 = s.dump('d1')
    s.key(2); s.key(3); s.key(4); s.key(5); s.wait(60); d2 = s.dump('d2')
    res.append(('P1 第 3 行 "Input:" 接輸入的數字（Input: %d 點 → 按 1,2 後 %d 點 → 再按 2,3,4,5 後 %d 點）' % (in0, line(d1, 3), line(d2, 3)),
                in0 > 20 and line(d1, 3) > in0 and line(d2, 3) > line(d1, 3)))
    n0 = len(tx(s)); t_p = s.t; s.pb15(); s.wait(100); out = tx(s)[n0:]; d3 = s.dump('d3')
    res.append(('P1 重複和第 5 位不加入：1,2,2,3,4,5 → 送出 %r（應 "1234"）' % out, out == '1234'))
    res.append(('P2 PB15 送出 4 個字元、不加換行（%r）' % out, out == '1234'))
    res.append(('P2 送出後清空輸入（第 3 行 %d 點，應 = 開機的 %d）' % (ink(d3, 0, 48, 85, 63), in0), abs(ink(d3, 0, 48, 85, 63) - in0) <= 2))
    s.key(6); s.wait(40); n0 = len(tx(s)); t_e = s.t; s.pb15(); s.wait(150); out2 = tx(s)[n0:]; d4 = s.dump('d4')
    res.append(('P2 不到 4 位按 PB15 不送出、輸入保留、300 Hz 提示（送出 %r、第 3 行 %d 點、PWM %s）' % (out2, ink(d4, 0, 48, 85, 63), sorted(set(pwm(s, t_e)))),
                out2 == '' and ink(d4, 0, 48, 85, 63) > in0 and 300 in pwm(s, t_e)))
    s.key(7); s.key(8); s.key(9); s.wait(40); s.pb15(); s.wait(100)
    if not sec:
        res.append(('P3 收到猜測回傳 ?A?B（沒有秘密可比對）', False)); s.close(); return res
    # 收猜測
    g1 = a_guess(sec); g2 = sec[::-1] if sec[::-1] != sec else g1; g3 = sec[1] + sec[0] + sec[3] + sec[2]
    t_g = s.t; n0 = len(tx(s)); send_raw(s, g1); r1 = tx(s)[n0:]; h1 = s.dump('h1')
    n0 = len(tx(s)); send_raw(s, g2 + '\\n'); r2 = tx(s)[n0:]; h2 = s.dump('h2')
    res.append(('P3 收到 4 個字元（沒換行 %s、有換行 %s）比對秘密 %s，歷史第 0、1 行（%d/%d/%d 點）' % (g1, g2, sec, line(h1, 0), line(h2, 1), line(h2, 2)),
                line(h1, 0) > 30 and line(h1, 1) == 0 and line(h2, 1) > 30 and line(h2, 2) == 0 and region(h2, 0, 0, 127, 15) == region(h1, 0, 0, 127, 15)))
    res.append(('P4 比對完回傳 "?A?B"（%r→%r 應 %s；%r→%r 應 %s）' % (g1, r1, ab(sec, g1), g2, r2, ab(sec, g2)), r1 == ab(sec, g1) and r2 == ab(sec, g2)))
    res.append(('P6 收到猜測 pwm_beep(1000)（%s）' % sorted(set(pwm(s, t_g))), 1000 in pwm(s, t_g)))
    send_raw(s, g3); h3 = s.dump('h3'); send_raw(s, g1); h4 = s.dump('h4')
    res.append(('P3 超過 3 筆只顯示最新 3 筆、往上捲（第 0 行變成原本第 1 行 %s、最新在第 2 行 %s）' % (region(h4, 0, 0, 127, 15) == region(h3, 0, 16, 127, 31), region(h4, 0, 32, 127, 47) == region(h1, 0, 0, 127, 15)),
                line(h3, 2) > 30 and region(h4, 0, 0, 127, 15) == region(h3, 0, 16, 127, 31) and region(h4, 0, 32, 127, 47) == region(h1, 0, 0, 127, 15)))
    # 收結果
    send_raw(s, '1A2B'); k1 = s.dump('k1'); hist_same = region(k1, 0, 0, 127, 47) == region(h4, 0, 0, 127, 47)
    s.key(1); s.key(2); s.key(3); s.key(4); s.wait(40); s.pb15(); s.wait(100); k2 = s.dump('k2')
    res.append(('P4 收到結果 "1A2B" 印在 (88,48)（%d 點、歷史不變 %s），送出新猜測後清掉（%d 點）' % (ink(k1, 88, 48, 127, 63), hist_same, ink(k2, 88, 48, 127, 63)),
                ink(k1, 88, 48, 127, 63) > 20 and hist_same and ink(k2, 88, 48, 127, 63) == 0))
    # EX
    n0 = len(tx(s)); before = region(s.dump('e0'), 0, 0, 127, 47)
    send_raw(s, '1123'); send_raw(s, '12a4'); send_raw(s, '0123'); e1 = s.dump('e1'); bad = tx(s)[n0:]
    res.append(('EX 收到不合法的 "1123"、"12a4"、"0123" 回傳 "ERR!"、不進歷史（%r、歷史不變 %s）' % (bad, region(e1, 0, 0, 127, 47) == before),
                bad == 'ERR!' * 3 and region(e1, 0, 0, 127, 47) == before))
    # P5
    s.cmd('reboot'); s.wait(300); b1 = s.dump('b1')
    same = b1['seg'] == sec
    t_w = s.t; n0 = len(tx(s)); send_raw(s, sec); s.wait(100); w1 = s.dump('w1'); rw = tx(s)[n0:]; sec2 = secret_of(w1)
    s.cmd('reboot'); s.wait(300); b2 = s.dump('b2')
    res.append(('P5 重新開機秘密不變（%s→%s）；被猜中回 "4A0B"（%r）、換新秘密 %s、歷史清空（%d 點）、重開機仍是新秘密（%s）' % (sec, b1['seg'], rw, w1['seg'], ink(w1, 0, 0, 127, 47), b2['seg']),
                same and rw == '4A0B' and sec2 is not None and sec2 != sec and ink(w1, 0, 0, 127, 47) == 0 and b2['seg'] == sec2))
    res.append(('P6 被猜中 pwm_beep(2000)（%s）' % sorted(set(pwm(s, t_w))), 2000 in pwm(s, t_w)))
    s.close()
    return res


def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'


SAY = [
    ('P1 開機七段', '開機 char sec[5]; ab_secret(sec, 4);（4 位不重複 1～9），app_draw 裡 seg_text(sec)；LED led_mask(0)（{v}）'),
    ('P1 第 3 行', '第 3 行：sprintf(b, "Input:%s", in.s); print_line(3, b);，in 是 ExDigits，digits_init(&in, 4, 1)，app_key 裡 digits_key(&in, k)（{v}）'),
    ('P1 重複和第 5 位', '輸入用 digits_key(&in, k)：已經有的數字、滿 4 位都不會加入（digits_init 第三個參數 1 = 不可重複）（{v}）'),
    ('P2 PB15 送出', 'app_pb15：if (digits_full(&in)) { uart_print(in.s); digits_clear(&in); }，送 4 個字元、不要加換行（{v}）'),
    ('P2 送出後清空', '送出後 digits_clear(&in)，第 3 行回到 "Input:"（{v}）'),
    ('P2 不到 4 位', '不到 4 位按 PB15：不送、不清空，pwm_beep(300, 100)（{v}）'),
    ('P3 收到 4 個字元', '收：char rx[5]; while (uart_read_frame(rx, 4)) { ... }（有沒有換行都收得到）；ab_score(sec, rx, &a, &b); sprintf(t, "%s %dA%dB", rx, a, b); textlog_add(&hist, t);；app_draw 裡 textlog_draw(&hist, 0, 0, 3, 0)（{v}）'),
    ('P3 超過 3 筆', '歷史用 ExTextLog + textlog_draw(&hist, 0, 0, 3, 0)：只畫最新 3 筆、最新在最下面（{v}）'),
    ('P4 比對完回傳', '比對完回傳結果：sprintf(t, "%dA%dB", a, b); uart_print(t);（4 個字元、不加換行）（{v}）'),
    ('P4 收到結果', '收到的 rx[1] == \'A\' 是對方回傳的結果：strcpy(res, rx); 不要進歷史；app_draw 裡 if (res[0]) draw_text(88, 48, res);；PB15 送出新猜測時 res[0] = 0（{v}）'),
    ('EX 收到不合法', '不是 4 個不重複的 1～9（str_digits_unique(rx, 4) 為 0，或有 \'0\'）→ uart_print("ERR!")，不進歷史（{v}）'),
    ('P5 重新開機', '秘密存 EEPROM：app_init 裡 if (!eeprom_load(0, sec, 5) || !str_digits_unique(sec, 4)) { ab_secret(sec, 4); eeprom_save(0, sec, 5); }；被猜中（a == 4）回傳 "4A0B" 後產生新秘密、eeprom_save、textlog_clear(&hist)（{v}）'),
    ('P6 收到猜測', '收到一般猜測 pwm_beep(1000, 50)（{v}）'),
    ('P6 被猜中', '被猜中 pwm_beep(2000, 300)（{v}）'),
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
