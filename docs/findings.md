# Findings

What was tried, what it gave, and what to skip. Newest last. Please add failures too.

## No pausing

- Beam search over an exact simulator reached 38.600 s. He covers about 3 m/s once moving; the first 10 m take about 7 s.
- A wider beam (600 to 2,400) did not raise cruising speed.
- Evolving the search settings from there gave 38.73 to 38.8 s, so no improvement.

## With the help-screen glitch

| Step | Best time |
|---|---|
| First full runs | 21.33 s |
| Evolution with larger pauses | 19.97 s |
| Valuing speed over position (`vw` 3 to 6) | 19.37 s |
| Longer runs of the same | 19.30 s |
| Restarting from leaders at random steps | 19.233 s |

- The runner ends up on his back, feet first, sliding between single-step torque releases, and pushes the hurdle along.
- Average speed settles near 87% of the engine's cap. Many settings tie there, so this style looks close to its limit.
- Winding up on the "click to begin" screen gave starts up to 2 steps faster over the first 16 m, but no faster full run
  came from them.
- With small pauses (under 4 minutes in total) he runs upright: 35.967 s. That search was still improving when it stopped.

## Dead ends

- Falling stops the clock and the physics carries on, but a finish after a fall is not counted.
- Restarting with R clears all stored torque. Space does nothing during a run.
- Opening and closing the help screen without a tick between adds nothing.

## Traps

- **Contact limit.** The simulator once kept only 24 contacts. Dragging the hurdle exceeds that and the run diverged from
  the game. The limit is now 44.
- **Finish rule.** An early version accepted either foot, and a 19.30 s run then missed the finish in the real game.
- **sin and cos** must be correctly rounded. A single last-bit error eventually changes the run.
- **Recording.** Videos froze on the first screen because the game stops drawing while its tab is hidden. Timer and result
  still looked right, so look at the frames, not just the numbers.
