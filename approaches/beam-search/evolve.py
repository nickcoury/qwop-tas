"""Self-tuning evolution: restarts the beam search from the leading runs and mutates its settings towards what worked.
example: python3 approaches/beam-search/evolve.py --out work/a --minutes 60 --workers 2"""
import argparse, json, os, random, shutil, sys, threading, time
sys.path.insert(0, os.path.dirname(__file__))
from common import *

PRESETS = {
    # sliding on his back with huge torque releases: runs/help-glitch
    'glitch': dict(cap=1.2e7, tb=650, budget=[36000, 72000, 72000], seeds='glitch', space=dict(
        CH=[1, 1, 2, 2, 3], vw=[1.5, 2, 3, 4, 6], pp=[.45, .6, .75, .9], nmax=[4e5, 1e6], yw=[0, .15, .3, .6],
        pl=[0, .3, .5, .7], vb=[0, .4, .7, 1.5], hz=[12, 20, 35], q=[.05, .1, .25], per=[3, 6, 12, 20],
        cp=[3, 6, 12, 24], K=[16, 24, 40], lam=[3e-7, 1e-6], tqs=[.2, .4, .7], gw=[1, 3, 6], mut=[.3, .6],
        lean=[0], tw=[0], cap=[3000], vcap=[3000], bal=[0, .05, .1])),
    # upright running with a few minutes of pauses: runs/short-pause
    'short': dict(cap=18000, tb=420, budget=[12000, 20000, 30000], seeds='running', space=dict(
        CH=[4, 6, 8, 8], vw=[1.5, 2.5, 4], pp=[.2, .4, .6], nmax=[400, 1500, 5000], yw=[1, 2], pl=[.5, .7, .8],
        vb=[1.5, 2.5, 3.5], hz=[50, 70], q=[.15, .3], per=[15, 30], cp=[4, 8], K=[8, 12], lam=[5e-5, 2e-4, 5e-4],
        tqs=[.7, 1], gw=[.6, 1], mut=[.3, .45], lean=[0], tw=[0, .01, .03], slack=[300, 1000], cap=[6000],
        vcap=[6000], bal=[0])),
}
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('--out', required=True, help='work folder, e.g. work/a')
ap.add_argument('--minutes', type=float, default=60)
ap.add_argument('--workers', type=int, default=2, help='one per physical core')
ap.add_argument('--preset', choices=PRESETS, default='glitch')
ap.add_argument('--init', nargs='*', help='run files to start from (globs)')
a = ap.parse_args()
P = PRESETS[a.preset]
space, end = P['space'], time.time() + 60 * a.minutes
category = 'help-glitch' if a.preset == 'glitch' else 'short-pause'
init = a.init or [f'{os.path.dirname(__file__)}/seeds/{P["seeds"]}/*.txt', f'runs/{category}/*.txt']
runs = {f: header(f)[0] for f in expand(init + [a.out + '/*.txt'])}
history, lock, count = [], threading.Lock(), [len(glob.glob(a.out + '/*.txt'))]
if os.path.exists(a.out + '/history.json'):
    history = json.load(open(a.out + '/history.json'))
os.makedirs(a.out, exist_ok=True)


def worker(w):
    rnd = random.Random(time.time() + w * 77)
    while time.time() < end:
        with lock:
            n = count[0]
            count[0] += 1
            c = {k: rnd.choice(v) for k, v in space.items()}
            if len(history) > 10 and rnd.random() < .8:  # mutate one of the ten fastest settings
                c = dict(rnd.choice(sorted(history, key=lambda h: -h[0])[:10])[1])
                for k in rnd.sample(list(space), rnd.choice([1, 2, 3])):
                    c[k] = rnd.choice(space[k])
            lib = f'{a.out}/lib{w}'
            shutil.rmtree(lib, ignore_errors=True)
            os.makedirs(lib)
            for i, f in enumerate(sorted(runs, key=runs.get)[:rnd.choice([6, 12, 20])]):
                shutil.copy(f, f'{lib}/{i}.txt')
            table = {t: [r for r in v if r[1] < P['cap']] for t, v in leads(list(runs)).items()}
            steps = [t for t, v in table.items() if len(v) >= 3]
            start, x0, opt = 0, 0, dict(pre=rnd.choice([9, 9, 15]))
            if steps and rnd.random() < .85:
                start = rnd.choice(steps)
                x0, _, f = rnd.choice(table[start][:3])
                opt = {'from': f, 'at': start}
        out = f'{a.out}/{n}.txt'
        r = search(out, P['tb'] + 250, W=int(rnd.choice(P['budget']) / c['K']), lib=lib, tb=P['tb'],
                   seed=rnd.randint(1, 10**7), **opt, **c)
        with lock:
            if r and r[1] < P['cap']:
                runs[out] = r[0]
                if r[0] - start > 150:
                    history.append(((99.5 - x0) / max(1, r[0] - start - (12 if start else 0)) * 30, c))
                    json.dump(history, open(a.out + '/history.json', 'w'))
            line = f'{r[0]} {r[0] / 30:.3f}s ticks{r[1]}' if r else '9999 unfinished'
            print(line, out, opt, flush=True)
            open(a.out + '/log.txt', 'a').write(f'{line} {out} {opt} {c}\n')


threads = [threading.Thread(target=worker, args=(i,)) for i in range(a.workers)]
[t.start() for t in threads]
[t.join() for t in threads]
