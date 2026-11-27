#!/usr/bin/env python3
"""亞歷山大題 PC 模擬自動驗收：python3 alex_check.py answer.c"""
import re, subprocess, sys, os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../..'))
V = os.path.join(ROOT, 'Keil/v2/next')
ASSET = os.path.join(ROOT, 'eval/exam2_retest/run_A/Keil')
TMP = os.environ.get('ALEX_TMP', '/tmp')   # 同時跑好幾個評分時各用各的暫存資料夾
EXE = os.path.join(TMP, 'alex.exe'); SIM = os.path.join(TMP, 'alex.sim')
def build(src, exe):
    r = subprocess.run(['gcc', '-std=c99', '-O0', '-w', '-I' + V, '-I' + os.path.join(ROOT, 'Keil/v2'), '-I' + V + '/sim', '-I' + os.path.join(ROOT, 'Keil/v2/sim'), '-I' + ASSET,
                        src, V + '/exam_core.c', V + '/sim/exam_hw_sim.c', '-lm', '-o', exe], capture_output=True, text=True)
    return r.returncode == 0, r.stderr
def run(exe, script):
    open(SIM, 'w').write(script)
    r = subprocess.run([exe, SIM], capture_output=True, text=True, timeout=120)
    dumps = []; cur = None
    for line in r.stdout.splitlines():
        m = re.match(r'=== DUMP (\S+) t=(\d+) game=(\d+) paused=(\d+) SEG\[(.{4})\] LED\[(\d{4})\]', line)
        if m:
            cur = dict(label=m.group(1), t=int(m.group(2)), game=int(m.group(3)), paused=int(m.group(4)), seg=m.group(5), led=m.group(6), lcd=[]); dumps.append(cur); continue
        m = re.match(r'\s*(\d+) \|([#.]{128})\|', line)
        if m and cur is not None: cur['lcd'].append(m.group(2))
    return dumps
def px(d, x, y): return d['lcd'] and d['lcd'][y][x] == '#'
def player(d):
    # 小方塊（2x2 左右、和長線不相連）的左上角
    if not d or not d['lcd']: return []
    seen = set(); out = []
    for y in range(24, 61):
        for x in range(128):
            if (x, y) in seen or not px(d, x, y): continue
            st = [(x, y)]; comp = []; seen.add((x, y))
            while st:
                a, b = st.pop(); comp.append((a, b))
                for na, nb in ((a+1,b),(a-1,b),(a,b+1),(a,b-1)):
                    if 0 <= na < 128 and 24 <= nb <= 60 and (na, nb) not in seen and px(d, na, nb):
                        seen.add((na, nb)); st.append((na, nb))
                if len(comp) > 20: break
            xs = [c[0] for c in comp]; ys = [c[1] for c in comp]
            if len(comp) <= 9 and max(xs) - min(xs) <= 2 and max(ys) - min(ys) <= 2: out.append((min(xs), min(ys)))
    return out
def bar(d):
    # 血條：有的畫法 y=61 整列一直滿、下面兩列才隨血量變（題目影片就是這樣）→ 取「有內容的列」裡最短的
    c = [sum(1 for x in range(128) if px(d, x, y)) for y in (61, 62, 63)]
    f = [v for v in c if v > 2]
    return min(f) if f else max(c)
def ink(d, y0=24, y1=60):
    if not d or not d['lcd']: return 0
    return sum(row[y0:y1 + 1].count('#') if False else 0 for row in []) or sum(d['lcd'][y].count('#') for y in range(y0, y1 + 1))
def longlines(d):
    if not d or not d['lcd']: return [], []
    v = [x for x in range(128) if sum(1 for y in range(25, 60) if px(d, x, y)) >= 30]
    h = [y for y in range(25, 61) if d['lcd'][y].count('#') >= 100]
    return v, h
def main(src):
    res = check(src)
    if res is None: return
    for name, okv in res: print(('PASS ' if okv else 'FAIL ') + name)
