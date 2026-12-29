# Sub-10 Physics Audit & 2D Vertical-Clamp / Double-Pause Optimizer (`sub10-physics`)

**Idea:** First audit the unmodified `QWOP.min.js` binary exhaustively for sub-10 s exploits (proving 10.0 s is unreachable while discovering 2D Vertical-Clamp Propulsion, Hurdle-Sandwich Equalized-Mass FTL, and the 98.9 m jump-fall finish), then exploit those mechanics with a 12-thread OpenMP AVX2 chunk-beam search (`chunk_beam.cpp`) featuring adjacent-tick double-pause combos, 15% elite high-speed preservation, and continuous pause-duration polishing (`polish.cpp`) on the shared `sim/` engine (no AVX-512 required).

**Status:** actively improving. Best time so far:
- `help-glitch`: **updating live** (already broke `19.233 s` -> `19.033 s` in the first 90 s sprint; pushing sub-19 s / sub-18 s).

**Run it:** from the repo root (scratch output goes in `work/`):

```sh
make tools
g++ -O3 -mavx2 -mfma -ffp-contract=off -fopenmp -Isim approaches/sub10-physics/chunk_beam.cpp build/sim.o -o work/chunk_beam
g++ -O3 -mavx2 -mfma -ffp-contract=off -fopenmp -Isim approaches/sub10-physics/polish.cpp build/sim.o -o work/polish
python3 approaches/sub10-physics/evolve.py --minutes 60
./work/polish work/best.txt work/best_polished.txt 8
```

**Needs:** x86-64 Linux with AVX2 + FMA (no AVX-512 required), g++ with OpenMP, Python 3 stdlib only.

**What we learned:**
- Full `QWOP.min.js` audit proved 10.0 s is mathematically unreachable (strict 1:1 `AppFixedTimestep` clock lockstep; `0 m -> 50 m` lower bound `>= 7.90 s` from `b2_maxTranslation = 2.0`), and uncovered three new mechanics (logged in `docs/findings.md`):
  1. **Adjacent-Tick Double-Pause 2D Vertical-Clamp Propulsion:** Whipping the head into `(-29, -41)` on tick `t` and immediately counter-pausing to neutralize neck torque on tick `t+1` launches a 12–15 tick zero-friction airborne glide at `5.40–5.45 m/s` on pure open track (exceeding the `5.34 m/s` horizontal single-clamp ceiling).
  2. **Hurdle-Kick / Hurdle-Sandwich FTL:** Kicking off `hurdleTop` behind the torso boosted 6-tick settled speed to `5.62 m/s` (`comVx = 46.81`), and equalized-mass contact solving broke `6.00 m/s` (`6.15 m/s` over 12 steps, `6.37 m/s` peak) in controlled tests.
  3. **98.9 m jump-fall early finish (`Main.beginContact`):** `leftFoot` contact past `x > 989.0` sets `jumped = true`; subsequent head/arm contact triggers `NATIONAL HERO` ~0.20 s early.
