# Open ideas

Put a name and branch in the last column when starting one, so two people do not do the same thing.

| Idea | Category | Why it might help | Taken by |
|---|---|---|---|
| Finish, or get back up, after a fall | any | The timer is stopped but the physics runs. The only known way below 16.5 s | |
| Keep evolving the short-pause run | short-pause | It was still improving when the search stopped | |
| Try sliding with small pauses | short-pause | Sliding is much faster than running; nobody has checked how little torque it needs | |
| Combine the faster pre-wound starts with the 19.233 s cruise | help-glitch | Starts were 2 steps ahead at 16 m | |
| Optimise torque values continuously (for example CMA-ES over a fixed key sequence) | help-glitch | The beam picks pause lengths at random | |
| Flights with little rotation between ground contacts | help-glitch | Limbs that exceed the speed cap lose momentum | |
| Sideways pushes from the seams between track tiles | any | Corrections there are not limited by friction | |
| Faster mouse-only and backwards runs | mouse-only, backwards-100m | Each had only minutes of search | |
| One button, no pausing | new | A quick search with only Q crept 2.4 m in 50 s; W, O and P got nowhere | |
| Is there any floor to the score, or anything to hit, in the void left of x = -80? | backwards-100m | He drifts down there without ending the run | |
| Sprint boards on speedrun.com (10 m, -3 m) | 10m-no-pause, minus-3m-no-pause | Under an hour of search so far | |
| Reinforcement learning or trajectory optimisation from scratch | no-pause | 38.400 s may only be the best of one running style | |
| Simulator for CPUs without AVX-512, or for GPUs | any | The fast stepper needs AVX-512 today | |
| Break the 16.67 s (`b2_maxTranslation = 2.0`) speed-of-light barrier toward 10 s | help-glitch / any% | Audit complete (10 s proven impossible; 3 new glitches found — see `docs/findings.md`) | Antigravity (done) |
| 2D Vertical-Clamp Propulsion + Hurdle-Sandwich FTL search (sub-18 s / sub-17 s) | help-glitch | Whip head vertically (`headV ≈ (-2, ±50)`) to break 5.34 m/s toward 5.66 m/s, and sandwich `hurdleTop` after 50 m for `> 6.0 m/s` equalized-mass FTL | Antigravity (`approach/sub10-physics`) |
| 98.9 m jump-fall early finish (`jumped` + head/arm touch) | any | Saves ~1.1 m (~0.20 s) by triggering `NATIONAL HERO` at 98.9 m instead of 100.0 m | done: `QWOP_FINISH=any`, `runs/jump-fall` |
