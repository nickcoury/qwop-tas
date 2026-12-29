"""Restarts from whoever leads at a random step and searches on to the finish; also polishes endings.
example: python3 approaches/beam-search/extend.py --out work/x --init 'work/a/*.txt' 'work/starts/*.txt' --minutes 30"""
import argparse, os, random, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from common import *

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--out', required=True)
ap.add_argument('--init', nargs='+', default=[f'{os.path.dirname(__file__)}/seeds/glitch/*.txt', 'runs/help-glitch/*.txt'])
ap.add_argument('--minutes', type=float, default=30)
ap.add_argument('--seed', type=int, default=1)
ap.add_argument('--first', type=int, default=60, help='earliest step to restart from')
ap.add_argument('--last', type=int, default=560)
a = ap.parse_args()
R, end, n = random.Random(a.seed * 37 + 5), time.time() + 60 * a.minutes, 0
os.makedirs(a.out, exist_ok=True)
while time.time() < end:
    n += 1
    table = leads(expand(a.init + [a.out + '/*.txt']))
    t = R.choice([t for t in table if a.first <= t <= a.last])
    x, _, f = R.choice(table[t][:3])
    out = f'{a.out}/{a.seed}_{n}.txt'
    r = search(out, 400, **{'from': f, 'at': t}, lib=f'{os.path.dirname(__file__)}/seeds/glitch',
               seed=R.randint(1, 9**9), tb=300, W=R.choice([1500, 3000, 3000]), K=24, CH=R.choice([2, 2, 3]),
               vw=R.choice([4, 4, 6, 9]), pp=R.choice([.75, .9]), nmax=R.choice([100000, 400000]), yw=R.choice([0, .3]),
               pl=R.choice([.2, .5]), vb=0, per=R.choice([6, 20]), cp=R.choice([6, 12]), hz=20, q=.1, lam=3e-7, tqs=.7,
               gw=3, mut=.3, lean=0, tw=0, cap=3000, vcap=3000, bal=.05)
    print(f'{r[0]} {r[0] / 30:.3f}s ticks{r[1]}' if r else '9999 unfinished', out, f'from {f} at {t} ({x:.1f} m)', flush=True)
