# Echo Ops armor

SPARTAN in the main menu chooses what your Spartan wears: a male or female body,
a helmet, each shoulder, a chest, and the primary, secondary, visor and techsuit
colors. A on a row (or a click) opens every choice it has, the pieces as pictures
in your colors and the colors as swatches; the Spartan beside them tries on the
one that is pointed at, A keeps it and B goes back. Left and right change a row
without opening it. The choice is kept in `config.toml`'s `[armor]`, where a color
can be any `"#RRGGBB"`.

The arms and legs are always the default set's, Halo 4's Mark VI (its files are
`chief`), or for the female body, which it has no pieces for, the multiplayer
one's (`mjolnir`). The lights are off. TECHSUIT COLOR paints the panels of the suit under the armor;
NONE leaves them black like the rest of it.

Local players wear it in third person, in their shadow and in first person, on
every level whose player has the bones that the pieces are for (Blood Canyon's
does) or Halo's own Spartan's. On the campaign's levels every Chief wears it, so
the one in the cutscenes does too, and the helmet in his hand in the
ending matches. For everyone else in a level nothing changes. It is only a look: hit
volumes, markers and animations stay the level's. In split screen, every player
wears the same.

In a team game on Halo's own multiplayer levels, the primary color is the
team's.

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

The female body's pieces are in `female/<slot>/<set>.gbxmodel` and its suit is
`female/undersuit/techsuit.gbxmodel`. The helmets and the first-person pieces are
the same for both. BODY offers FEMALE when that suit is there, and then lists
only the sets that have such pieces (Halo 4 has none for the Chief's).

## The importer

`tools/echo_ops/armor_importer/Echo Ops Armor Importer.html` makes these files
from an installed Halo 4 Editing Kit. Open it in Microsoft Edge or Google
Chrome, and pick the kit's folder and the game's. It leaves out the skins
and the decals. A material that is already there is kept.
`import.mjs` runs the same code from the command line:

    node import.mjs <the kit's tags folder> <the mod's folder> [set,set] [nochief]

No armor is in this repository.

## Code

`port/linux/game/echo_armor.c` finds the pieces, keeps the choice, adds the tags
that the armor is drawn with to the loaded map's, and draws the preview.
`mod_models_assemble` (`mod_models.c`) makes one model of the pieces' files.
`render_objects.c`, `first_person_weapons.c` and `modern_shadows.c` ask it which
model, nodes and colors a unit is drawn with. Halo's own Spartan has 19 bones,
with other proportions, so `echo_armor_nodes` puts each of the armor's 59 nodes
on one or two of them as it is drawn (`echo_armor_bones.inl`, from a fit of the
two skeletons at rest). The screen is
`port/assets/menus/ce/main_menu.spartan.xml`, and its rows are in
`menu_functions.c`.
