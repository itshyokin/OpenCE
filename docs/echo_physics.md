# Echo Ops physics

The dead fall as bodies do (`game.ragdolls`), with
[Box3D](https://github.com/erincatto/box3d) (`port/third_party/box3d`, MIT).

A biped's parts are the shapes that its collision model has for its nodes, and
its joints are where its nodes are, so every biped of a map that is built as
Halo's are falls, and none needs a tag of its own. Nodes are known by the ends
of their names: pelvis, spine1, head, thigh, calf, horselink, foot, upperarm and
forearm (and `b_spine3`, which is Halo 4's chest). It takes a pelvis as the
first node, and five parts. All other nodes go along with the part before them.
A biped that has not got these, or that is destroyed when it dies, dies with its
animation, as before.

Where the last shot hit is what goes back first, and an explosion throws it all.
Both, and how stiff the joints are, are in the tuning editor (Player, Ragdolls):
`ragdoll_push` and `ragdoll_stiffness`.

Bodies meet the level, scenery, doors, crates and each other. A vehicle throws
whom it kills, and drives through the dead. They do not stop anything themselves.

- Local games only, campaign and split screen, not yet in network games.
- Up to 24 at once. One that has come to rest stays as it lies, and costs
  nothing until something hits it.
- The physics is not saved. When a checkpoint comes back, those at rest stay so,
  and those that were falling fall again.

`port/linux/game/ragdoll.c` has it all, and `port/linux/src/rigid.c` is what the
game's code sees of Box3D.

## Crates

Scenery whose tag has an *acceleration scale* above 0 can be knocked around
(`game.crates`). Halo's own scenery has 0. 1 is a common crate; less is heavier.
Players and characters push it, vehicles plough through it, shots, melees and
explosions throw it, and it stacks and falls. It stops bullets and feet as any
scenery does. How hard hits throw all of them is `crate_push` in the tuning
editor.

- Its shape is the convex hull of its collision model's first node, so a crate
  needs a collision model, and a hollow thing is a solid one.
- In Sapien, place it a little above the ground: it settles as the level starts.
- Up to 128 in a level. Those at rest cost next to nothing.
- Checkpoints have them where they were, and how fast they went. Crossing into
  another of a level's BSPs puts unnamed scenery back where it was placed.

`port/linux/game/crates.c` has it.
