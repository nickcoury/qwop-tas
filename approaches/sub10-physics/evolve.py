#!/usr/bin/env python3
"""Autonomous evolutionary + sliding-window chunk-beam optimizer v2 for QWOP TAS (AVX2/OpenMP).
Targets BOTH strict 100m (help-glitch) and 98.9m jump-fall (QWOP_FINISH=any), feeding every
new record back into work/elite_lib/ and auto-polishing endgames."""
import argparse, glob, os, random, shutil, subprocess, sys, time


def check_run(path, finish_any=False):
    env = dict(os.environ, QWOP_FINISH='any' if finish_any else '')
    r = subprocess.run(['build/check', path, '1000000'], capture_output=True, text=True, env=env)
    if r.returncode != 0 or 'LANDED' not in r.stdout:
        return None
    try:
        return int(r.stdout.strip().splitlines()[-1].split()[0])
    except Exception:
        return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--minutes', type=float, default=18.0)
    ap.add_argument('--seed', type=int, default=3000)
    ap.add_argument('--best', default='work/best_100m.txt')
    ap.add_argument('--best-jf', default='work/best_jf.txt')
    ap.add_argument('--lib', default='work/elite_lib')
    ap.add_argument('--starts', default='work/starts2')
    args = ap.parse_args()

    rng = random.Random(args.seed)
    os.makedirs(args.lib, exist_ok=True)
    os.makedirs('work/evo2', exist_ok=True)

    # Seed best_100m and best_jf from fastest existing verified runs
    best_t = 10**9
    for cand in [args.best] + sorted(glob.glob('runs/help-glitch/*.txt') + glob.glob('work/p250_*_pol.txt') + glob.glob('work/sub188_*.txt')):
        if os.path.exists(cand):
            t = check_run(cand, False)
            if t and t < best_t:
                best_t = t
                if os.path.abspath(cand) != os.path.abspath(args.best):
                    shutil.copyfile(cand, args.best)
                shutil.copyfile(cand, os.path.join(args.lib, f'rec100_{t}.txt'))

    best_jf = 10**9
    for cand in [args.best_jf] + sorted(glob.glob('runs/jump-fall/*.txt') + glob.glob('work/jf_*.txt')):
        if os.path.exists(cand):
            t = check_run(cand, True)
            if t and t < best_jf:
                best_jf = t
                if os.path.abspath(cand) != os.path.abspath(args.best_jf):
                    shutil.copyfile(cand, args.best_jf)
                shutil.copyfile(cand, os.path.join(args.lib, f'recjf_{t}.txt'))

    # Collect super-starts (sorted by x@120)
    start_files = sorted(glob.glob(os.path.join(args.starts, '*.txt')) + glob.glob('work/superstart_*.txt'))
    print(f'[evolve2] Start best 100m={best_t} ({best_t/30:.3f}s) | jump-fall={best_jf} ({best_jf/30:.3f}s) | starts={len(start_files)} | budget={args.minutes:.1f}m', flush=True)

    t_end = time.time() + args.minutes * 60.0
    round_id = 0

    # Recipes exploiting our Seated-Upright 5.59 m/s discovery + Double-Pause + Hurdle-Kick!
    recipes = [
        # (name, CH, W, K, vw, pp, ppPair, vcw, airw, flatw, ftlw)
        ('seated_vert_ch4',  4, 2800, 34, 7.0, 0.58, 0.60, 15.0, 1.0, 1.5, 0.0),
        ('seated_vert_ch5',  5, 2800, 34, 7.5, 0.60, 0.60, 18.0, 1.2, 2.0, 0.0),
        ('double_pause_vw6', 4, 2800, 36, 6.2, 0.58, 0.55, 10.0, 0.6, 0.5, 0.0),
        ('high_speed_vw8',   5, 2800, 34, 8.5, 0.60, 0.60, 15.0, 1.0, 0.8, 0.0),
        ('hurdle_kick_ftl',  4, 2800, 34, 7.0, 0.62, 0.60, 15.0, 1.0, 0.5, 3.0),
        ('fine_ch3_wide',    3, 3000, 34, 6.0, 0.58, 0.55, 10.0, 0.6, 0.5, 0.0),
        ('ultra_upright',    4, 2600, 34, 7.5, 0.62, 0.65, 22.0, 1.5, 3.0, 0.0),
    ]

    while time.time() < t_end:
        round_id += 1
        rem = t_end - time.time()
        if rem < 20:
            break

        rname, ch, W, K, vw, pp, ppPair, vcw, airw, flatw, ftlw = rng.choice(recipes)
        roll = rng.random()

        cmd = ['./work/chunk_beam']
        out_path = f'work/evo2/r{round_id:03d}_{rname}.txt'
        lib_arg = args.lib  # Pure elite 5.38-5.45 m/s library!

        if roll < 0.25 and start_files:
            sf = rng.choice(start_files)
            at = rng.choice([70, 90, 110, 120])
            at_label = f'{os.path.basename(sf)[:-4]}@{at}'
            cmd += [f'from={sf}', f'at={at}']
            tb = min(75, rem - 5)
        elif roll < 0.48:
            # Optimize first half of current best (0..240)
            at = rng.choice([30, 55, 80, 105, 135, 170, 210])
            at_label = f'best@{at}'
            cmd += [f'from={args.best}', f'at={at}']
            tb = min(70, rem - 5)
        elif roll < 0.78:
            # Optimize hurdle & second half (240..460)
            at = rng.choice([250, 275, 295, 320, 360, 400, 440])
            at_label = f'best@{at}'
            cmd += [f'from={args.best}', f'at={at}']
            tb = min(55, rem - 5)
        else:
            # Endgame kick (both 100m and jump-fall!)
            at = max(10, best_t - rng.choice([35, 55, 75, 100]))
            ch = 3
            W = 3200
            at_label = f'best@{at}'
            cmd += [f'from={args.best}', f'at={at}']
            tb = min(35, rem - 5)

        sd = rng.randint(1, 999999)
        cmd += [
            f'W={W}', f'K={K}', f'CH={ch}', f'vw={vw}', f'pp={pp}', f'ppPair={ppPair}',
            f'vcw={vcw}', f'airw={airw}', f'flatw={flatw}', f'ftlw={ftlw}',
            f'tmax={best_t}', f'tb={tb:.0f}', f'seed={sd}', f'lib={lib_arg}', f'out={out_path}'
        ]

        t0 = time.time()
        res = subprocess.run(cmd, capture_output=True, text=True)
        dt = time.time() - t0
        last_line = [ln for ln in res.stdout.splitlines() if ln.strip()][-1] if res.stdout.strip() else 'no-out'

        t_new = check_run(out_path, False) if os.path.exists(out_path) else None
        if t_new and t_new < best_t:
            old_t = best_t
            best_t = t_new
            shutil.copyfile(out_path, args.best)
            shutil.copyfile(out_path, os.path.join(args.lib, f'rec100_{t_new}.txt'))
            print(f'*** NEW 100m WR! r{round_id:03d} [{rname} {at_label}] {old_t} -> {best_t} ({best_t/30:.3f} s) in {dt:.1f}s ***', flush=True)
            # Immediately try jump-fall endgame from new 100m WR!
            jf_out = f'work/evo2/jf_{round_id:03d}.txt'
            jf_cmd = [
                './work/chunk_beam', f'from={args.best}', f'at={max(10, best_t - 65)}',
                'W=3200', 'K=36', 'CH=3', 'vw=4.5', 'pp=0.55', 'ppPair=0.50', 'vcw=8.0',
                f'tmax={best_jf}', 'tb=20', f'seed={sd+7}', f'lib={lib_arg}', f'out={jf_out}'
            ]
            subprocess.run(jf_cmd, capture_output=True, text=True, env=dict(os.environ, QWOP_FINISH='any'))
            t_jf = check_run(jf_out, True) if os.path.exists(jf_out) else None
            if t_jf and t_jf < best_jf:
                old_jf = best_jf
                best_jf = t_jf
                shutil.copyfile(jf_out, args.best_jf)
                shutil.copyfile(jf_out, os.path.join(args.lib, f'recjf_{t_jf}.txt'))
                print(f'*** NEW JUMP-FALL WR! {old_jf} -> {best_jf} ({best_jf/30:.3f} s) ***', flush=True)
        else:
            tag = f'fin={t_new}' if t_new else 'dnf'
            if t_new and t_new == best_t:
                shutil.copyfile(out_path, os.path.join(args.lib, f'tie100_{t_new}_{round_id}.txt'))
            print(f'    r{round_id:03d} [{rname:16s} {at_label:22s}] {tag:7s} ({dt:4.1f}s) | {last_line[:85]}', flush=True)

    print(f'[evolve2] Done! Best 100m={best_t} ({best_t/30:.3f}s) | Best jump-fall={best_jf} ({best_jf/30:.3f}s)', flush=True)


if __name__ == '__main__':
    main()
