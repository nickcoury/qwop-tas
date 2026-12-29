#!/usr/bin/env python3
"""Autonomous evolutionary + sliding-window chunk-beam optimizer for QWOP TAS (AVX2/OpenMP).
Continuously improves the fastest run in work/best.txt, feeds every improvement back into
work/lib_runs/ for k-NN fragment reuse, and verifies every new record with build/check."""
import argparse, glob, os, random, shutil, subprocess, sys, time


def check_run(path):
    r = subprocess.run(['build/check', path, '1000000'], capture_output=True, text=True)
    if r.returncode != 0 or 'LANDED' not in r.stdout:
        return None
    try:
        return int(r.stdout.strip().splitlines()[-1].split()[0])
    except Exception:
        return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--minutes', type=float, default=15.0)
    ap.add_argument('--seed', type=int, default=1000)
    ap.add_argument('--best', default='work/best.txt')
    ap.add_argument('--lib', default='work/lib_runs')
    args = ap.parse_args()

    rng = random.Random(args.seed)
    os.makedirs(args.lib, exist_ok=True)
    os.makedirs('work/evo', exist_ok=True)

    # Seed best.txt from fastest existing verified run
    best_t = 10**9
    for cand in [args.best] + sorted(glob.glob('work/sub19_*.txt') + glob.glob('runs/help-glitch/*.txt')):
        if os.path.exists(cand):
            t = check_run(cand)
            if t and t < best_t:
                best_t = t
                if os.path.abspath(cand) != os.path.abspath(args.best):
                    shutil.copyfile(cand, args.best)
                shutil.copyfile(cand, os.path.join(args.lib, f'rec_{t}.txt'))

    print(f'[evolve] Starting best: {best_t} steps ({best_t/30:.3f} s) | budget={args.minutes:.1f} min', flush=True)
    t_end = time.time() + args.minutes * 60.0
    round_id = 0

    # Diverse search recipes targeting different physical regimes
    recipes = [
        # (name, CH, W, K, vw, pp, ppPair, vcw, airw, flatw, ftlw)
        ('2d_clamp_fast',   4, 2200, 32, 6.0, 0.55, 0.55, 7.0,  0.5, 0.0, 0.0),
        ('2d_clamp_deep',   5, 2400, 34, 5.8, 0.55, 0.55, 6.0,  0.5, 0.0, 0.0),
        ('flat_back_vert',  4, 2200, 32, 6.5, 0.60, 0.60, 10.0, 0.8, 1.5, 0.0),
        ('hurdle_kick',     4, 2400, 32, 6.5, 0.60, 0.55, 10.0, 0.6, 0.0, 2.5),
        ('fine_ch3',        3, 2200, 32, 5.5, 0.55, 0.50, 6.0,  0.4, 0.0, 0.0),
        ('wide_explore',    5, 3000, 28, 6.2, 0.60, 0.50, 8.0,  0.6, 0.5, 0.5),
        ('high_speed_vw8',  4, 2200, 32, 8.0, 0.60, 0.60, 12.0, 1.0, 0.0, 0.0),
    ]

    # Cutpoints cycle: early prefix, mid-first-half, pre-hurdle, post-hurdle, endgame, and full scratch
    while time.time() < t_end:
        round_id += 1
        rem = t_end - time.time()
        if rem < 15:
            break

        rname, ch, W, K, vw, pp, ppPair, vcw, airw, flatw, ftlw = rng.choice(recipes)
        mode_roll = rng.random()

        cmd = ['./work/chunk_beam']
        out_path = f'work/evo/r{round_id:03d}_{rname}.txt'
        lib_arg = f'{args.lib},approaches/beam-search/seeds/glitch'

        if mode_roll < 0.14:
            # Fresh start with fast pre-wound launch (pre=0, 15, or high pre!)
            pre = rng.choice([0, 15, 200, 120000, 350000, 488848, 700000])
            at_label = f'scratch(pre={pre})'
            cmd += [f'pre={pre}']
            tb = min(75, rem - 5)
        elif mode_roll < 0.24:
            # Branch from pre-wound start_2_12 @ t=20..45 (hunting clean transition!)
            at = rng.choice([20, 25, 30, 35, 40])
            at_label = f'start_2_12@{at}'
            cmd += [f'from=approaches/beam-search/seeds/glitch/start_2_12.txt', f'at={at}']
            tb = min(70, rem - 5)
        else:
            # Branch from current best.txt across early/mid/hurdle/endgame cutpoints!
            if rname == 'hurdle_kick':
                at = rng.choice([240, 260, 275, 290, 310, 330])
            elif mode_roll < 0.50:
                # Focus heavily on 0..220 (where 19.033s still has old 19.233s prefix!)
                at = rng.choice([25, 45, 65, 85, 110, 135, 160, 190])
            elif mode_roll < 0.78:
                at = rng.choice([210, 250, 290, 330, 370, 410, 450])
            else:
                # Endgame finish-kick polish
                at = max(10, best_t - rng.choice([30, 45, 60, 80, 110]))
                ch = 3
                W = 2800
            at_label = f'best@{at}'
            cmd += [f'from={args.best}', f'at={at}']
            tb = min(65, rem - 5)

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

        t_new = check_run(out_path) if os.path.exists(out_path) else None
        if t_new and t_new < best_t:
            old_t = best_t
            best_t = t_new
            shutil.copyfile(out_path, args.best)
            shutil.copyfile(out_path, os.path.join(args.lib, f'rec_{t_new}.txt'))
            print(f'*** NEW WR! r{round_id:03d} [{rname} {at_label}] {old_t} -> {best_t} ({best_t/30:.3f} s) in {dt:.1f}s ***', flush=True)
        else:
            tag = f'fin={t_new}' if t_new else 'dnf'
            # Also add high-speed partial runs (>985m or equal best_t) to lib for diversity!
            if t_new and t_new == best_t:
                shutil.copyfile(out_path, os.path.join(args.lib, f'tie_{t_new}_{round_id}.txt'))
            print(f'    r{round_id:03d} [{rname:14s} {at_label:16s}] {tag:8s} ({dt:4.1f}s) | {last_line[:95]}', flush=True)

    print(f'[evolve] Finished! Best: {best_t} steps ({best_t/30:.3f} s) saved at {args.best}', flush=True)


if __name__ == '__main__':
    main()
