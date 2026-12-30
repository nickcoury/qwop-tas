"""No-pause 100 m from a restart with R (the start speedrun.com times from). Imitates seeds/running, restarts from leaders.
example: QWOP_FINISH=any python3 approaches/beam-search/nopause.py --out work/np --minutes 60 --seed 1"""
import argparse, os, random, shutil, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from common import *

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--out', required=True)
ap.add_argument('--minutes', type=float, default=60)
ap.add_argument('--seed', type=int, default=1)
ap.add_argument('--pre', type=int, default=-1, help='-1: start with R. n: ticks on the intro screen of a fresh page')
ap.add_argument('--fresh', type=float, default=.35, help='chance of searching from the start line')
a = ap.parse_args()
R, end, n, good = random.Random(a.seed), time.time() + 60 * a.minutes, 0, []
os.makedirs(a.out, exist_ok=True)
S = dict(W=[1200, 2000, 3000], K=[8, 12], CH=[6, 8, 8], vw=[1.5, 2.5, 4], yw=[1, 2], pl=[.5, .7, .85], vb=[1.5, 2.5, 3.5],
         hz=[50, 70], q=[.15, .3], per=[15, 30, 60], cp=[4, 8], mut=[.3, .45], gw=[.6, 1], slack=[150, 300, 1000],
         tw=[0, .03, .1], lean=[0], cap=[6000], vcap=[6000], hold=[14])
while time.time() < end:
    n += 1
    mine = expand([a.out + '/*.txt'])
    c = {k: R.choice(v) for k, v in S.items()}
    if len(good) > 5 and R.random() < .7:
        c = dict(R.choice(sorted(good, key=lambda g: -g[0])[:6])[1])
        for k in R.sample(list(S), 2):
            c[k] = R.choice(S[k])
    lib = f'{a.out}/lib{a.seed}'
    shutil.rmtree(lib, ignore_errors=True)
    os.makedirs(lib)
    pool = expand([f'{os.path.dirname(__file__)}/seeds/running/*.txt', 'runs/no-pause/*.txt']) + mine
    for i, f in enumerate(sorted(pool, key=lambda f: header(f)[0])[:R.choice([8, 16, 30])]):
        shutil.copy(f, f'{lib}/{i}.txt')
    start, x0, opt = 0, 0, dict(pre=a.pre)
    table = leads(mine) if mine else {}
    if len(mine) >= 3 and R.random() > a.fresh:
        start = R.choice(list(table))
        x0, _, f = R.choice(table[start][:3])
        opt = {'from': f, 'at': start}
    out = f'{a.out}/{a.seed}_{n}.txt'
    r = search(out, 700, lib=lib, tb=420, seed=R.randint(1, 10**8), **opt, **c)
    if r and r[0] - start > 200:
        good.append(((99 - x0) / (r[0] - start) * 30, c))
    print(f'{r[0]} {r[0] / 30:.3f}s' if r else '9999', out, opt, c, flush=True)