def check(src):
    """回傳 [(檢查名稱, 是否通過)]；編譯失敗回傳 None（並印出錯誤）"""
    os.makedirs(TMP, exist_ok=True)
    res = []
    ok, err = build(src, EXE)
    if not ok: print('BUILD FAIL', err[:400]); return None
    s = 'wait 300\nkey 9\nwait 200\ndump start\nkey 6\nwait 1000\ndump move\nkey 5\nwait 500\ndump stop\nkey 3\nwait 1500\ndump shot\n'
    for i in range(60): s += 'wait 250\ndump p%d\n' % i
    s += 'key 4\nwait 600\ndump after\n'
    D = run(EXE, s)
    by = {d['label']: d for d in D}
    st = by.get('start')
    res.append(('P1/P2 開戰後 LED=1110', st and st['led'] == '1110'))
    res.append(('P2 血條 128 點', st and bar(st) == 128))
    p0 = player(st) if st else []; p1 = player(by['move']); p2 = player(by['stop'])
    dx = (p1[0][0] - p0[0][0]) if p0 and p1 else None
    res.append(('P2 每秒 20 格（1 秒 %s px）' % dx, dx is not None and 17 <= dx <= 23))
    res.append(('P2 按 5 停止', p1 and p2 and p1[0] == p2[0]))
    # P3 另外跑一段：開局 0.7 秒射擊（有些程式開局先算一次 0.5 秒冷卻）（避免剛好碰上時停，時停中不能射是對的）
    D3 = run(EXE, 'wait 300\nkey 9\nwait 700\nkey 3\nwait 900\ndump shot3\n')
    s3 = D3[-1] if D3 else None
    note = '（測試時遊戲在時停中）' if s3 and s3['paused'] else ''
    res.append(('P3 子彈打中血條 -3（%s）%s' % (bar(s3) if s3 else None, note), s3 is not None and bar(s3) == 125))
    pre = None; frz = None; blk = None; res_t = None
    P = [by['p%d' % i] for i in range(60)]
    for i, d in enumerate(P):
        v, h = longlines(d)
        if pre is None and (len(v) >= 2 or len(h) >= 2): pre = d
    # 時停：用 game_pause（paused 旗標）或自己做（七段連續不動）都算；七段 0.1 秒單位，正常每 250 ms 都會變
    def still(i): return 0 < i < len(P) - 1 and P[i]['seg'] == P[i - 1]['seg'] == P[i + 1]['seg']
    fi = None
    for i, d in enumerate(P):
        if d['paused'] or (pre is not None and d['t'] > pre['t'] and still(i)):
            fi = i if not d['paused'] and i > 0 and P[i - 1]['seg'] == d['seg'] and not P[i - 1]['paused'] and fi is None and pre is not None and P[i - 1]['t'] > pre['t'] else i
            break
    if fi is not None:
        if not P[fi]['paused'] and fi > 0 and P[fi - 1]['seg'] == P[fi]['seg'] and P[fi - 1]['t'] > (pre['t'] if pre else 0): fi -= 1
        frz = P[fi]
        j = fi
        while j + 1 < len(P) and (P[j + 1]['paused'] or P[j + 1]['seg'] == frz['seg']): j += 1
        frozen = P[fi:j + 1]
        for d in frozen:
            if blk is None and ink(d) > ink(frz) + 500: blk = d
        if j + 1 < len(P): res_t = P[j + 1]
    res.append(('P4 預告出現（%s）' % (pre and pre['t']), pre is not None))
    if pre and frz and frz['t'] > pre['t']:
        pv = [d for d in P if pre['t'] <= d['t'] < frz['t']]
        res.append(('P4 預告期間七段照常計時', len(set(d['seg'] for d in pv)) > 1))
    res.append(('P5 預告約 3 秒後時停（%s）' % (frz and pre and frz['t'] - pre['t']), frz is not None and pre is not None and 2600 <= frz['t'] - pre['t'] <= 3400))
    if frz:
        res.append(('P5 時停中七段不變（停 %d ms）' % (frozen[-1]['t'] - frz['t'] + 250), len(frozen) >= 4))
    res.append(('P5 等 1.5 秒後塗黑（%s）' % (blk and frz and blk['t'] - frz['t']), blk is not None and 1250 <= blk['t'] - frz['t'] <= 1800))
    res.append(('P5 之後自動恢復（不卡死）', res_t is not None))
    a = by.get('after')
    res.append(('恢復後還能移動', a and player(a) and res_t and player(a) != player(res_t)))
    res += extra_checks()
    return res
