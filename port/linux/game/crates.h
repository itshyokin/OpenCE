/*
CRATES.H

Crates and what else can be knocked around (crates.c, docs/echo_physics.md).
*/

#ifndef __CRATES_H
#define __CRATES_H
#pragma once

struct damage_data;

/* whether an object is one: scenery whose tag has an acceleration scale */
boolean crate_is(long object_index);
/* whether one is as near as that to a point */
boolean crates_near(real_point3d const *center, real radius);
/* (ragdolls_update) before the physics' tick: whether there are any; and after */
boolean crates_update(void);
void crates_moved(void);
/* (object_damage_aftermath) */
void crate_hit(long object_index, struct damage_data const *damage, real amount);
void crate_accelerate(long object_index, real_vector3d const *acceleration, real_point3d const *point);
/* (physics_update) while a vehicle looks where it can go, crates are not in its
way (collision_model_instance_new): it knocks them out of it */
void crates_yield(boolean yield);
boolean crate_yields(long object_index);
void crates_forget(void);

#endif
