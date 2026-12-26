# Echo Ops tuning

A mod's `tags/echo_ops/tuning.toml` changes numbers of the map's tags, and of
Echo Ops' own features, on MCC's maps too. The tags themselves are not changed.
The game reads the file again within a second of a change, and without it
everything has its own numbers again. A file with a mistake in it changes
nothing, and the log says what is wrong.

`tools/echo_ops/tuning_editor` has a window for it. Open the page in Microsoft
Edge or Google Chrome, and pick the folder that the game is in.

```toml
[echo_ops]
lunge_reach = 3
hud_main = "#86BEF6"

["weapons\\assault rifle\\assault rifle.weapon"]
"trigger1.rate_of_fire" = 12
"magazine1.magazine" = 32
```

A table is a tag's name with its group. A weapon's keys for a trigger or a
magazine begin with which one it is. A tag that a level has not got is left out
there.

The game writes what each level has, once it is loaded, to
`echo_ops_values/<map>.json` beside `config.toml`: every tag that can be tuned,
its own numbers, and a description of each key. The editor shows what it finds
there, so a level has to be loaded once for its weapons and characters to be in
the editor. Those files hold numbers of Halo's own tags: do not share them.

Health and shields are given to a character as it appears, so a change is for
the next ones. A magazine's size is for the next reload.

## Code

`port/linux/game/echo_tuning_fields.inl` lists every number: a new line there is
all that a new one needs, in the editor too. `echo_tuning.c` finds and changes
them, and keeps what they were. `port/linux/src/echo_tuning_file.c` has the
files. Echo Ops' own numbers are `tunes` in `echo_tuning.c`.
