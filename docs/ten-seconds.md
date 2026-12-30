# Can it be done in 10 seconds?

Not with anything known so far. Two independent efforts reached that conclusion: the experiments below, and the code audit
in [findings.md](findings.md). The runner has to cover about 988 units (98.8 m). In 10 s there are 300 steps, so he would
need 3.3 units per step. The engine allows 2.

| | Units per step | Time |
|---|---|---|
| Needed for 10 s | 3.29 | 10.0 s |
| Engine cap, reached at once and held | 2.00 | 16.5 s |
| Best single step in 13 million attempts | 1.83 | 18.0 s if held throughout |
| Average cruise of the 19.233 s / 18.567 s runs | 1.75 / 1.805 | Multi-cycle neck-cocking ceiling ~1.805 (5.42 m/s) |

The 98.9 m jump-fall finish saves about 11 units, which moves the 2.00 row to about 16.3 s.

So a 10 s run needs a new glitch: either one that moves him without velocity, or one that separates the timer from the
physics. Both were looked for on 2026-12-29.

## Moving without velocity

Box2D pushes overlapping bodies apart directly, and that is not capped. `build/speed_limit` searches for it, starting from
hundreds of states in real runs (the hurdle and track seams included) with torques up to 10^9.

- Most travel from it in one step: 0.48 units, once. Over 8 steps: 0.68 in total. Over 60 steps: 0.91.
- In the 19.233 s run it adds up to roughly zero.
- Allowing torque signs that the help screen cannot produce did not help.
- Tile-seam NO-CCD diving (`NRM[1] = (+1, 0)`) with fixed orientation is bounded by `<= sqrt(2) = 1.414` units/step; rotating `RCALF` (`2.50 x 0.75`) `-90° -> +90°` breaks that bound to `2.14` units/step (1-step) and `2.03` units/step (2-step sustained open-track COM FTL), but pitch recovery drops 3–4 step averages to `1.76 -> 1.51` units/step.
- Flipping `hurdleTop` upside-down (`HBASE` in sky, zero track drag) yields `2.06` units/step over 25 zero-input steps from `Vx = 49.5`, but `0 / 1,300,000` trials survived a propulsion whip with the `9.86 kg` hurdle captured across `50 -> 98.9 m`.

## Separating the timer from the physics

Tested in the real game:

| Tried | Result |
|---|---|
| Frame times from 2 ms to 5 s | The timer and the physics always advance together. Frames over 0.25 s are cut to 0.25 s |
| Restarting with R at any moment, including right after landing | Everything is rebuilt; only the high score survives |
| The moment between landing and the end of the game | There is none: both happen in the same step |
| Finishing after a fall, while the timer is stopped | Not counted |
| Phone tilt | The game reads it and does nothing with it under normal play[^tilt-egg] |
| Touch controls | Same as the four keys |
| 5,060 random actions (clicks, touches, keys, tilt, frame drops) in five kinds of state | Timer and physics only separate after a fall |

## What would change this answer

- Any way to clear the "fallen" flag, or to finish while it is set: the physics keeps running with the timer stopped.
- Any way to put the left foot on the track past 100 m without moving the runner there.
- A position correction that repeats every step. It would have to add about 1.3 units each time.

[^tilt-egg]: Easter egg: if `score < -2.5` (torso behind `-25`, in front of the static block at `x ≈ -40`) and the phone orientation is flipped (`dot < -0.8`), `Main.update()` permanently inverts gravity to `(0, -10)` until `R` is pressed. While downward-pushing whips can skim horizontally and wake sleeping `hurdleTop`/`hurdleBase` into buoyant `floorC = 0` FTL (`2.035 u/step` zero-whip, `129 / 300,000` multi-whip survivors), accelerating the combined `112.94 kg` caps multi-whip cruise at `1.799 u/step`, unable to repay the `~50`-step (`1.67 s`) `x = -25.5` detour.
