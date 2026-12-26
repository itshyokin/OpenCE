/*
FLOOD.H

Infection forms that raise the dead (flood.c, docs/echo_flood.md).
*/

#ifndef __FLOOD_H
#define __FLOOD_H
#pragma once

struct damage_data;

/* (game_tick, after the objects) */
void flood_update(void);
/* (infection_swarm_control) whether a form goes to a body, and where that is.
target is what it would attack, or NULL */
boolean flood_form_steers(long form_index, real_point3d const *target, real_point3d *body);
/* whether it digs into one, and stays; `killed` is what it is on, if it died */
boolean flood_form_digs(long form_index, long killed);
/* (ragdoll_hit) a dead one is hit: what ruins a body */
void flood_body_hit(long object_index, struct damage_data const *damage, real amount);
void flood_forget(void);
/* (mods.c) the map's tags go */
void flood_dispose(void);

#endif
