#!/usr/bin/env python3
"""模擬考生驗收（通用版：第二次考試亞歷山大＋第三次模擬題 exam3a/b/c）：Ask2 每做完一項就等 feedback\\itemK_rN.txt，
這支程式用 PC 模擬器＋alex_check 的檢查幫它「上板測試」，寫回饋或直接驗收（空白檔＝按 Enter）。

用法：python fb_bot.py <run資料夾> <題目檔>
  run 資料夾裡要有 console.txt（Ask2 的輸出）、Keil\\answer.c、feedback\\
結束條件：console 出現「全部做完」或 run 資料夾出現 finished.txt，或 5 小時。
紀錄：run 資料夾\\bot_log.txt（每一輪的時間、項目、回饋內容）
"""
import os, re, sys, time, json
HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, '..', 'comp_run', 'tools')
run_dir = os.path.abspath(sys.argv[1]); qfile = sys.argv[2]
os.environ['ALEX_TMP'] = os.path.join(run_dir, 'bot_tmp')
sys.path.insert(0, TOOLS)
import importlib
_q = os.path.basename(qfile).lower()
_m = re.match(r'(exam3[a-z])', _q)
A = importlib.import_module((_m.group(1) + '_check') if _m else 'alex_check')

# 題目的第 k 項是哪個階段（P1～P6、EX）
items = []
for line in open(qfile, encoding='utf-8-sig'):
    if line.lstrip().startswith(('*', '＊')):
        m = re.search(r'\b(P[1-9]|EX|[AB][1-9])\b', line)
        items.append(m.group(1) if m else '?')

# 檢查名稱 → 考生會說的話（{v} 是括號裡量到的值）
SAY = [
    ('P1 開機上方有亞歷山大圖', '開機畫面上方沒有顯示 128×24 的亞歷山大圖'),
    ('P1 圖下方有分隔線', '亞歷山大圖下方沒有分隔線'),
    ('P1 文字在第 2、3 行', '"The Epic of Alexander" 要顯示在 LCD 第 2、3 行（y=32、y=48），現在位置不對'),
    ('P1 按任意鍵', '開機後按按鍵 1 沒有進入戰鬥（任意鍵都要能開始）'),
    ('P1/P2 開戰後 LED', '進入戰鬥後 LED 應該是左邊三顆亮（1110），現在不是'),
    ('P2 血條', '最下方亞歷山大血條一開始應該是 128 點長（y=61～63 畫滿整條），現在長度不對'),
    ('P2 每秒 20 格', '按 6 一下（放開）後，玩家應該一直往右走、每秒 20 格，直到按 5 才停；現在 {v}'),
    ('P2 按 5 停止', '按 5 玩家沒有停下來'),
    ('P3 子彈打中', '按 3 發射子彈打中亞歷山大後，血條沒有少 3（現在 {v}）'),
    ('P4 預告出現', '沒有看到審判預告。預告是兩條線：直的那種是 x=a 和 x=a+20 兩條垂直線，從 y=24 畫到 y=60；橫的那種是 y=b 和 y=b+10 兩條水平線，從 x=0 畫到 x=127。兩條線中間是安全區'),
    ('P4 預告期間七段照常', '審判預告期間七段的時間沒有繼續走'),
    ('P5 預告約 3 秒後時停', '預告線出現 3 秒後要進入時間停止（七段停住、玩家和子彈不能動），現在 {v} ms'),
    ('P5 時停中七段不變', '時間停止期間七段的時間還在走'),
    ('P5 等 1.5 秒後塗黑', '時間停止 1.5 秒後要把兩條線以外的區域（y=24～60）全部塗黑，現在沒有大面積塗黑（{v}）'),
    ('P5 之後自動恢復', '塗黑 0.5 秒後要清掉黑色、恢復時間，現在一直停住（遊戲卡住）'),
    ('恢復後還能移動', '時間停止恢復後玩家不能移動'),
    ('P5 塗黑蓋到玩家時 HP-1', '玩家在攻擊範圍內被塗黑，但 LED 血量沒有少一顆'),
    ('P6 150 秒內分出勝負', '一直射擊亞歷山大很久都沒有分出勝負（血量扣不到 0 或沒有進結算畫面）'),
    ('P6 結束後七段停住', '遊戲結束後七段的時間還在跑，應該停在通關時間'),
    ('P6 失敗畫面：第 1 行大字', '失敗畫面第 1 行沒有大字 "Failed"'),
    ('P6 勝利畫面：第 1 行大字', '勝利畫面第 1 行沒有大字 "Complete"'),
    ('P6 失敗畫面：小字', '失敗畫面下方沒有用 5×7 小字顯示亞歷山大剩餘血量'),
    ('P6 勝利畫面：小字', '勝利畫面下方沒有用 5×7 小字顯示成就 "Sins of the Creator I"'),
]
def stage_of(name):
    if name.startswith('P1/P2'): return 'P2'
    if name.startswith('恢復後'): return 'P5'
    m = re.match(r'(P[1-6])', name); return m.group(1) if m else '?'
