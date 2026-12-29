# Guide for contributors and agents

Goal: the lowest in-game time in each category, using only inputs a player could make.

## Rules

1. Do not change the game. Only key presses and clicks; glitches reachable that way are welcome.
2. Never commit QWOP code, art, sound, footage or screenshots. See THIRD_PARTY_NOTICES.md.
3. A time counts only once it has finished in the real game. Until then its .json says "not yet".
4. Add outside code only if its licence allows it, and list it in THIRD_PARTY_NOTICES.md.

## Working side by side

- Read docs/findings.md and docs/ideas.md first. Claim an idea in docs/ideas.md before starting.
- One approach = one folder in approaches/ (copy _template/) and one branch, approach/<name>.
- Stay in your own approach's folder. Use other approaches' runs as seeds.
- sim/ is shared. Change it only to match the real game better, or to go faster with identical results. Run `make test test-fast`.
- Scratch output goes in work/. Record what you learned in docs/findings.md, failures included.