def rows_ink(d, y0, y1): return sum(d['lcd'][y].count('#') for y in range(y0, y1 + 1)) if d and d['lcd'] else 0
def extra_checks():
    """P1 開機畫面、P6 結算畫面（另外跑兩段模擬，不影響上面 P2～P5 的時間軸）"""
    r = []
    # P1：開機 1 秒、按 1（任意鍵）開戰
    D = run(EXE, 'wait 1000\ndump boot\nkey 1\nwait 300\ndump go\n')
    by = {d['label']: d for d in D}; b = by.get('boot'); g = by.get('go')
    r.append(('P1 開機上方有亞歷山大圖（y 0～22 有 %d 點）' % rows_ink(b, 0, 22), rows_ink(b, 0, 22) >= 150))
    sep = [y for y in (22, 23, 24) if b and b['lcd'] and b['lcd'][y].count('#') >= 120]
    r.append(('P1 圖下方有分隔線（%s）' % sep, len(sep) >= 1))
    r.append(('P1 文字在第 2、3 行（y 32～63 有 %d 點，y 25～31 有 %d 點）' % (rows_ink(b, 32, 63), rows_ink(b, 25, 31)), rows_ink(b, 32, 63) >= 60 and rows_ink(b, 25, 31) <= 10))
    r.append(('P1 開機時 LED 全暗（%s）' % (b and b['led']), b is not None and b['led'] == '0000'))
    r.append(('P1 按任意鍵（1）進入戰鬥', g is not None and b is not None and g['lcd'] != b['lcd']))   # 只看畫面有沒有換（LED 是 P2 才要求）
    # P6：站在中間一直射擊，最多 150 秒，直到贏或輸
    s = 'wait 300\nkey 9\nwait 300\n'
    for i in range(300): s += 'key 3\nwait 500\ndump e%d\n' % i
    D = run(EXE, s)
    end = None
    for i, d in enumerate(D):
        if d['led'] == '0000' or (d['lcd'] and bar(d) == 0):
            end = i; break
    # P5：塗黑蓋到玩家時，玩家 HP 要 -1（LED 少一顆）
    ev = 0; ok_ev = 0; last = None
    stop_at = end if end is not None else len(D)
    for i in range(1, stop_at):
        d, pv = D[i], D[i - 1]
        p = player(pv) or last
        if player(pv): last = player(pv)
        if d['lcd'] and pv['lcd'] and ink(d) > ink(pv) + 500 and p:
            x, y = p[0]
            if px(d, x, y) and px(d, x + 1, y + 1):
                ev += 1
                before = pv['led'].count('1'); after = min(D[j]['led'].count('1') for j in range(i, min(i + 6, len(D))))
                if after < before: ok_ev += 1
    if ev: r.append(('P5 塗黑蓋到玩家時 HP-1（%d 次中 %d 次 LED 減少）' % (ev, ok_ev), ok_ev == ev))
    if end is None:
        r.append(('P6 150 秒內分出勝負', False)); return r
    # 分出勝負後就不要再按鍵（有些程式在結算畫面按任意鍵會重新開始），同一段重跑一次、結束後只等待
    s2 = 'wait 300\nkey 9\nwait 300\n'
    for i in range(end + 1): s2 += 'key 3\nwait 500\ndump e%d\n' % i
    for i in range(10): s2 += 'wait 500\ndump z%d\n' % i
    D2 = run(EXE, s2)
    Z = [d for d in D2 if d['label'].startswith('z')]
    if len(Z) >= 9: D = D[:end + 1] + Z
    e = D[min(end + 4, len(D) - 1)]; e2 = D[min(end + 8, len(D) - 1)]
    lose = D[end]['led'] == '0000'
    r.append(('P6 結束後七段停住（%s→%s）' % (e['seg'], e2['seg']), e['seg'] == e2['seg'] and e['seg'].strip('_') != ''))
    r.append(('P6 %s畫面：第 1 行大字（y 16～31 有 %d 點）' % ('失敗' if lose else '勝利', rows_ink(e, 16, 31)), rows_ink(e, 16, 31) >= 40))
    r.append(('P6 %s畫面：小字（y 36～63 有 %d 點）' % ('失敗' if lose else '勝利', rows_ink(e, 36, 63)), rows_ink(e, 36, 63) >= 20))
    return r
if __name__ == '__main__': main(sys.argv[1])
