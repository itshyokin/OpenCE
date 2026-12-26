/*
ECHO_TUNING.H

Echo Ops' tuning (echo_tuning.c, docs/echo_tuning.md): the numbers of the
map's tags, and of Echo Ops' own features, that a mod's tuning.toml changes.
*/

#ifndef __ECHO_TUNING_H
#define __ECHO_TUNING_H
#pragma once

/* Echo Ops' own numbers */
enum
{
	_echo_tune_sprint_speed = 0,
	_echo_tune_lunge_reach,
	_echo_tune_lunge_speed,
	_echo_tune_lunge_cone,
	_echo_tune_scope_zoom,
	_echo_tune_ragdoll_push,
	_echo_tune_ragdoll_stiffness,
	_echo_tune_crate_push,
	_echo_tune_flood_reach,
	_echo_tune_flood_split,
	_echo_tune_flood_dig,
	_echo_tune_flood_shake,
	_echo_tune_flood_swell,
	_echo_tune_flood_most,
	_echo_tune_flood_health,
	_echo_tune_flood_again,
	_echo_tune_hud_main,
	_echo_tune_hud_pale,
	_echo_tune_hud_health,
	_echo_tune_hud_overshield,
	_echo_tune_hud_warning,
	_echo_tune_hud_amber,
	NUMBER_OF_ECHO_TUNES
};

real echo_tuning(short tune);
/* a color's 0xRRGGBB, with this much alpha */
#define ECHO_TUNING_COLOR(tune, alpha) ((unsigned long)(alpha) << 24 | (unsigned long)echo_tuning(tune))

/* (mods.c) the map's tags are there, or go */
void echo_tuning_tags_loaded(void);
void echo_tuning_tags_unloaded(void);
/* (game_tick) reads the file again when it has changed */
void echo_tuning_update(void);

#endif
