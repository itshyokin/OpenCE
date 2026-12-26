# Echo Ops HUD

`display.hud = "echo"` (the default) draws Echo Ops' own HUD for one player's
screen; `"level"` draws the one that each level has. Split screen always has the
level's.

- **Top:** the shield as an arc that empties toward its middle. What a hit took
  stays white for a moment. Under a quarter it blinks red, and an overshield is
  gold over it. Under it the health, in eight parts: amber at half, red at a
  quarter.
- **Bottom right:** the grenades, with a line under the kind that is next; the
  weapon on the back; the weapon in hand, its rounds, what is left, and a mark
  for each round (or each two or more of a big magazine). A battery has its
  charge, with the heat as the bar.
- **Bottom left:** a ring about the motion sensor, whose blips are the game's.

The reticles, waypoints, vehicles' panels, damage arrows, messages and blinking
by the campaign's scripts are the game's. Cutscenes have no HUD.

`port/linux/game/echo_hud.c` draws it. The shapes are white pictures that
`tools/echo_ops/menu_theme.py` makes (`hud`), of this project's own design, and
`echo_hud.c` colors them. `hud_unit.c` and `hud_weapon.c` leave out what it
replaces.
