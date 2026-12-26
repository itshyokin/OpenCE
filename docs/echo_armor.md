# Echo Ops armor

SPARTAN in the main menu chooses what your Spartan wears: a male or female body,
a helmet, each shoulder, a chest, and the primary, secondary, visor and
techsuit colors. A on a row (or a click) opens every choice it has, the pieces as
pictures in your colors and the colors as swatches; the Spartan beside them tries
on the one that is pointed at, A keeps it and B goes back. Left and right change
a row without opening it. The choice is kept in `config.toml`'s `[armor]`, where a
color can be any `"#RRGGBB"`.

The Spartan stands still until you move it: the right stick, or a drag with the
mouse, turns it, and the triggers, or the mouse's wheel, come closer and go back.
Opening a row shows the part that it is about.

On the main menu it stands with a rifle: `rifle/assault_rifle.gbxmodel`, a model
on the armor's bones, and `menu.pose`; the SPARTAN screen's is `spartan.pose`.
Without them it has the stance of `pose.gbxmodel`. A `.pose` file is a loop:
`EPOS`, the numbers of nodes and frames (16 bits each), frames a second (a
float), and for each frame every node's forward, left, up and position in the
model's space, 12 floats.

`mods/<mod>/tags/ui/echo_ops/backdrop.png` is the picture behind the menus, of
your own; without one they have Echo Ops'.

The sets are MARK VI (Halo 4's, `mjolnir`, which is the default), MARK V, RECRUIT
(`spartan_iv`), AIR ASSAULT, EVA, ODST and SCOUT; `offered_sets` in
`echo_armor.c` names them, and other files in the folders are not listed. The
Chief's own (`chief`) is kept for later. The forearms and legs are always the Mark VI's and
the lights are off. TECHSUIT COLOR paints the panels of the suit under the armor;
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
`chest`, `arms` and `legs`. The menu lists the offered sets that it finds a file
of; a new one is a line in `offered_sets`. A set need not have every slot. `undersuit/techsuit.gbxmodel` is always worn, and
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

In first person, looking down shows your own body (`display.first_person_legs`):
the suit, the chest and the legs, in the pose of `first_person_legs.c`. The arms
are the first-person ones, which wear the Mark VI's forearms.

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

## Other models

A mod can replace any other model of a map in the same way, on MCC's maps too:
`tags/echo_ops/models/<the model's path>.gbxmodel`, such as
`tags/echo_ops/models/weapons/assault rifle/fp/fp.gbxmodel`. The file's nodes
have the names of the map's model's. A shader it names is the map's own of that
name, with its permutation, or a material under `characters/echo_ops`. Markers,
regions and permutations stay the map's, and every permutation is drawn as the
file's first geometry.
