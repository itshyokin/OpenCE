# Echo Ops HUD

`display.hud = "echo"` (the default) draws Echo Ops' own HUD for one player's
screen, as seen from inside a helmet; `"level"` draws the one that each level
has. Split screen always has the level's. Settings > Video > User Interface has
these.

- **Top middle:** the shield, which empties to the left. What a hit took stays
  white for a moment. Under a quarter it is red, and an overshield is gold over
  it. In its underside the health: amber at half, blinking red at a quarter.
- **Top left:** the grenades, those that are next on a shelf.
- **Top right:** the weapon in hand as a line drawing, how many rounds are left
  besides those in it, and a mark for each round in it (or each two or more of a
  magazine of over 120). A battery has its charge, and its heat as a bar. Above
  it, smaller, the weapon on the back.
- **Bottom left:** the motion sensor, its range beside it.
- **Around it all** (`display.hud_helmet`): the helmet's edge, and the visor's
  lines. `display.hud_aberration` puts a little red and blue at their edges.

The reticles, waypoints, vehicles' panels, damage arrows, messages and blinking
by the campaign's scripts are the game's. Cutscenes have no HUD.

`port/linux/game/echo_hud.c` draws it. The shapes are white pictures that
`tools/echo_ops/hud_theme.py` makes, of this project's own design, and
`echo_hud.c` colors them. The weapons' drawings are made from the weapons' own
models when they are first shown (`weapon_schematic.c`), so any weapon has one.
`hud_unit.c`, `hud_weapon.c` and `motion_sensor.c` leave out what it replaces.
