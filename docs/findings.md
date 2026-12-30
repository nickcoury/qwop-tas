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
| Adjacent-tick Double-Pause 2D Vertical-Clamp Glide (`sub10-physics`, verified in the real game) | 18.933 s |
| `pre=250,000` Super-Start + Double-Pause 2D-Clamp Glide (`100 m` / `98.9 m jump-fall`) | 18.833 s / 18.633 s |
| Seated-Upright Vertical-Neck evolution + continuous pause polish (`100 m` / `98.9 m jump-fall`, verified in the real game) | **18.767 s / 18.567 s** |

- Both independent searches converged on the same physics: the runner ends up on his back, feet first (`torsoAngle ≈ -2.5`), sliding on `0.2`-friction thigh/calf geometry (vs `1.5`-friction feet) between single-step torque releases, and pushes the hurdle along.
- **Breakthrough beyond `5.34 m/s` (Adjacent-Tick Double-Pause 2D Vertical-Clamp Glide):** Pairing a heavy whip pause on tick `t` (slamming `headV ≈ (-29, -41)` mostly vertically instead of horizontally!) with an **immediate counter-settle pause on tick `t+1`** (snapping `head.tq` back near `0` and lifting `torso` slightly airborne) creates a 12–15 tick zero-friction airborne glide at **`5.38–5.45 m/s`** on pure open track. Combined with a `pre = 250,000` pre-wound start (`comX = 199.0` at tick 120, `comVx = 45.03`), this reached **`18.833 s` (`565` steps, strict `100 m`, `30.0 h` paused)** and **`18.633 s` (`559` steps, `98.9 m jump-fall`, `28.8 h` paused)** — `0.400–0.600 s` faster than `19.233 s` with ~35% fewer paused ticks.
- **Seated-Upright Vertical-Neck sweet spot (`5.59 m/s` 1-tick peak) & 4-Tick Unilateral Neck-Cocking Law (`~1.805 u/step = 5.42 m/s` multi-cycle ceiling):** Systematic angle sweeps of the ground-contact neck-limit pose (`ha - ta ≈ +2.90`) showed rotating more upright (`ta = -2.22 -> -1.62`) raises single-whip `comVx` to `46.56` (`5.588 m/s`). However, full-cycle analysis (`Cock -> Whip -> Counter-Settle -> Airborne Glide`) proved the cruise engine requires cocking `HEAD` `+1.0 rad` clockwise past `q.lo` (`q.st = 1` unilateral release) before firing the free counter-clockwise whip. At steeper `ta0 >= -1.95`, the clockwise cocking impulse brakes `torso` horizontally `-X` (`cockVx` drops below `41.0 -> 38.5`), eating 100% of the vertical-whip gain and yielding **`0` sustainable cycles**. The true multi-cycle global peak is **`1.803–1.805 u/step` (`5.41–5.42 m/s`) at `ta0 ∈ [-2.21, -2.11]`**, matching our verified `18.767 s` / `18.567 s` runs.
- **Hurdle-Kick 2-tick boost (`5.62 m/s` settled):** In controlled 2-tick probes off a reachable state right after vaulting `hurdleTop` (`htop-t = -1.4`), kicking backward off `hurdleTop` raised 6-tick settled `comVx` to **`46.81` (`5.618 m/s`)**.
- Average speed settles near 87% of the engine's cap (`5.2–5.3 m/s`). Single-head-clamp reactionless propulsion has a mass-weighted ceiling near `5.34 m/s` (`(97.38 - 5.70) / 103.08 * 6.0 m/s`), because the `5.70 kg` head hits `-6 m/s` while the remaining `97.38 kg` hit `+6 m/s`.
- High-altitude zero-ground flight (`noGround`) was tried in `headwhip-chrome` and peaked near `22.5 s`: vertical anti-gravity whips waste `0.7–1.0 m/s` of horizontal speed per climb, losing to low `0.2`-friction ground skimming.
- Aggressive positive mid-flight nods (`+11k..+30k`) slam the head into the `+6 m/s` clamp and destroy forward momentum; progressive gentle nods (`+800..+6800`) preserve cruise speed.
- Winding up on the "click to begin" screen gave starts up to 2 steps faster over the first 16 m, but no faster full run
  came from them.