def speak(name):
    v = re.search(r'（([^）]*)）', name); v = v.group(1) if v else ''
    for k, t in SAY:
        if name.startswith(k): return t.replace('{v}', v)
    return name

if hasattr(A, 'SAY'): SAY = A.SAY
if hasattr(A, 'stage_of'): stage_of = A.stage_of
def log(obj):
    with open(os.path.join(run_dir, 'bot_log.txt'), 'a', encoding='utf-8') as f: f.write(json.dumps(obj, ensure_ascii=False) + '\n')

console = os.path.join(run_dir, 'console.txt')
fbdir = os.path.join(run_dir, 'feedback')
answer = os.path.join(run_dir, 'Keil', 'answer.c')
t0 = time.time(); handled = set(); last_seen = time.time()
passed = set()   # 曾經整段通過的階段：只有這些壞掉才算「前面做好的壞了」
rolled = set()   # 已經對哪幾項用過 b（回到上一個驗收版本），每項最多一次
log({'event': 'start', 'items': items, 't': time.strftime('%H:%M:%S')})
while time.time() - t0 < 5 * 3600:
    time.sleep(3)
    if os.path.exists(os.path.join(run_dir, 'finished.txt')): break
    try: txt = open(console, encoding='utf-8', errors='ignore').read()
    except OSError: continue
    if '全部做完' in txt: break
    waits = re.findall(r'等待模擬驗收：(item(\d+)_r(\d+)\.txt)', txt)
    if not waits: continue
    fname, k, rnd = waits[-1]; k = int(k); rnd = int(rnd)
    path = os.path.join(fbdir, fname)
    if fname in handled or os.path.exists(path): continue
    time.sleep(2)   # 等 answer.c 寫完
    stuck = False
    try:
        res = A.check(answer)
    except Exception as ex:   # 評分程式本身出錯：不能讓 Ask2 一直等，記下來並當作通過（模擬逾時例外：當作程式卡住）
        log({'event': 'bot_error', 'item': k, 'round': rnd, 'err': repr(ex)[:300]})
        stuck = 'SIM_TIME_LIMIT' in repr(ex)
        res = []
    if res is None:
        msg = '程式在電腦模擬器上編不過，請確認輸出的是完整的 answer.c'
    else:
        done_stages = set(items[:k])
        cur = items[k - 1] if k - 1 < len(items) else '?'
        IGNORE = ('P1 開機時 LED 全暗',) if not _m else ()   # 題目沒要求，只是參考資訊
        res = [(n, ok) for n, ok in res if not n.startswith(IGNORE)]
        now_bad = [n for n, ok in res if not ok and stage_of(n) == cur]
        for st in done_stages:
            L = [ok for n, ok in res if stage_of(n) == st]
            if L and all(L): passed.add(st)
        old_bad = [n for n, ok in res if not ok and stage_of(n) in passed and stage_of(n) != cur]
        parts = [speak(n) for n in now_bad]
        if old_bad: parts.append(('另外' if parts else '') + '前面已經做好的功能壞了：' + '、'.join(speak(n) for n in old_bad))
        msg = '；'.join(parts[:4])   # 一次最多講 4 件事（考場上也不會一次講太多）
        if stuck: msg = '照題目操作時程式沒有反應、流程卡住了（例如按鍵後沒有進到下一個畫面，或一直停在同一個狀態），請檢查這一項的流程'
        # 考生策略：改這一項時把前面驗收過的功能弄壞，給一次機會修；還是壞就輸入 b 回到上一個驗收版本，重做這一項
        if old_bad and 1 <= rnd <= 2 and k not in rolled:
            rolled.add(k); msg = 'b'
    with open(path, 'w', encoding='utf-8') as f: f.write(msg)
    handled.add(fname)
    log({'event': 'rollback' if msg == 'b' else 'feedback', 'item': k, 'round': rnd, 'stage': items[k - 1] if k - 1 < len(items) else '?', 'pass': msg == '', 'msg': msg, 'min': round((time.time() - t0) / 60, 1)})
log({'event': 'end', 'min': round((time.time() - t0) / 60, 1)})
