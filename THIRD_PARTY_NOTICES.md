# Third-party notices

| What | Where | Terms |
|---|---|---|
| Box2D, © 2006-2007 Erin Catto | `sim/` re-implements its algorithms. It is an **altered version**, not the original | zlib, [licenses/BOX2D.txt](licenses/BOX2D.txt) |
| mulberry32 random generator, by Tommy Ettinger | one line in `players/` and `tools/templates/` | public domain |

Everything else is under the [MIT licence](LICENSE).

## QWOP is not included

QWOP is © Foddy.net, all rights reserved. This project is unofficial and not affiliated with it. So this repo has:

- **No game code, artwork, sound or fonts.** The browser scripts load the game from foddy.net in your own browser.
- **No footage or screenshots of the game.** `players/*.recorder.js` lets you record your own. The video in `media/` is
  our own drawing of the simulated poses.
- **Measured values.** `sim/sim.cpp` holds body sizes, joint limits, motor speeds and the starting pose, as observed in
  the running game. They are there so the simulator behaves the same.

Tools you install yourself (g++, Python, Pillow, ffmpeg) keep their own licences and are not redistributed here.
