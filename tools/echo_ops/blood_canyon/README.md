# Blood Canyon

Echo Ops' playtest level: Blood Gulch under its own name, as a solo level with
marines, waves of Covenant, a rack of weapons and vehicles. PLAYTEST in the main menu starts it.

No Halo file is kept here. These scripts make the level from tags that belong to
whoever runs them, and the map takes its sounds and most textures from the
player's own Master Chief Collection as it loads.

- `make.py` copies the scenario and places everything.
- `blood_canyon.hsc` is the level's script.
- `post.py` marks the sounds as MCC's.
- `invader.patch` lets Invader (https://github.com/SnowyMouse/invader, GPL-3.0)
  extract and build tags whose sounds are only in MCC.

The map goes in `mcc_maps/_echo_ops/blood_canyon.map`, beside the game.
