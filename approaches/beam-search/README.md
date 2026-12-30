# Beam search

**Idea:** keep the best W states, try K short input chunks from each, simulate them eight at a time, and keep the best
again. Chunks are random, or copied from earlier runs that were in a similar pose. An outer loop restarts from the
leading runs and mutates the settings.

**Status:** working. It produced every time in `runs/`.

**Needs:** a CPU with AVX-512, about one core per worker. Python standard library only.

```sh
make search
python3 approaches/beam-search/evolve.py --out work/a --minutes 60 --workers 2                  # help-glitch
python3 approaches/beam-search/evolve.py --out work/b --minutes 60 --workers 2 --preset short   # short-pause
python3 approaches/beam-search/starts.py --out work/starts --minutes 20                         # fast starts
python3 approaches/beam-search/extend.py --out work/x --init 'work/a/*.txt' 'work/starts/*.txt' # finish and polish
```

The 19.233 s run came from about four hours of this on two cores. `seeds/glitch` and `seeds/running` hold runs from
along the way. Some stop short of a finish or end on the wrong foot; they are still useful as material.

`nopause.py` searches the full 100 m without pausing, from an R start.

## Options of `build/search`

Give them as `key=value`. Defaults are in `search.cpp`.

| Key | Meaning |
|---|---|
| `W`, `K`, `CH` | beam width, chunks tried per state, steps per chunk |
| `per`, `cp` | most states kept per pose bin, most children kept per state |
| `vw` | value of speed, in seconds of travel |
| `pp`, `nmax`, `lam` | chance of a pause per chunk, longest pause in ticks, cost per tick |
| `lib`, `pl`, `mut`, `q`, `cap` | folder of earlier runs, chance of copying from them, chance of changing the copy, share used, most fragments |
| `gw`, `tqs` | how much a fragment's own speed counts when choosing it, how much torque counts in pose similarity |
| `vb`, `vcap`, `hz` | weight, size and look-ahead of the learned value estimate |
| `yw`, `lean`, `a0`, `tw`, `tz`, `slack` | penalties: sinking, leaning away from `a0`, torque away from `tz` by more than `slack` |
| `bal`, `tfc` | bonus for being airborne, longest flight counted |
| `from`, `at` | continue this run from this step |
| `keys` | the only key codes allowed: `keys=0` is no keys, `keys=01` is Q alone |
| `pre`, `goal`, `tb`, `tmax`, `seed`, `out` | intro ticks (-1 = start with R), target position (1000 = finish, negative = backwards), time budget in seconds, step limit, random seed, output file |
