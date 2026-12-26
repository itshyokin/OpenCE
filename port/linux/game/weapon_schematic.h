/*
WEAPON_SCHEMATIC.H

A weapon as a line drawing, for Echo Ops' HUD (weapon_schematic.c).
*/

#ifndef __WEAPON_SCHEMATIC_H
#define __WEAPON_SCHEMATIC_H
#pragma once

struct bitmap_data;

enum
{
	WEAPON_SCHEMATIC_WIDTH = 256,
	WEAPON_SCHEMATIC_HEIGHT = 128,
	/* (the bitmap: beside the drawing, the same at half its size) */
	WEAPON_SCHEMATIC_BITMAP_WIDTH = 512,
};

/* the weapon's drawing, white, its muzzle to the left: made from its model
when it is first asked for. `bounds`: the part of the bitmap that it
covers, `small` or not.
NULL: it has no model that can be read */
struct bitmap_data *weapon_schematic(long weapon_index, boolean small, rectangle2d *bounds);
/* forget them all (a new map) */
void weapon_schematics_reset(void);

#endif
