/*
SPRINT.H

Echo Ops' sprint (sprint.c).
*/

#ifndef SPRINT_H
#define SPRINT_H

/* each input update of a local player: whether it asks to sprint (the
keyboard's controls.sprint, or its controller's crouch button, which does
not crouch a player whose stick is all the way over) */
void sprint_control_update(short controller_index, long unit_index, boolean crouch_button_held);
/* how much faster than it runs forward the biped moves this tick: 1 unless
it is a local player's, sprinting */
real sprint_movement_scale(long biped_index);

#endif
