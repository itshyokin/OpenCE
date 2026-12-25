# Echo Ops armor

SPARTAN in the main menu chooses what your Spartan wears: a helmet, each
shoulder, a chest, arms and legs, and the primary, secondary, visor and lights
colors. Left and right change a row, FULL SET changes every piece at once, and
the Spartan beside the list wears it. The choice is kept in `config.toml`'s
`[armor]`, where a color can be any `"#RRGGBB"`.

Local players wear it in third person, in their shadow and in first person, on
every level whose player has the bones that the pieces are for (Blood Canyon's
does). On other levels, and for everyone else in a level, nothing changes. It is
only a look: hit volumes, markers and animations stay the level's. In split
screen, every player wears the same.

## Pieces

A piece is a Halo CE `.gbxmodel` in a mod:

    mods/<mod>/tags/characters/echo_ops/armor/<slot>/<set>.gbxmodel

The slots are `helmet` (with its visor), `shoulder_left`, `shoulder_right`,
`chest`, `arms` and `legs`. The file's name is the name in the menu, with `_`
for a space, and the menu lists what it finds, so a new file is a new choice. A
set need not have every slot. `undersuit/techsuit.gbxmodel` is always worn, and
`pose.gbxmodel` is the stance of the menu's Spartan (its nodes' default places).

- The vertices' nodes are found by name among the player's 59
  (`undersuit/techsuit.gbxmodel` has them all).
- A part can name 22 nodes, and all of the pieces worn together can have 32
  parts and 32 shaders. The base map's scale is taken as 2, 2.
- A shader need not exist as a tag: its look is its material,
  `<shader>.material.toml` ([echo_materials.md](echo_materials.md)).
  `material_texture_layout = "halo4_color"`, `object_color` and
  `change_color_green` are how the colors get in.
- `hands/arms`, `hands/shoulder_left` and `hands/shoulder_right` hold the same
  sets for first person, on Halo's own first-person bones, and
  `hands/undersuit/techsuit.gbxmodel` the hands themselves.

## The importer

`tools/echo_ops/armor_importer/Echo Ops Armor Importer.html` makes these files
from an installed Halo 4 Editing Kit. Open it in Microsoft Edge or Google
Chrome, and pick the kit's folder and the game's. It leaves out the women's
versions, the skins and the decals. A material that is already there is kept.
`import.mjs` runs the same code from the command line:

    node import.mjs <the kit's tags folder> <the mod's folder> [set,set] [nochief]

No armor is in this repository.

## Code

`port/linux/game/echo_armor.c` finds the pieces, keeps the choice, adds the tags
that the armor is drawn with to the loaded map's, and draws the preview.
`mod_models_assemble` (`mod_models.c`) makes one model of the pieces' files.
`render_objects.c`, `first_person_weapons.c` and `modern_shadows.c` ask it which
model and colors a unit is drawn with. The screen is
`port/assets/menus/ce/main_menu.spartan.xml`, and its rows are in
`menu_functions.c`.
