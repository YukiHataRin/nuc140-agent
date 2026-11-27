"""第三次上機考模擬題用的模擬器工具（互動式：一邊跑一邊看畫面再決定下一步）。

用法：
    s = Sim.build(answer_c)            # 編譯失敗回傳 (None, 錯誤訊息)
    s.cmd('wait 300'); d = s.dump('x')  # d['lcd'] 64 列字串，d['seg']、d['led']、d['pwm']、d['vr']...
    s.events                            # [(t, 'PWM', hz) / (t, 'TONE', hz) / (t, 'LED', '1110') / (t, 'SEG', '__10')]
"""
import os, re, subprocess, shutil, hashlib
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../..'))
V = os.path.join(ROOT, 'Keil/v2/next')
EXAM3 = os.path.join(ROOT, 'eval/exam3')
_REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
if os.path.isfile(os.path.join(_REPO, 'library', 'exam.h')):   # GitHub 匯出版的資料夾配置：sim/ 和 library/ 在 repo 根目錄
    ROOT = _REPO; V = os.path.join(ROOT, 'library'); EXAM3 = os.path.join(ROOT, 'eval/exam3')
TMP = os.environ.get('ALEX_TMP', '/tmp')

HDR = re.compile(r'=== DUMP (\S+) t=(\d+) game=(\d+) paused=(\d+) SEG\[(.{4})\] LED\[(\d{4})\] RGB\[(\d)(\d)(\d)\] tone=(\d+) DP\[(\d)(\d)(\d)(\d)\](?: PWM=(\d+) VR=(\d+))?')
EV = re.compile(r'\s*\[t=(\d+)\] (PWM|TONE|LED|SEG|RGBPWM) (\S+)')
SIM_LIMIT_MS = 900000
EVU = re.compile(r'\s*\[t=(\d+)\] UART TX "(.*)"$')


def build(src, exe):
    gcc = shutil.which('gcc')
    inc = [os.path.dirname(os.path.abspath(src)), V, os.path.join(ROOT, 'Keil/v2'), V + '/sim', os.path.join(ROOT, 'Keil/v2/sim'), EXAM3, os.path.join(ROOT, 'Keil')]
    srcs = [src, V + '/exam_core.c', V + '/sim/exam_hw_sim.c']
    if gcc:
        rh = os.path.join(V, 'sim', 'sim_rand.h')
        inc_rand = ['-include', rh] if os.path.isfile(rh) else []
        cmd = [gcc, '-std=c99', '-O0', '-w'] + inc_rand + ['-I' + p for p in inc] + srcs + ['-lm', '-o', exe]
    else:
        tcc_dir = os.path.join(ROOT, 'tools', 'tcc'); tcc = os.path.join(tcc_dir, 'tcc.exe')
        if not os.path.isfile(tcc): return False, 'no compiler'
        cmd = [tcc, '-w', '-I', os.path.join(tcc_dir, 'include'), '-I', os.path.join(tcc_dir, 'include', 'winapi'), '-L', os.path.join(tcc_dir, 'lib')]
        cmd += [a for p in inc for a in ('-I', p)] + srcs + ['-o', exe]
    r = subprocess.run(cmd, capture_output=True, text=True)
    return r.returncode == 0, r.stderr