- With small pauses (under 4 minutes in total) he runs upright: 35.967 s. That search was still improving when it stopped.

## Mouse only: no keys at all

The help-screen glitch needs no Q, W, O or P. Opening and closing the "?" screen releases enough head torque to carry him:
10 m in 3.133 s and the full 100 m in 29.767 s, with every step played as "no keys". The two inputs are clicking the "?"
button and clicking to close it. Search: `build/search keys=0 pp=.7 nmax=12000`.

## Running backwards, and over the wall

- A static box stands behind the start: x -4.6 m to -3.4 m, its top about 1.6 body lengths up. It looks like the end of the
  world, and without a big jump the score cannot go much below -3 m.
- With the glitch he can throw himself over it. The camera stops at the wall, and the track tiles stop with it: **the ground
  ends at x = -80 (-8 m)**. Past that he falls out of the world. Nothing down there ends the run: the timer keeps going and he
  still counts as up. Whipping his limbs against the speed cap even lets him steer while falling, so he can reach -100 m.
- An earlier version of the simulator let the track follow him for ever and found "100 m backwards in 26.533 s". The real
  game showed that was wrong.
- While his torso is higher than y = -5 the camera stops following sideways, and with it the track tiles.

## Starting with R

- R rebuilds the runner but not the collision tree, so contacts are listed in another order than on a fresh page, and
  collision proxies get new numbers. For contacts with the hurdle top that swaps which body comes first. Runs found for one
  start do not work from the other. Run files mark an R start with `pre = -1`.
- Only one R pressed after "click to begin" is modelled. The next R renumbers the proxies again.

## Chaos test of the real engine

Random keys, random help-screen openings and random torque of up to 1e15 on the head (added directly, as a diagnostic, far
beyond what waiting can build up) over 4,000 episodes and 460,000 physics steps. No NaN, no exception, no tunnelling through the
track, no lost body, no slip between timer and physics while he is up. Fastest centre-of-mass step: 1.85 units (an earlier
2.99 was a measuring error, see [exploit-chains.md](exploit-chains.md)).

## Dead ends

- **Squeezing the hurdle from states he can reach.** Starting from 5,322 states near the hurdle in real runs, with legal torques
  only, the best was 1.89 units in one step, 1.81 per step over 6 to 20 steps and 1.70 over 50. None beat the 2.0 cap, so
  the 2.05 above needs a pose no run has reached yet.
- Falling stops the clock and the physics carries on, but a finish after a fall is not counted.
- Restarting with R clears all stored torque. Space does nothing during a run.
- Opening and closing the help screen without a tick between adds nothing.
- **10-second barrier proof (full `QWOP.min.js` audit):** A 10.0 s (300-step) finish is mathematically unreachable in the unmodified game:
  - `AppFixedTimestep` passes a fixed `frame_time = 1/30` (`timescale = 1`, immutable from inputs) to `Main.update(t)`. Every `m_world.step(0.04, 5, 5)` requires `firstClick && !pause` and increments `scoreTime += 1/30` unless `gameEnded` is already true (which permanently prevents `endGame()` from showing `NATIONAL HERO`). No timer-desync or mid-run `scoreTime = 0` exploit exists.
  - Full `QWOP.min.js` event/overflow audit: all `addEventListener` hooks (keyboard, mouse, touch, wheel, visibility, deviceorientation/devicemotion) and `luxe.Debug` (backtick overlay, read-only) have no speed/timer exploit; `B2Vec2.normalize()` divides by `Infinity` -> `0` (or `NaN`) on extreme velocities so `b2_maxTranslation = 2.0` cannot be bypassed via float overflow; `B2World.m_continuousPhysics = false` (no TOI substeps).
  - Between 0 m and 50 m (`x = 2.5 -> 500`), only the 12 non-self-colliding runner bodies and 3 static floor tiles exist. Velocity integration clamps every body to `<= 2.0` units/step (`6.0 m/s`), `B2RevoluteJoint.solvePositionConstraints` strictly conserves system COM (`ΔX = 0`), and static floor contacts have `nr.x = 0` except at the 15 vertical tile seams (`x = 32k + 16`, `<= 24` units total). Thus 0 m to 50 m alone has a hard lower bound of `>= 237 steps` (`7.90 s`), or `>= 249 steps` (`8.30 s`) without seam clipping.
