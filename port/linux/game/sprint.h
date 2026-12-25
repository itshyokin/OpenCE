/*
SPRINT.H

Echo Ops' sprint (sprint.c).
*/

#ifndef SPRINT_H
#define SPRINT_H

/* each input update of a local player: whether it asks to sprint (the
keyboard's controls.sprint, or its controller's crouch button, which does
not crouch a player whose stick is all the way over). Whether that button is
a sprint's, which goes on in the air instead of crouching there */
boolean sprint_control_update(short controller_index, long unit_index, boolean crouch_button_held);
/* whether a local player's fire button waits for the weapon to come up from a
sprint, which it ends */
boolean sprint_fire_waits(short controller_index, long unit_index, boolean fire_button_held);
/* whether a tap that waited is due: the trigger's pull, now that it is let go */
boolean sprint_fire_waited(short controller_index);
/* how much faster than it runs forward the biped moves this tick: 1 unless
it is a local player's, sprinting */
real sprint_movement_scale(long biped_index);

boolean sprint_unit_sprinting(long unit_index);
/* the animation of a unit that runs forward: the graph's sprint for what it
holds while it sprints, or the one given */
short sprint_animation_index(long unit_index, long animation_graph_index, char const *weapon_class,
	short animation_index);
/* whether a unit that runs forward began or stopped sprinting since its
animation was chosen */
boolean sprint_animation_outdated(long unit_index, long animation_graph_index, char const *weapon_class);
/* turns a local player's first-person weapon and hands (their nodes, in the
world) as it sprints, about the pivot: the right wrist */
struct render_camera;
void sprint_first_person_pose(short local_player_index, long unit_index, long weapon_index, boolean weapon_idle,
	struct render_camera const *camera, real_point3d const *pivot, real_matrix4x3 *node_matrices, short node_count);

#endif
