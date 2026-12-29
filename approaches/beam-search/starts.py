"""Searches fast starts (first 16 m) that wind torque up on the "click to begin" screen, before the clock starts.
example: python3 approaches/beam-search/starts.py --out work/starts --minutes 20 --seed 1"""
import argparse, math, os, random, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from common import *

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--out', required=True)
ap.add_argument('--minutes', type=float, default=20)
ap.add_argument('--seed', type=int, default=1)
a = ap.parse_args()
R, end, n, best = random.Random(a.seed * 7), time.time() + 60 * a.minutes, 0, []
os.makedirs(a.out, exist_ok=True)
while time.time() < end:
    n += 1
    pre, c = int(math.exp(R.uniform(10, 14))), {}
    if best and R.random() < .5:
        _, pre, c = R.choice(sorted(best, key=lambda z: z[0])[:6])
        c = dict(c)
        if R.random() < .6:
            pre = int(pre * R.uniform(.7, 1.4))
    c.update(CH=R.choice([1, 1, 2, 2, 3]), vw=R.choice([1.5, 3, 5]), yw=R.choice([0, .3]), pl=R.choice([0, .3, .5]),
             W=R.choice([1000, 2000, 4000]), per=R.choice([6, 20, 60]), pp=R.choice([.6, .75, .9]))
    out = f'{a.out}/{a.seed}_{n}.txt'
    r = search(out, 150, goal=160, lib=f'{os.path.dirname(__file__)}/seeds/glitch', seed=R.randint(1, 9**9), pre=pre,
               tb=100, K=24, nmax=400000, cp=12, lam=3e-7, tqs=.7, gw=3, mut=.3, lean=0, tw=0, cap=3000, vcap=3000,
               bal=.05, hz=20, q=.1, vb=0, **c)
    if r:
        best.append((r[0], pre, c))
        print(r[0], f'pre{pre} ticks{r[1]}', out, flush=True)
