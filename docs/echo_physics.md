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

Bodies meet the level, scenery, doors and vehicles, which push them, and each
other. They do not stop anything themselves.

- Local games only, campaign and split screen, not yet in network games.
- Up to 24 at once. One that has come to rest stays as it lies, and costs
  nothing until something hits it.
- The physics is not saved. When a checkpoint comes back, those at rest stay so,
  and those that were falling fall again.

`port/linux/game/ragdoll.c` has it all, and `port/linux/src/rigid.c` is what the
game's code sees of Box3D.
