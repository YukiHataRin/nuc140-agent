import re, subprocess, os, hashlib, shutil
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../..'))
V = os.path.join(ROOT, 'Keil/v2/next')
def build(src, exe, extra_inc=()):
    gcc = shutil.which('gcc')
    includes = [V, os.path.join(ROOT, 'Keil/v2'), V + '/sim',
                os.path.join(ROOT, 'Keil/v2/sim'), *extra_inc]
    sources = [src, V + '/exam_core.c', V + '/sim/exam_hw_sim.c']
    if gcc:
        cmd = [gcc, '-std=c99', '-O0', '-w']
        cmd += ['-I' + p for p in includes] + sources + ['-lm', '-o', exe]
    else:
        tcc_dir = os.path.join(ROOT, 'tools', 'tcc')
        tcc = os.path.join(tcc_dir, 'tcc.exe')
        if os.name != 'nt' or not os.path.isfile(tcc):
            return False, 'gcc not found and bundled Windows TinyCC is unavailable'
        cmd = [tcc, '-w', '-I', os.path.join(tcc_dir, 'include'),
               '-I', os.path.join(tcc_dir, 'include', 'winapi'),
               '-L', os.path.join(tcc_dir, 'lib')]
        cmd += [arg for path in includes for arg in ('-I', path)]
        cmd += sources + ['-o', exe]
    r = subprocess.run(cmd, capture_output=True, text=True)
    return r.returncode == 0, r.stderr
def run(exe, script, tmp='/tmp/simlib.sim'):
    open(tmp, 'w').write(script)
    r = subprocess.run([exe, tmp], capture_output=True, text=True, timeout=180)
    dumps = []; cur = None; tones = []
    for line in r.stdout.splitlines():
        m = re.match(r'=== DUMP (\S+) t=(\d+) game=(\d+) paused=(\d+) SEG\[(.{4})\] LED\[(\d{4})\].*tone=(\d+)', line)
        if m:
            cur = dict(label=m.group(1), t=int(m.group(2)), game=int(m.group(3)), paused=int(m.group(4)), seg=m.group(5), led=m.group(6), tone=int(m.group(7)), lcd=[]); dumps.append(cur); continue
        m = re.match(r'\s*\[t=(\d+)\] TONE (\d+)', line)
        if m: tones.append((int(m.group(1)), int(m.group(2))))
        m = re.match(r'\s*(\d+) \|([#.]{128})\|', line)
        if m and cur is not None: cur['lcd'].append(m.group(2))
        if line.startswith('(blank LCD)') and cur is not None: cur['lcd'] = ['.' * 128] * 64
    return dumps, tones, r.stdout
def px(d, x, y): return bool(d['lcd']) and 0 <= x < 128 and 0 <= y < 64 and d['lcd'][y][x] == '#'
def ink(d, x0=0, y0=0, x1=127, y1=63): return sum(1 for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if px(d, x, y))
def region_hash(d, x0, y0, x1, y1): return hashlib.md5(''.join(d['lcd'][y][x0:x1 + 1] for y in range(y0, y1 + 1)).encode()).hexdigest() if d['lcd'] else ''
def vline(d, x, y0=0, y1=63): return sum(1 for y in range(y0, y1 + 1) if px(d, x, y))
def hline(d, y, x0=0, x1=127): return sum(1 for x in range(x0, x1 + 1) if px(d, x, y))
def blobs(d, x0, y0, x1, y1, maxsize=200):
    seen = set(); out = []
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if (x, y) in seen or not px(d, x, y): continue
            st = [(x, y)]; comp = []; seen.add((x, y))
            while st:
                a, b = st.pop(); comp.append((a, b))
                for na in (a - 1, a, a + 1):
                    for nb in (b - 1, b, b + 1):
                        if x0 <= na <= x1 and y0 <= nb <= y1 and (na, nb) not in seen and px(d, na, nb):
                            seen.add((na, nb)); st.append((na, nb))
            if len(comp) <= maxsize:
                xs = [c[0] for c in comp]; ys = [c[1] for c in comp]
                out.append((min(xs), min(ys), max(xs), max(ys), len(comp)))
    return out
def report(res):
    for name, ok in res: print(('PASS ' if ok else 'FAIL ') + name)
    print('SCORE %d/%d' % (sum(1 for _, ok in res if ok), len(res)))
