# Findings

What was tried, what it gave, and what to skip. Newest last. Please add failures too.

## No pausing

- Beam search over an exact simulator reached 38.600 s. He covers about 3 m/s once moving; the first 10 m take about 7 s.
- A wider beam (600 to 2,400) did not raise cruising speed.
- Evolving the search settings from there gave 38.73 to 38.8 s, so no improvement.
- An independent Chrome-worker beam MPC (`approaches/headwhip-chrome`) reached 39.333 s (1180 steps), verified in both `build/check` and real Chrome 157.

## With the help-screen glitch

| Step | Best time |
|---|---|
| First full runs | 21.33 s |
| Evolution with larger pauses | 19.97 s |
| Independent Chrome-worker luge-skate (`headwhip-chrome`, fresh-world / R-reset) | 19.700 s / 19.967 s |
| Valuing speed over position (`vw` 3 to 6) | 19.37 s |
| Longer runs of the same | 19.30 s |
| Restarting from leaders at random steps | 19.233 s |

- Both independent searches converged on the same physics: the runner ends up on his back, feet first (`torsoAngle ≈ -2.5`), sliding on `0.2`-friction thigh/calf geometry (vs `1.5`-friction feet) between single-step torque releases, and pushes the hurdle along.
- Average speed settles near 87% of the engine's cap (`5.2–5.3 m/s`). Single-head-clamp reactionless propulsion has a mass-weighted ceiling near `5.34 m/s` (`(97.38 - 5.70) / 103.08 * 6.0 m/s`), because the `5.70 kg` head hits `-6 m/s` while the remaining `97.38 kg` hit `+6 m/s`.
- High-altitude zero-ground flight (`noGround`) was tried in `headwhip-chrome` and peaked near `22.5 s`: vertical anti-gravity whips waste `0.7–1.0 m/s` of horizontal speed per climb, losing to low `0.2`-friction ground skimming.
- Aggressive positive mid-flight nods (`+11k..+30k`) slam the head into the `+6 m/s` clamp and destroy forward momentum; progressive gentle nods (`+800..+6800`) preserve cruise speed.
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
- **Reset key (`R`) dynamic tree order.** Pressing `R` runs `Main.prototype.reset()`, which destroys and recreates the 14 dynamic bodies and 12 joints inside the *existing* `B2World` while keeping static floor tiles in `B2DynamicTree`. That changes Box2D contact iteration order relative to a fresh page load (`pre=0`), causing hurdle-dragging runs to diverge around 57–58 m if replayed after pressing `R` instead of from a fresh load.
