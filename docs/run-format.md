# Run format

One line of text: `<steps> <pre> <sequence>`

- **steps**: game steps until the finish. In-game time = steps / 30. A minus sign marks an unfinished run.
- **pre**: update ticks to wait on the "click to begin" screen. `-1` means: begin, stand for a moment, hold the first keys and
  press R. The run starts from that restart.
- **sequence**: one digit per step, the keys held during it. `(n)` before a digit means: open the help screen, wait n
  ticks, close it, then take the step.

| 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| none | Q | W | O | P | Q+O | Q+P | W+O | W+P |

Example: `0(300)7` is one step with no keys, 300 ticks of help screen (10 seconds), then one step holding W and O.

The browser scripts carry a compact form (run-length keys, base-62 pauses, checksum), written by `tools/runfile.py`.
