import json, os, sys, subprocess, re
HERE = os.path.dirname(os.path.abspath(__file__))
SOP = os.path.join(HERE, '..', '..', 'sop')
TOOLS = HERE
run = sys.argv[1]
PP, TG = 95.0, 7.0          # exam CPU: prompt tok/s, gen tok/s
d = os.path.join(SOP, run, 'out')
n = lambda v: v if isinstance(v, (int, float)) else 0
rows = [json.loads(l) for l in open(os.path.join(d, 'metrics.jsonl'), encoding='utf-8-sig') if l.strip()]
cache = os.path.join(SOP, run, 'exam_grades.json')
grades = json.load(open(cache)) if os.path.exists(cache) else {}
os.environ['ALEX_TMP'] = os.environ.get('ALEX_TMP') or os.path.join(SOP, run, 'bot_tmp')
def grade(path):
    out = subprocess.run([sys.executable, os.path.join(TOOLS, 'alex_points.py'), path], capture_output=True, text=True).stdout
    m = re.search(r'P1=(\d+) P2=(\d+) P3=(\d+) P4=(\d+) P5=(\d+) P6=(\d+) total=(\d+)', out)
    return [int(x) for x in m.groups()] if m else None
t = 0.0; out = []
for r in rows:
    lab = r['round']; tm = r.get('timings') or {}
    pn = n(tm.get('prompt_n')) or (14000 if r.get('finish') == 'overthink' else 0)
    gen = n(r.get('completion_tokens')) or n(r.get('thought_chunks'))
    sec = pn / PP + gen / TG + 20            # +20 s Keil compile/checks
    t += sec
    c = os.path.join(d, lab + '.c')
    g = None
    if os.path.exists(c) and lab != 'design_0':
        if lab not in grades: grades[lab] = grade(c)
        g = grades[lab]
    out.append((lab, round(t / 60, 1), r.get('finish'), g))
json.dump(grades, open(cache, 'w'))
for o in out: print(*o)
