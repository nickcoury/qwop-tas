# Rolling horizon

**Idea:** evolve one plan of H steps (keys plus exact pause lengths), play its first C steps, shift it, repeat.

**Status:** not useful for cruising, where it slows down from 1.75 to 1.70 units per step. It confirmed that the ending of
the 19.233 s run cannot be improved by changing its last 40 to 80 steps with this method.

**Needs:** AVX-512.

```sh
make build/rolling
build/rolling from=runs/help-glitch/19.233.txt at=520 H=65 C=100 sec=85 out=work/end.txt   # polish an ending
build/rolling from=runs/help-glitch/19.233.txt at=100 stop=220 H=45 vw=.3 sec=10           # cruise
```

`H`, `C`: plan length and steps committed. `sec`: seconds per commit. `P`: plans kept. `vw`: value of speed.
`nmax`, `lam`, `pp`: longest pause, cost per tick, chance of a pause.