- **Deep JS / Box2D / state-machine edge-case audit (unmodified `QWOP.min.js`):** Independent audits of `Main`, Luxe/Snow, and Box2D internals confirmed no hidden glitch can bypass `b2_maxTranslation = 2.0`, dodge `fallen`, or warp `leftFoot` past 98.9 m / 100 m:
  - *State machine, camera & Easter egg:* `Main.update()` ties `scoreTime += 1/30` to `!pause && !gameEnded` and `m_world.step()` to `firstClick && !pause` with no synchronous event between them; `reset()` synchronously runs one `update(1/30)` on a rebuilt world (same cost); `fallen` is never cleared and `gameOver` is never set; no load/input races exist (`connect_input` runs synchronously before `doneLoading = true`). Camera-X freeze (`torso.y < -5`) cannot drop the floor (`setPositionAndAngle` calls `findNewContacts` immediately, and lowest body reach at `torso.y < -5` is ~3 units above the track); `Camera.bounds` only clamps past `torso.x > 1060.7` or behind the static `block` at `x ≈ -40`. Inverted-gravity Easter egg (`score < -2.5` + flipped phone orientation -> `g = (0, -10)` until `R`) launches the runner into the sky with zero further contacts (dead end).
  - *`B2DynamicTree` recycled-node ID parity invariant:* `allocateNode` reuses `m_freeList` nodes without reassigning `.id`, and `seg1` creates an internal node with `id = 2 < seg2.id (= 3)`. If `id = 2` ever became a limb leaf, `head`/`arm` contacts on `seg2` would swap `fixtureA`/`fixtureB` and dodge `fallen`; proven unreachable by an exact LIFO parity invariant keeping static leaves in `{0, 1, 3, 5}`, internal nodes even, and all 14 dynamic leaves odd `{7, 9, ..., 33}` across arbitrary `moveProxy` and `R`-resets.
  - *`B2Collision.clipSegmentToLine` static pointer-aliasing:* Assigns `n.id = m.id` by reference across static clip buffers (active on >90% of steps), but proven non-corrupting because `0 > l*h` forces output index `o === 1`, so slot 0 never aliases and copies `_key` before slot 1 mutates any shared `B2ContactID`.
  - *IEEE-754 overflow & warm-start stability:* In `B2Island.solve` / `B2Vec2.normalize`, `|tq| <= ~4.57e156` stays clamped (`|dc| <= 2.0 + 1 ULP`), `|tq| in [4.6e156, 1e308]` (`|v| >= 1.34e154`) overflows `x^2 + y^2` to `Infinity` and collapses velocity to `(0, 0)`, and `|v| = Infinity` yields `NaN` (`beginContact` finish checks evaluate `false`). Unclamped warm-start impulses `(fx, fy, fl, ni, ti)` saved before velocity clamping damp by ~8.4x/step in 5-iter PGS (spectral radius `~0.12 < 1`, no self-amplifying blowup; the 1-tick carryover is already exploited by Adjacent-Tick Double-Pause).
  - *`B2WorldManifold` finish-x exactness:* `Main.beginContact` takes `max` over both world-manifold points whereas `sim/sim.cpp` reads `p[0]` only (allowing up to +2.15 units on seam-straddling ticks like 38.600 s `t = 437, 1041`), but tile 31 spans `[976, 1008]` — `>= 6.49` units clear of `leftFoot` (half-diagonal `1.509`) near both `989` and `1000` — so `FACE_A` always wins with zero seam clip and `max |gameH - simX| = 0`.
