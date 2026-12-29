# <approach name>

**Idea:** one or two sentences.

**Status:** exploring / working / abandoned. Best time so far, by category:

**Run it:** the exact commands, from the repo root. Scratch output goes in `work/`, which git ignores.

**Needs:** hardware, packages and their licences.

**What we learned:** also copy the short version to `docs/findings.md`.

## Using the simulator

C++: include `sim/seq.h` and link `build/sim.o`.

```cpp
initConst();                        // once
setPre(9);                          // ticks spent on the "click to begin" screen
World w; initWorld(w);
pauseT(w, 300);                     // help screen open for 300 ticks
w.step(7);                          // one step holding W+O (docs/run-format.md)
// w.b[TORSO].c.x is the position (10 = 1 m); w.fallen and w.landed say how it ended
```

`World` is plain data: copy it to save a state, copy it back to load one.
Other languages: write a run file and call `build/check run.txt 1`, or wrap the functions above.
