/*
RAGDOLL.H

Dead bodies that fall as bodies do (ragdoll.c, docs/echo_physics.md).
*/

#ifndef __RAGDOLL_H
#define __RAGDOLL_H
#pragma once

struct damage_data;
struct rigid_pose;
struct collision_bsp;
struct collision_model;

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
/* (flood.c) one that is dead shakes, or is drawn bigger */
void ragdoll_twitch(long biped_index, real strength);
void ragdoll_swell(long biped_index, real size);
/* its chest's node, and how it lies: which way it would face if it stood up */
short ragdoll_chest(long biped_index);
void ragdoll_lies(long biped_index, real_vector3d *facing, boolean *on_front);
/* a map goes, or a saved game comes back */
void ragdolls_forget(void);
void ragdolls_dispose(void);

/* (crates.c) the world's shapes and poses */
void rigid_pose_from_matrix(real_matrix4x3 const *matrix, struct rigid_pose *pose);
void rigid_matrix_from_pose(struct rigid_pose const *pose, real_matrix4x3 *matrix);
void *rigid_node_shape(struct collision_bsp const *bsp, boolean mesh);
struct collision_bsp const *rigid_node_bsp(struct collision_model const *collision, short node_index);
struct collision_model const *rigid_object_collision(long definition_index);
boolean rigid_in_the_level(real_point3d const *point);

#endif
