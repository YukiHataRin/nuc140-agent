#!/usr/bin/env python3
"""第三次上機考模擬題 C【Safe Cracker】PC 模擬自動驗收：python3 exam3c_check.py answer.c"""
import sys, os, hashlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simlib3 import Sim, ink, bitmap_match, near, has_freq, px, hrun

POINTS = {'P1': 20, 'P2': 20, 'P3': 15, 'P4': 10, 'P5': 20, 'P6': 5, 'EX': 10}

def vr_of(D): return min(4095, (D * 4095 + 98) // 99)
def h(d, x0, y0, x1, y1): return hashlib.md5(''.join(d['lcd'][y][x0:x1 + 1] for y in range(y0, y1 + 1)).encode()).hexdigest()
def segv(d):
    s = d['seg'].replace('_', '')
    return int(s) if s.isdigit() else None
def bar(d): return max(hrun(d, y) for y in range(60, 64))

def find_code(s):
    """從 PWM 頻率反推目前密碼：D=0 時 dist=N"""
    s.vr(0); s.wait(60); d = s.dump('probe', lcd=False)
    f = d['pwm']
    if not f: return None
    n = round((1500 - f) / 12.0)
    return n if 0 <= n <= 99 else None

def start(s, k=5):
    s.vr(0); s.wait(150); s.key(k); s.wait(100)

def check(src):
    s0, err = Sim.build(src, 'e3c')
    if s0 is None: print('BUILD FAIL', err[:400]); return None
    exe = s0.p.args[0]; s0.close()
    res = []; new = lambda: Sim(exe)

    # ---------- S1：開機、P2 ----------
    s = new(); s.wait(300); b = s.dump('boot')
    res.append(('P1 開機上方有 safe_logo 圖（相符 %d%%）' % int(bitmap_match(b, 'safe_logo') * 100), bitmap_match(b, 'safe_logo') >= 0.9))
    res.append(('P1 文字在第 2、3 行，七段 LED 全暗', ink(b, 0, 32, 127, 47) > 30 and ink(b, 0, 48, 127, 63) > 30 and b['seg'] == '____' and b['led'] == '0000'))
    start(s, 6); st = s.dump('start')
    res.append(('P1 按任意鍵開始遊戲（按鍵後開機圖還剩 %d%%、七段 %s）' % (int(bitmap_match(st, 'safe_logo') * 100), st['seg']), bitmap_match(st, 'safe_logo') < 0.5))
    t0 = s.t; s.wait(300); a = s.dump('t60', lcd=False); s.wait(1000); c = s.dump('t59', lcd=False)
    res.append(('P2 七段從 60 倒數（%s → %s）' % (a['seg'], c['seg']), segv(a) == 60 and segv(c) == 59))
    l0a = h(st, 0, 0, 127, 15); s.vr(4095); s.wait(60); d99 = s.dump('d99'); s.vr(vr_of(42)); s.wait(60); d42 = s.dump('d42'); s.vr(0); s.wait(60); d0 = s.dump('d0')
    res.append(('P2 第 0 行 Dial 數字跟著 VR1 即時改變', len({l0a, h(d99, 0, 0, 127, 15), h(d42, 0, 0, 127, 15)}) == 3 and h(d0, 0, 0, 127, 15) == l0a and ink(st, 0, 0, 127, 15) > 30))
    res.append(('P2 第 1 行顯示 Code、LED 0000', ink(st, 0, 16, 127, 31) > 40 and st['led'] == '0000'))
    s.close()

    # ---------- S2：PWM、長條、開鎖 ----------
    s = new(); start(s)
    n = find_code(s); d0 = s.dump('z')
    res.append(('P3 遊戲中用 PWM 持續發聲，頻率 = 1500 - 12×距離（D=0 時 %d Hz）' % d0['pwm'], n is not None))
    if n is not None:
        far = n + 10 if n <= 89 else n - 10
        s.vr(vr_of(far)); s.wait(60); df = s.dump('far')
        s.vr(vr_of(n)); s.wait(60); dn = s.dump('near')
        res.append(('P3 越接近音調越高、對到 1500Hz（距離 10：%d Hz，對到：%d Hz）' % (df['pwm'], dn['pwm']), near(df['pwm'], 1380, 3) and near(dn['pwm'], 1500, 3)))
        res.append(('P3 下方長條隨距離變長（距離 10：%d、對到：%d）' % (bar(df), bar(dn)), near(bar(df), 88, 2) and bar(dn) >= 126))
        s.wait(500); half = s.dump('half', lcd=False)
        s.wait(700); one = s.dump('one')
        n2 = find_code(s); s.wait(30); after = s.dump('after')
        ok4 = half['led'] == '0000' and one['led'] == '1000' and h(one, 0, 16, 127, 31) != h(st if False else d0, 0, 16, 127, 31)
        res.append(('P4 對到停 1 秒開鎖：LED 1000、Code 顯示數字（0.5 秒時 %s、1.2 秒時 %s）' % (half['led'], one['led']), ok4))
        res.append(('P4 開鎖後換下一組密碼', n2 is not None and (n2 != n or after['led'] == '1000')))
    else:
        for nm in ('P3 越接近音調越高', 'P3 下方長條隨距離變長', 'P4 對到停 1 秒開鎖', 'P4 開鎖後換下一組密碼'): res.append((nm, False))
    s.close()

    # ---------- S3：提示、警報 ----------
    s = new(); start(s); s.wait(500)
    before = segv(s.dump('b', lcd=False)); s.pb15(); s.wait(40); hn = s.dump('hint')
    res.append(('P5 PB15 提示：第 2 行顯示 Hint、時間 -5（%s → %s）' % (before, segv(hn)), ink(hn, 0, 32, 127, 47) > 20 and segv(hn) is not None and before is not None and before - 6 <= segv(hn) <= before - 4))
    s.wait(2200); h2 = s.dump('hint_end')
    res.append(('P5 提示 2 秒後消失', ink(h2, 0, 32, 127, 47) == 0))
    s.vr(0); s.wait(450); b2 = segv(s.dump('b2', lcd=False)); s.vr(4095); s.wait(260); al = s.dump('alarm')
    res.append(('P5 轉太快觸發警報：紅燈、ALARM!、時間 -5（%s → %s，RGB %s）' % (b2, segv(al), al['rgb']), al['rgb'][0] == 1 and ink(al, 0, 32, 127, 47) > 20 and b2 is not None and segv(al) is not None and b2 - 6 <= segv(al) <= b2 - 4))
    s.wait(1100); ae = s.dump('alarm_end')
    res.append(('P5 警報 1 秒後結束', ae['rgb'][0] == 0 and ink(ae, 0, 32, 127, 47) == 0))
    s.close()

    # ---------- S4：勝利 ----------
    s = new(); start(s); won = None
    for i in range(3):
        n = find_code(s)
        if n is None: break
        s.vr(vr_of(n)); s.wait(1300)
    s.wait(100); won = s.dump('win')
    ok_w = ink(won, 0, 16, 127, 31) > 40 and ink(won, 0, 48, 127, 55) > 15 and ink(won, 0, 0, 127, 15) == 0 and won['pwm'] == 0
    res.append(('P6 3 組都解開：Unlocked!、剩餘時間、蜂鳴器停止', ok_w))
    s.wait(1000)
    mel = [v for t, k, v in s.events if k in ('PWM', 'TONE') and t >= won['t'] - 600 and v and v not in (1500,)]
    res.append(('P6 勝利播放音樂', has_freq([(0, 0, v) for v in mel], 1568) and has_freq([(0, 0, v) for v in mel], 784)))
    sw = won['seg']; w2 = s.dump('w2', lcd=False)
    res.append(('P6 七段停在剩餘秒數（%s）' % sw, segv(won) is not None and w2['seg'] == sw))
    s.close()

    # ---------- S5：失敗、EX 閃爍 ----------
    s = new(); start(s); s.vr(0)
    blank = lit = 0; seen_end = None
    for i in range(700):
        s.wait(100); d = s.dump('x', lcd=False)
        v = segv(d)
        if d['pwm'] == 0 and i > 20: seen_end = d; break
        if 52 * 10 <= i <= 57 * 10:
            if d['seg'] == '____': blank += 1
            else: lit += 1
    s.wait(100); f = s.dump('lose')
    res.append(('P6 時間到：Caught! 與正確密碼', ink(f, 0, 16, 127, 31) > 40 and ink(f, 0, 48, 127, 55) > 20 and ink(f, 0, 0, 127, 15) == 0 and f['pwm'] == 0))
    s.key(2); s.wait(200); bk = s.dump('back')
    res.append(('P6 結算後按鍵回開機畫面', bitmap_match(bk, 'safe_logo') >= 0.9))
    res.append(('EX 剩 10 秒以下七段閃爍（亮 %d 次、暗 %d 次）' % (lit, blank), lit >= 15 and blank >= 15))
    s.close()
    return res

def stage_of(name): return name.split()[0] if name.split()[0] in POINTS else '?'

SAY = [
    ('P1 開機上方有 safe_logo', '開機畫面上方沒有正確顯示 128×24 的 safe_logo 圖（要畫在 (0,0)）'),
    ('P1 文字在第 2、3 行', '開機畫面第 2 行 "Safe Cracker"、第 3 行 "Press any key"，七段和 LED 全暗'),
    ('P1 按任意鍵開始遊戲', '按任意鍵後要換成遊戲畫面：開機的 safe_logo 圖只能在開機畫面畫，遊戲畫面不能再 draw_bitmap 它（{v}）'),
    ('P2 第 0 行 Dial', '第 0 行要顯示 "Dial:nn"，nn = vr_map(0,99) 補 0 兩位數，每次畫面更新都重讀 VR1'),
    ('P2 第 1 行顯示 Code', '第 1 行要顯示 "Code:-- -- --"（解開的那組換成數字），LED 一開始 0000'),
    ('P2 七段從 60 倒數', '七段要從 60 開始，每 1000 ms 減 1（{v}）'),
    ('P3 遊戲中用 PWM 持續發聲', '遊戲中要一直用 PWM 發聲：pwm_tone(1500 - 12 × |D - N|)，N 是目前這組密碼（{v}）'),
    ('P3 越接近音調越高', 'PWM 頻率要等於 1500 - 12×距離（距離 10 → 1380 Hz，對到 → 1500 Hz）（{v}）'),
    ('P3 下方長條隨距離變長', '最下方 y=60～63 的長條寬度要 = 128 - 4×距離，對到時整條 128（{v}）'),
    ('P4 對到停 1 秒開鎖', '轉盤對到密碼停 1 秒（不是馬上）要開鎖：LED 多亮一顆、Code 顯示那組數字（{v}）'),
    ('P4 開鎖後換下一組密碼', '開鎖後目前密碼要換成下一組，PWM 頻率依新的密碼計算'),
    ('P5 PB15 提示', '按 PB15 要在第 2 行顯示 "Hint:十位數?" 並扣 5 秒（{v}）'),
    ('P5 提示 2 秒後消失', '提示顯示 2 秒後要消失'),
    ('P5 轉太快觸發警報', '每 200 ms 取樣轉盤，差 ≥30 要觸發警報：rgb_led(1,0,0)、第 2 行 "ALARM!"、扣 5 秒（{v}）'),
    ('P5 警報 1 秒後結束', '警報 1 秒後要關紅燈、"ALARM!" 消失'),
    ('P6 3 組都解開', '3 組都解開要清空畫面，第 1 行大字 "Unlocked!"，(0,48) 小字 "Time left:秒數"，pwm_off()'),
    ('P6 勝利播放音樂', '勝利時要用 melody_play 播 784、988、1175、1568 Hz'),
    ('P6 七段停在剩餘秒數', '結算後七段要停在剩餘秒數（{v}）'),
    ('P6 時間到', '時間到要清空畫面，第 1 行大字 "Caught!"，(0,48) 小字 "Code:xx xx xx"（正確密碼），pwm_off()'),
    ('P6 結算後按鍵回開機', '結算畫面按 1～9 要回到開機畫面'),
    ('EX 剩 10 秒以下七段閃爍', '剩 10 秒以下時七段要亮 500 ms、暗 500 ms 交替（{v}）'),
]

if __name__ == '__main__':
    r = check(sys.argv[1])
    if r is None: sys.exit(1)
    pts = {}
    for n, ok in r:
        print(('PASS ' if ok else 'FAIL ') + n)
        st = stage_of(n); pts.setdefault(st, True); pts[st] = pts[st] and ok
    print(' '.join('%s=%d' % (k, POINTS[k] if pts.get(k) else 0) for k in POINTS), 'total=%d/100' % sum(POINTS[k] for k, v in pts.items() if v and k in POINTS))
