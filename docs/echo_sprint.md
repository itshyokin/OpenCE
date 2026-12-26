# Echo Ops sprint

Hold `controls.sprint` (Left Shift) while moving forward, or tap a controller's
crouch button with the stick all the way forward: the sprint then lasts until the
stick is let go or something stops it. Holding the button crouches, at any speed.
MCC's layouts have a button for it, and there the crouch button only crouches:
the one that armor abilities have in the later games (X on Bump & Jump, LB on
Reclaimer, the left stick on Zoom & Shoot and Green Thumbs) starts and stops it. `game.sprint`
turns it off, and `game.sprint_multiplier` is how much faster than running it is.
Local games only: a player's input in a network game has no room for it.

- Firing, throwing, reloading, zooming and crouching stop it. A weapon takes
  four ticks to come up before it fires, and a tap of the trigger in that time
  is kept. A sprint goes on through the air.
- It has no limit. Damage does not slow it, its turning or its jump, but the
  shield does not recharge during it: the wait before a recharge stops too, and
  goes on from there afterwards.
- **The body.** A model runs with its animation graph's `sprint rifle
  move-front`, `sprint pistol move-front` or `sprint missile move-front`, for
  what it holds. The names are looked up as they are: a graph need not list
  them anywhere else. A graph without them runs faster with its usual run.
- **First person.** The weapon and the hands turn as one piece about the right
  wrist (`frame r wriste`), so every weapon sprints with the animations that it
  has. The pose's numbers are at the top of `port/linux/game/sprint.c`.