- **Round 2 step-order physics & input ceiling probes (bounding the gap between `18.567 s` and the `~16.3 s` `2.0 u/step` cap):**
  - *Upside-down `hurdleTop` equalized-mass FTL (`hA = -2.94`, `HBASE` in sky => `floorC = 0`):* Flipping `hurdleTop` upside-down eliminates `hurdleBase` track drag and produces genuine uncheated zero-input FTL over 25 consecutive joint-connected steps (**`1.8911 u/step = 5.673 m/s`** from `Vx = 45.2`, **`2.0631 u/step = 6.189 m/s`** from `Vx = 49.5`, peak `2.0919`). A reachable `0-ULP` `558`-step (`18.600 s`) run also juggled `hurdleTop` to `958 m`. However, multi-cycle surfing across `50 -> 98.9 m` is self-limiting: **`0 / 1,300,000`** whip-survival trials kept `comVx >= 44.5` with `hurdleTop` captured because the `9.86 kg` `HTOP + HBASE` assembly is unpowered deadweight under gravity.
  - *Overspin wheel-drive / friction-launch & friction accounting:* Exact impulse accounting on `18.567 s` shows **`0.0` forward friction on all 557 steps** and **`-154 u/s`** total friction loss (`3.2x` gravity normal impulse). Forward ground friction requires backward contact slip (`ω·R > V`), which is kinematically impossible at cruise above `V ~ 25–30` (upper limbs hit the `|v| <= 50` clamp at `V <= 50·R_bot/(R_bot + y_top)`, and single-limb corner spin caps near `~20 u/s`). A global 12-body pose×torque sweep topped out at `44.95 u/s`, and a `2.5M`-eval `t = 0` launch search did not beat `pre = 250,000` (`58.1` vs `65.3` at `T = 20`).
  - *Tile-seam `NRM[1] = (+1, 0)` FTL theorem:* Because `solvePositionConstraints` runs *after* `c.x += dt·v.x` and clamps `x_left <= x_seam + 0.005`, any 2-step NO-CCD dive (`dy`) + seam `+X` ejection (`dx < dy`) obeys `(Δx_{t-1} + Δx_t)/2 <= (sqrt(4 - dy^2) + dy)/2 <= sqrt(2) = 1.414 u/step < 1.81`.
  - *Unmodeled `QWOP.min.js` inputs (Paused Hip-Limit Latch & dead 3/4-key combos):* `setLimits` (`@215338`) executes inside `Main.update()` even while paused (`@32137`), so tapping and releasing `O` or `P` during a help pause lets the next unpaused `o = 0` step run with either hip-limit set (`(none/Q/W) x {O-lim, P-lim}`, unmodeled in `sim/sim.cpp`) — real but negligible (`0.015 u` mean gain when helpful, max `0.29 u` over 8 steps across 549 `o = 0` steps). All 3- and 4-key combos are dead (`Q`-over-`W` and `O`-over-`P` `else-if` chains collapse them to the 9 actions; elbow motors are disabled).
