/*
ECHO_ARMOR.H

Echo Ops' armor: the Spartan the local players wear (echo_armor.c,
docs/echo_armor.md).
*/

#ifndef __ECHO_ARMOR_H
#define __ECHO_ARMOR_H
#pragma once

#include "math/real_math.h"

/* the menu's rows */
enum
{
	_echo_armor_row_body = 0,
	_echo_armor_row_helmet,
	_echo_armor_row_shoulder_left,
	_echo_armor_row_shoulder_right,
	_echo_armor_row_chest,
	_echo_armor_row_arms,
	_echo_armor_row_primary,
	_echo_armor_row_secondary,
	_echo_armor_row_visor,
	_echo_armor_row_techsuit,
	NUMBER_OF_ECHO_ARMOR_ROWS
};

/* (mods.c) the map's tags are loaded, or go */
void echo_armor_tags_loaded(void);
void echo_armor_tags_unloaded(void);

/* the model and colors that a unit is drawn with: the armor's when a local
player wears it, else those given */
long echo_armor_model(long object_index, long model_index);
/* the same body as its own player sees it, looking down */
long echo_armor_own_body(long armor_model_index);
struct real_matrix4x3 const *echo_armor_nodes(long object_index, long model_index, struct real_matrix4x3 const *nodes);
long echo_armor_hands(long unit_index, long model_index);
real_rgb_color const *echo_armor_colors(long object_index, real_rgb_color const *colors);

/* the menu: whether any mod has armor, a row's words, and the next choice of
a row (or the one before) */
boolean echo_armor_available(void);
void echo_armor_row_text(short row, char const **label, char *value, long size);
boolean echo_armor_row_step(short row, short direction);
/* a row's choices, for its pop-up: how many, the one it has (NONE: none of
them), each one's name and color (FALSE: it is no color), one to try on (a row
of NONE ends it) and to keep */
short echo_armor_choice_count(short row);
short echo_armor_choice_current(short row);
void echo_armor_choice_text(short row, short choice, char *text, long size);
boolean echo_armor_choice_color(short row, short choice, unsigned long *rgb);
void echo_armor_try(short row, short choice);
boolean echo_armor_choose(short row, short choice);
/* this frame, the Spartan is drawn over the menus, in this part of their 640
by 480 (and past its sides): what the row is about is looked at, all of it for
NONE */
void echo_armor_preview(short row, short x, short y, short width, short height);
/* the player turns it (radians), closer (more than 1 looks nearer) and up it */
void echo_armor_preview_move(real turn, real closer, real up);
/* with it, a picture of one of a row's pieces */
void echo_armor_picture(short row, short choice, boolean focused, rectangle2d const *bounds);
/* (render_frame) */
boolean echo_armor_preview_ground(rectangle2d *bounds);
void echo_armor_preview_draw(void);

#endif
