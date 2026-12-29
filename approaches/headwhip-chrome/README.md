# Head-Whip Chrome Beam Search (`headwhip-chrome`)

**Idea:** Parallel Web-Worker beam search inside real headless Chrome (so V8 trig matches the browser bit-for-bit without needing AVX-512), optimizing a projected-distance objective (`comX + 2.2 * comVx`) over all 9 key actions and staged `?`-pause neck torque impulses (`-100k..-150k` whips + progressive `+800..+6800` nods) to sustain a feet-first `0.2`-friction back-slide/luge-skate.

**Status:** working (now superseded as an engine by the shared `sim/` C++ bit-exact simulator in this repo, which is ~50× faster per core). Best times produced independently:
- `help-glitch`: **19.700 s** (591 steps, fresh-world `pre=0`, verified in `build/check`) — plus a **19.967 s** (599 steps) `R`-reset sibling verified end-to-end in real Chrome 157 (`NATIONAL HERO`, `100 metres in 2 seconds`).
- `no-pause`: **39.333 s** (1180 steps, verified in both `build/check` and real Chrome 157).

**Run it:** requires a local unmodified copy of the game in `work/game/` (not included in this repo; see `THIRD_PARTY_NOTICES.md`) or `QWOP_JS_PATH=/path/to/QWOP.min.js`.

```sh
# Help-glitch sub-20 search (Chrome Web Workers)
QWOP_JS_PATH=work/game/QWOP.min.js node approaches/headwhip-chrome/sub20_breakthrough.js

# Branch & finish polisher
QWOP_JS_PATH=work/game/QWOP.min.js node approaches/headwhip-chrome/sub20_vault_branch.js

# Pure no-pause beam MPC search
QWOP_JS_PATH=work/game/QWOP.min.js node approaches/headwhip-chrome/chrome_beam_v2.js

# Hardware-Vulkan CDP real-Chrome verifier (replays all paused ticks)
node approaches/headwhip-chrome/replay_superman_chrome.js <run.json> <out_dir> [video]
```

**Needs:** Node.js 18+, Google Chrome (desktop), optional Vulkan GPU + ffmpeg for recording. No third-party npm packages required (uses Node stdlib + raw CDP WebSockets).

**What we learned:**
- Independent confirmation of the `?` help-screen torque storage + Box2D `b2_maxTranslation = 2.0` per-body velocity-clamp propulsion mechanism and the feet-first `0.2`-friction thigh/calf slide (`torsoAngle ≈ -2.5`), pushing the 50m hurdle ahead to 100m.
- Single-head-clamp reactionless propulsion has a theoretical center-of-mass ceiling of `44.53` physics units/s (`5.344 m/s`), because clamping the `5.70 kg` head at `-50` while the remaining `97.38 kg` move at `+50` yields `((97.38 - 5.70) / 103.08) * 50 = 44.47`. Our runs peaked at `44.46` (`99.8%` of that single-clamp limit).
- **Reset-key (`R`) `B2DynamicTree` trap:** pressing `R` in QWOP runs `Main.prototype.reset()`, which destroys and recreates the 14 dynamic bodies and 12 joints inside the *existing* `B2World` (keeping static floor tiles in the dynamic tree). That alters Box2D's dynamic-tree node order relative to a fresh page load (`pre=0`), causing runs that drag the 50m hurdle to diverge around `57–58 m` if replayed with `R` instead of from a fresh page load.
- Hardware Vulkan acceleration (`--use-gl=angle --use-angle=vulkan --disable-gpu-vsync --disable-frame-rate-limit`) speeds up real-Chrome paused-tick replay by ~5.6× over SwiftShader (~7,900 paused ticks/s on integrated Radeon).
