/*
SMART_SCOPE.H

Echo Ops' zoom for the weapons that have no scope (smart_scope.c).
*/

#ifndef __SMART_SCOPE_H
#define __SMART_SCOPE_H
#pragma once

#include "echo_tuning.h"

#define SMART_SCOPE_MAGNIFICATION echo_tuning(_echo_tune_scope_zoom)

/* whether the weapon has no scope of its own and zooms with this */
boolean smart_scope_weapon(long weapon_index);
/* whether the unit looks through one now, the weapon still before it */
boolean smart_scope_unit(long unit_index);
/* the local player's zoom level for what a real scope shows: NONE with this */
short smart_scope_level(short local_player_index);
/* how far in it is, 0 to 1 */
real smart_scope_amount(short local_player_index);
/* moves the weapon and the hands (their nodes, in the world) aside for it */
struct render_camera;
void smart_scope_pose(short local_player_index, long unit_index, struct render_camera const *camera,
	real_matrix4x3 *node_matrices, short node_count);

#endif