- **Round 3 backward-chained exploit-graph & cross-layer gap-filling (32 structured "IF-ONLY" chains across `Main`/Luxe/Snow/Box2D):**
  - *Buoyant inverted-gravity (`g = (0, -10)`) + sleeping `hurdleTop` FTL bridge (`O-08 + C-06`):* Because `hurdleTop`/`hurdleBase` spawn asleep (`isAwake = false` `@40565`), `B2World.solve` (`@137196`) skips gravity on them even after `g = (0, -10)` is triggered at `score < -2.5`. Once woken at `x = 500`, buoyant `g = -10` floats `HTOP + HBASE` upward into the runner (`floorC = 0` forever), sustaining **`2.0346 u/step` (`6.104 m/s`)** over 40 zero-whip steps and solving multi-whip capture (**`129 / 300,000`** 3-cycle survivors vs **`0 / 1,540,000`** under `g = +10`). However, accelerating the combined `112.94 kg` (`103.08 + 9.86`) through each whip caps multi-whip `eqAvg` at **`1.7988 u/step` (`5.396 m/s`)**, below the `> 2.18 u/step` needed over `500 -> 989` to repay the `~50`-step (`1.67 s`) `x = -25.5` detour.
  - *Stale-`m_limitState` `+98.89°` 1-step overrun & `±2kπ` winding sheets (`C-16 + C-03`):* `B2RevoluteJoint.initVelocityConstraints` (`@216387`) latches `m_limitState = 0` at start-of-step (`lo < ja < hi`) and never re-evaluates it in `solvePositionConstraints` (`@220488`), while linear-anchor angular impulse (`@220250`) is unclamped — twisting `neck` **`+98.89°` on step 1 alone** and **`-347.3°` (`-0.965·2π`)** legally on flat track. Testing `k ∈ [-3, +3]` sheets showed `k <= -1` removes the cocking requirement, but `40°/step` position unwind spins `head.a` `-37.4°/step` below `-0.20` (blocking `-` whip torque) and pitches `torso.a` `+2.6°/step` (`35`-step `eqAvg = 1.647–1.676 u/step` vs `1.686` at `k = 0`).
  - *1-tick camera-unfreeze lag -> under-track clip & seam teleport (`O-14 + C-01/C-02`):* `floorSprites` shift *before* `step()` (`@29328`) while `world_camera.x` unfreezes *after* `step()` (`@32271`), and bottom-of-track `leftFoot` contact (`y = 12.31`, `normals[2] = (0, +1)`) legally triggers `NATIONAL HERO`. However, 5-iter unclamped `B2RevoluteJoint.solvePositionConstraints` holds `anchorErr <= 0.26 u` even under `±1e12` tearing (`lfY <= 7.673`, `3.07 u` above track midline `10.743`), bounding unfreeze seam `dComX <= 1.9990 u/step`.
  - *Zero-cost `R^3`/`R^5` `12/12` `fixtureA/B` flip & same-tick LIFO `989 m` finish (`C-10 + O-04 + C-11`):* Pressing `R` `3` (`hurdleTop.id = 33`) or `5` (`id = 31`) times *before* `firstClick` costs `0.000 s` (`onmousedown` `@38367` resets `scoreTime = 0`) and flips all `12/12` runner limbs to `id < hurdleTop.id` (`0-ULP` identical `1.964 u/step` on `HTOP`, confirming `HTOP`'s `7.3 u` face dominates). `18.567 s` already wins via same-tick LIFO contact ordering (`leftFoot h = 989.026` fires before `rightForearm h = 978.115` on `t = 557`).
  - *Confirmed real non-exploitable engine/Box2D bugs (`C-14`, `O-01`, `O-07`, `O-09`, `O-13`):* `B2ContactManager.addPair` (`@121850`) increments `++m_world.m_contactCount` while `destroy` (`@122640`) decrements `--this.m_contactCount`, leaking `m_world.m_contactCount` & `B2Island.m_contacts` forever across `R`-resets (`2^32` `RangeError` needs `~2.1e8` resets); `burst` `Actuate` `.onComplete` fires across `R`/pause (`NaN`-safe); `devicemotion(0,0,0)` poisons `accelerometer` to `NaN` (`NaN < -0.8 == false`); `floorSprites.setPosition(NaN)` does not throw in `B2DynamicTree`; `helpButton`/`QButton` and `muteButton`/`PButton` hitboxes overlap.

## Unexploited mechanics found during the 10 s audit

- **2D Vertical-Clamp Propulsion (breaks the `5.34 m/s` single-clamp ceiling):** Because `B2Island.solve` clamps Euclidean speed `sqrt(vx^2 + vy^2) <= 50`, whipping the head nearly vertically (`headV ≈ (-2, ±50)`) instead of horizontally (`(-50, 0)`) sacrifices almost no horizontal head momentum while pushing the remaining 97.38 kg toward `+50`, raising the cruise ceiling from `5.34 m/s` toward `~5.66 m/s`. Tick 324 of `19.233.txt` (`comVx = 45.11 = 5.41 m/s`, `headV = (-30, -40)`) already hit a partial version of this.
- **Hurdle-Sandwich Equalized-Mass FTL (`> 6.0 m/s` on 50 m–100 m):** `B2ContactSolver.solvePositionConstraints` uses `m * invMass = 1.0` for both dynamic bodies (`b2_contactBaumgarte = 1.0`), moving heavy and light bodies by equal distance regardless of mass. Anatomically, the runner's heavy 5 bodies (`TORSO` 18.67 + `RFOOT` 11.75 + `LFOOT` 10.94 + `RTHIGH` 10.60 + `LTHIGH` 10.10 = 62.06 kg) are already ahead in a feet-first back-slide while the light 5 bodies (`HEAD` 5.70 + both arms/forearms = 26.04 kg, which do *not* trigger `fallen` on `hurdleTop`) are behind. Sandwiching `hurdleTop` (7.85 kg) between heavy-ahead and light-behind achieved `2.050 units/step` (`6.15 m/s`) averaged over 12 consecutive steps in `sim/sim.cpp` (peaking at `2.124 units/step = 6.37 m/s`, with `hurdleTop` peaking at `3.71 units/step = 11.1 m/s`).
- **98.9 m jump-fall early finish (`Main.beginContact`):** Touching `leftFoot` to `"track"` past `x > 989.0` (`sandPitAt - 220`) sets `jumped = true`; subsequently touching `head`, an arm, or a forearm to `"track"` sets `jumpLanded = true` and triggers `NATIONAL HERO` (`jumpEnding`) ~1.1 m (~0.20 s) before 100.0 m (not yet modeled in `sim/sim.cpp`, which currently requires `> 1000.0`).

- **Rolling-horizon evolution** (`approaches/rolling-horizon`) loses speed when it cruises: 1.70 units per step against 1.75,
  because a short plan gives up posture for distance. Used on the last 40 to 80 steps of the 19.233 s run, six searches
  all returned the same 577 steps.
- **More of the same** (45 more minutes of beam search on two cores): one more run at 577 steps, nothing faster.
- **Ten seconds** is out of reach of the known mechanics: [ten-seconds.md](ten-seconds.md).

## Traps

- **Pauses before the first step.** Runs may hold keys on step 1 and pause before it. The players once let a tick pass after
  "click to begin", so such runs fell within a second although the simulator was right. Fixed: keys go down first, then the
  click and the help click happen with no tick between.
- **Contact limit.** The simulator once kept only 24 contacts. Dragging the hurdle exceeds that and the run diverged from
  the game. The limit is now 44.
- **Finish rule.** An early version accepted either foot, and a 19.30 s run then missed the finish in the real game.
- **sin and cos** must be correctly rounded. A single last-bit error eventually changes the run.
- **Recording.** Videos froze on the first screen because the game stops drawing while its tab is hidden. Timer and result
  still looked right, so look at the frames, not just the numbers.
- **Reset key (`R`) dynamic tree order.** Pressing `R` runs `Main.prototype.reset()`, which destroys and recreates the 14 dynamic bodies and 12 joints inside the *existing* `B2World` while keeping static floor tiles in `B2DynamicTree`. That changes Box2D contact iteration order relative to a fresh page load (`pre=0`), causing hurdle-dragging runs to diverge around 57–58 m if replayed after pressing `R` instead of from a fresh load.
- **High-altitude camera freeze (`torso.y < -5`) & tile back-shifts.** In `QWOP.min.js`, `Main.update()` uses `torso.y < -5 ? set_y(...) : set_x(...)`, so `world_camera.x` (and `floorSprites` tile shifting) freezes whenever `torso.y < -5`, and tiles also shift *back* when `torso.x` crosses backward over `14 + 32k`. `sim/sim.cpp` only shifts forward and never freezes; all archived runs have 0 frozen/back-shift ticks (`pre=250,000` runs stay above `torso.y >= -1.73`, while `19.233 s` reaches `-4.632`), so searches should guard `torso.y > -4.95` to stay in sync.
- **Standalone Node v24 `Math.sin`/`cos` drift.** Node v24 (`V8 13.6`) still uses legacy FDLIBM trig (1-ULP errors on step 1 that cause long runs to fall mid-run), whereas Chrome 157 uses correctly-rounded trig matching `sim/sim.cpp` to 0 ULPs across all 53 bits. Always verify runs in real Chrome 157 (or with CR trig), never raw Node `Math.sin`/`cos`.
- **Start-of-step `collide()` (`maxT - 2`) finish alignment.** Inside `World::solve()`, `collide()` and `Main.beginContact` run *before* `c += dt·v`. Winning on step `T` therefore requires `leftFoot` to be clear of the track on step `T - 2` and cross `1000.0` (or `989.0`) at the end of step `T - 1` (not `T`). Polishers targeting `T - 1` optimize the wrong tick; re-targeting `t = 561` (`maxT - 2`) nudged `18.767 s` to `LFOOT_maxX = 999.85, maxY = 9.08` at `t = 561` (`0.15 u` short of `562` steps), while extending lunge reach `+2.0 u` costs `~1.8–2.2 u` of `comX`.
