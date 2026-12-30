# QWOP TAS

Tool-assisted speedruns of [QWOP](https://foddy.net/legacy/Athletics.html): input sequences found by search, played into
the unmodified game with ordinary key presses and clicks.

| Category | In-game time | Real time spent paused |
|---|---|---|
| [Jump-fall, wins at about 98 m](runs/jump-fall) | **18.567 s** | 30 hours |
| [Help-screen glitch](runs/help-glitch) | **18.767 s** | 30 hours (fast-forwarded in the replay) |
| [Short pauses, 10 minutes at most](runs/short-pause) | **35.967 s** ([35.833 s](runs/short-pause-jump-fall) with the 98.9 m ending) | 3.8 minutes |
| [No pausing](runs/no-pause) | **38.400 s** ([38.200 s](runs/no-pause-jump-fall) with the 98.9 m ending) | none |
| [Mouse only, no keys pressed](runs/mouse-only) | **29.767 s** ([29.467 s](runs/mouse-only-jump-fall) with the 98.9 m ending) | 6 hours |
| [100 m backwards](runs/backwards-100m), over the wall and off the edge of the world | **46.500 s** | 7 hours |
| [Lowest winning score](runs/negative-win): touch 98.9 m, go back over the wall, fall on the last of the track | **-8.0 m** in 48.133 s | 58 hours |
| [Highest winning score](runs/longest-win): fly on to the far end of the track | **110.4 m** in 21.033 s | 30 hours |

| Sprint | With the glitch | No pausing |
|---|---|---|
| 10 m | [**2.967 s**](runs/10m) ([3.133 s](runs/mouse-only-10m) without R) | [**6.900 s**](runs/10m-no-pause) |
| -3 m | [**1.333 s**](runs/minus-3m) | [**3.500 s**](runs/minus-3m-no-pause) |

Sprints end when his torso reaches the mark. All of these finished in the real game on 2026-12-29. Full table:
[runs/README.md](runs/README.md).
[A drawing of the 19.233 s run](media/help-glitch-19.233-render.mp4) (simulated poses, not game footage).

**The glitch:** the "?" help button freezes the clock and the physics, but the game keeps adding torque to the runner's
head on every tick. Closing it releases all of that at once. He whips himself off the line and slides 100 m on his back at
about 5.3 m/s; the engine caps every body at 6 m/s. Details: [docs/mechanics.md](docs/mechanics.md).

## Watch a run in the real game

1. Open https://foddy.net/legacy/Athletics.html in desktop Chrome.
2. Open DevTools > Console and paste a whole file from [`players/`](players).
   - `*.player.js` plays the run.
   - `*.recorder.js` plays it and gives you an MP4 of the game's canvas.

Start with `short-pause-35.967.player.js`, which takes about a minute. The 19.233 s run takes roughly 8 to 20 minutes, because
all 4.9 million paused ticks really run. The scripts replace the page's clock and load the game into a frame. They read
game state to time their inputs but never write to it. They also silence one sound-volume call that would slow the replay.

## Verify and search

Needs x86-64 Linux, g++, make and Python 3.

```sh
make test        # replays every archived run in the simulator (needs AVX2 + FMA)
make test-fast   # checks the 8-lane simulator against the plain one (needs AVX-512)
make search      # builds the beam search (needs AVX-512)
python3 approaches/beam-search/evolve.py --out work/a --minutes 60 --workers 2
```

The runs reproduce exactly. The searches do not: they are random and stop on wall-clock time, so expect similar times
rather than the same inputs. The published times grew from the seed runs in `approaches/beam-search/seeds/`.

## Layout

| Folder | What |
|---|---|
| `runs/` | Finished runs by category, plus the generated leaderboard |
| `sim/` | Bit-exact simulator shared by every approach |
| `approaches/` | One folder per way of searching. Start a new one from `_template/` |
| `tools/` | Check, trace and render runs; build the browser scripts |
| `players/` | Generated browser scripts |
| `docs/` | [Mechanics](docs/mechanics.md), [can it reach 10 s?](docs/ten-seconds.md), [run format](docs/run-format.md), [findings and dead ends](docs/findings.md), [open ideas](docs/ideas.md) |

Approaches share nothing but the simulator and the [run format](docs/run-format.md), so each can use any language and be
worked on separately.

## Adding a run

1. `build/check run.txt` must end in `LANDED` (or `REACHED`, with `QWOP_GOAL` set, for a distance category in `tools/runfile.py`).
2. Save it as `runs/<category>/<seconds>.txt`, with a `.json` beside it holding `approach`, `by` and `verified`.
3. Run `make leaderboard players`, then `make test`.
4. Play it in the real game. Until it finishes there, `verified` stays `not yet`. Then set `verified` and `verified_run`
   (`make verify` prints the value). Add new files rather than renaming old ones, so earlier results stay in the archive.

`short-pause` allows 18,000 paused ticks. Waiting on the "click to begin" screen is allowed in every category.
`jump-fall` runs may end with the [98.9 m jump-fall](docs/mechanics.md), which wins on the game's own screen short of 100 m.
Search and check them with `QWOP_FINISH=any` set.

## Licence

Our code, runs and renders are [MIT](LICENSE). The simulator derives from Box2D (zlib). QWOP belongs to Foddy.net and
none of it is in this repo, footage included: see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
