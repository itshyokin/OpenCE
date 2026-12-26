/*
MELEE_LUNGE.H

Echo Ops' melee lunge, and who a player aims at (melee_lunge.c).
*/

#ifndef __MELEE_LUNGE_H
#define __MELEE_LUNGE_H
#pragma once

/* (bipeds.c) a player's melee starts, whose hit is due in `ticks` ticks: it
lunges if an enemy is in reach of one */
void melee_lunge_begin(long biped_index, short ticks);
/* the ground speed it wants this tick, along `forward` and to the left of it;
FALSE when it does not lunge */
boolean melee_lunge_movement(long biped_index, real_vector3d const *forward, real_vector3d *movement);
/* whether the blow, now due, waits for the lunge to arrive (asked once more
when it has, which ends it) */
boolean melee_lunge_waits(long biped_index);
/* (hud_weapon.c) whether the player's unit aims at a living ally */
boolean player_aims_at_ally(long unit_index);

#endif
