# The Flood raise the dead

An infection form that comes to a body digs into it. The body shakes, and it
gets up as a Flood (`game.flood_infection`, on without a setting). In Halo 1 the
forms are only after the living.

| Body | Rises as |
| --- | --- |
| Marines, crewmen | a human combat form |
| Elites | an Elite combat form |
| Grunts, Jackals | a carrier form, once they have swollen |
| Combat forms | a combat form again, once, with less health |
| Hunters, Spartans, Captain Keyes | nothing |

- One that a form kills turns at once. Elites are safe while they have shields.
- A form that digs in can be shot off. A body is ruined for them by an
  explosion, by fire, or by two melees, once it is dead.
- With someone to attack, only some of the forms go for bodies. The others do
  when there is no one, or when a body is much nearer.
- It takes the weapon that lies beside it, if a combat form can use it.
- A risen one is in no encounter. A mission's script that waits until an
  encounter is dead does not wait for it.
- What is under way is not saved: after a checkpoint, a body that shook is a
  body again.
- Local games only, campaign and split screen.

How long it all takes, how many rise at once and how much health they have is in
the tuning editor, under Flood.

## In a level of your own

A body can only rise as what the level has. Put the actor variants in the
scenario's actor palette: `characters\flood_infection\flood_infection`,
`characters\floodcarrier\floodcarrier`, and `floodcombat_human` and
`floodcombat elite` with `unarmed` and the weapons that they may pick up. They
need no encounter. A level without combat forms is as it always was.

Who is what is told by the actor that plays the biped (marine, crew, elite,
grunt, jackal), so characters of your own work too.

`port/linux/game/flood.c` has it all; `actor_type_infection.c` asks it where a
form goes.