class Sim:
    def __init__(self, exe):
        self.p = subprocess.Popen([exe, '-'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, bufsize=1)
        self.events = []; self.n = 0; self.t = 0; self.dead = False

    @staticmethod
    def build(src, name='e3'):
        os.makedirs(TMP, exist_ok=True)
        exe = os.path.join(TMP, name + ('.exe' if os.name == 'nt' else ''))
        ok, err = build(src, exe)
        if not ok: return None, err
        return Sim(exe), ''

    def _send(self, text):
        if self.dead: return []
        self.n += 1; tag = 's%d' % self.n
        try:
            self.p.stdin.write(text.rstrip('\n') + '\nsync %s\n' % tag); self.p.stdin.flush()
        except (BrokenPipeError, OSError):
            self.dead = True; return []
        out = []
        while True:
            line = self.p.stdout.readline()
            if not line: self.dead = True; break
            if line.startswith('=== SYNC ' + tag):
                self.t = int(line.split('t=')[1]); break
            out.append(line.rstrip('\n'))
        for l in out:
            mu = EVU.match(l)
            if mu:
                self.events.append((int(mu.group(1)), 'UART', mu.group(2).replace('\\n', '\n').replace('\\r', '\r'))); continue
            m = EV.match(l)
            if m:
                v = m.group(3)
                self.events.append((int(m.group(1)), m.group(2), int(v) if v.isdigit() and m.group(2) in ('PWM', 'TONE') else v))
        return out

    def cmd(self, text): return self._send(text)
    def wait(self, ms):
        if self.t > SIM_LIMIT_MS: raise RuntimeError('SIM_TIME_LIMIT')   # 驗收程式自己的保險：模擬時間超過上限就停
        return self._send('wait %d' % ms)
    def key(self, k, hold=60): return self._send('key %d %d' % (k, hold))
    def press(self, k): return self._send('press %d' % k)
    def release(self): return self._send('release')
    def pb15(self): return self._send('pb15')
    def vr(self, v): return self._send('vr %d' % max(0, min(4095, int(v))))
    def uart(self, text): return self._send('uartline ' + text)
    def raw_out(self, text): return self._send(text)

    def dump(self, label='d', lcd=True):
        out = self._send(('dump ' if lcd else 'state ') + label)
        d = None
        for l in out:
            m = HDR.match(l)
            if m:
                g = m.groups()
                d = dict(label=g[0], t=int(g[1]), game=int(g[2]), paused=int(g[3]), seg=g[4], led=g[5], rgb=(int(g[6]), int(g[7]), int(g[8])),
                         tone=int(g[9]), dp=g[10:14], pwm=int(g[14] or 0), vr=int(g[15] or 0), lcd=[], sleep=False)
                continue
            if d is None: continue
            if l.startswith('SLEEP'): d['sleep'] = True
            if l.startswith('(blank LCD)'): d['lcd'] = ['.' * 128] * 64
            m = re.match(r'\s*(\d+) \|([#.]{128})\|', l)
            if m: d['lcd'].append(m.group(2))
        if d is not None and not d['lcd']: d['lcd'] = ['.' * 128] * 64
        return d

    def close(self):
        try:
            if not self.dead: self.p.stdin.write('quit\n'); self.p.stdin.flush()
        except OSError: pass
        try: self.p.wait(timeout=5)
        except Exception: self.p.kill()

    def sounds(self, t0=0, t1=1 << 31, kind=('PWM',)):
        return [(t, k, v) for t, k, v in self.events if k in kind and t0 <= t <= t1]


# ---------------- 畫面工具 ----------------
def px(d, x, y): return bool(d) and 0 <= x < 128 and 0 <= y < 64 and d['lcd'][y][x] == '#'
def ink(d, x0=0, y0=0, x1=127, y1=63): return sum(1 for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if px(d, x, y))
def hrun(d, y, x0=0, x1=127): return sum(1 for x in range(x0, x1 + 1) if px(d, x, y))
def region(d, x0, y0, x1, y1): return [d['lcd'][y][x0:x1 + 1] for y in range(y0, y1 + 1)]


def blobs(d, x0=0, y0=0, x1=127, y1=63, conn8=True):
    """連通區塊 [(x0, y0, x1, y1, 點數)]"""
    seen = set(); out = []
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if (x, y) in seen or not px(d, x, y): continue
            st = [(x, y)]; seen.add((x, y)); xs = []; ys = []
            while st:
                a, b = st.pop(); xs.append(a); ys.append(b)
                for na in (a - 1, a, a + 1):
                    for nb in (b - 1, b, b + 1):
                        if (not conn8) and na != a and nb != b: continue
                        if x0 <= na <= x1 and y0 <= nb <= y1 and (na, nb) not in seen and px(d, na, nb):
                            seen.add((na, nb)); st.append((na, nb))
            out.append((min(xs), min(ys), max(xs), max(ys), len(xs)))
    return out


def asset_bits(name):
    """eval/exam3/assets/<name>.h 的 ExBitmap → set((x,y))"""
    txt = open(os.path.join(EXAM3, 'assets', name + '.h'), encoding='utf-8').read()
    w, h = [int(v) for v in re.search(r'=\s*\{(\d+)u,\s*(\d+)u', txt).groups()]
    data = [int(v, 16) for v in re.findall(r'0x([0-9a-fA-F]{2})', txt)]
    pts = set()
    for y in range(h):
        for x in range(w):
            if data[(y // 8) * w + x] >> (y % 8) & 1: pts.add((x, y))
    return pts, w, h


def bitmap_match(d, name, ox=0, oy=0):
    """圖片在 (ox,oy) 的黑點有幾成真的亮著（0~1）"""
    pts, w, h = asset_bits(name)
    if not pts: return 0.0
    return sum(1 for x, y in pts if px(d, ox + x, oy + y)) / len(pts)


def near(a, b, tol): return a is not None and b is not None and abs(a - b) <= tol


def has_freq(evts, hz, tol=0.04):
    return any(abs(v - hz) <= max(3, hz * tol) for _, _, v in evts if v)
