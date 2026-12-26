/*
RAGDOLL.H

Dead bodies that fall as bodies do (ragdoll.c, docs/echo_physics.md).
*/

#ifndef __RAGDOLL_H
#define __RAGDOLL_H
#pragma once

struct damage_data;

/* (game_tick, before the objects) a tick of the physics */
void ragdolls_update(void);
/* (biped_update) whether the ragdoll moves the biped, and nothing else does */
boolean ragdoll_update_biped(long biped_index);
/* (object_compute_node_matrices) whether the nodes are the ragdoll's */
boolean ragdoll_holds_nodes(long object_index);
/* (object_damage_aftermath) what hit it, for the way it falls */
void ragdoll_hit(long object_index, struct damage_data const *damage, real amount);
/* (biped_accelerate) whether the ragdoll took the push */
boolean ragdoll_accelerate(long biped_index, real_vector3d const *acceleration);
/* a map goes, or a saved game comes back */
void ragdolls_forget(void);
void ragdolls_dispose(void);

#endif
