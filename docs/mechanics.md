# Mechanics

Found by observing the game and confirmed by replaying runs in it. One physics unit is 0.1 m on the game's scale.

## Clock and physics

- The game updates 30 times a second. Each update advances the physics by 0.04 s and the timer by 1/30 s.
- The finish screen shows the timer divided by 10, so 19.233 s appears as "1.9 seconds".
- Each body moves at most 2 units per step, which is 6 m/s on the in-game timer. See [the 10-second question](ten-seconds.md)
  for what that means for the best possible time.
- Rotation is limited to a quarter turn per step.
- Contacts depend on the order of Box2D's dynamic tree, so the simulator reproduces the tree too.

## Falling and finishing

- Head, arms and forearms touching the track count as a fall. **The torso does not**, so he may slide on it.
- **Only the left foot can finish**: it must make a new contact with the track beyond 100 m.
- **The 98.9 m jump-fall.** A new left-foot contact beyond 989 units makes the game treat him as jumping. If his head or an
  arm then touches the track, the game shows the same NATIONAL HERO screen, with the distance reached (for example 97.5 m).
  Confirmed against the real game on 2026-12-29: the threshold is exactly 989.0, at the same contact point as the 1000.0
  rule. The simulator accepts it only with `QWOP_FINISH=any`, so ordinary searches cannot drift into it.
- That state never expires. After one left-foot landing past 98.9 m, a fall anywhere on the track wins, even behind the start.
- The track runs from x = -80 to x = 1104 (-8.0 m to 110.4 m), because the camera stops at both ends and the tiles follow it. That is also
  the range of winning scores.
- If the foot lands before the head hits in the same step, it still counts as a finish.

## The help-screen glitch

Every update adds `-4 * (head angle + 0.2)` to the torque on the head, and nothing ever clears it. Clicking "?" at the top
left stops the timer and the physics, but this line keeps running. So:

- n ticks with the help screen open add n times that amount, at no cost on the timer.
- The sign depends on the head angle at the time the screen opens.
- Closing it (click the panel) resumes at once, and the next step applies all the stored torque.
- The "click to begin" screen does the same before the clock starts, in one direction only.

## Things about the browser

- Mouse presses take effect immediately. Key changes take effect on the next update.
- While the page is hidden the game stops drawing but keeps simulating. The recorder hides that event from the game.
- With sound blocked, the audio library queues one volume change per tick and gets slower and slower. The browser scripts
  replace that call with an empty one. It does not touch the physics.
