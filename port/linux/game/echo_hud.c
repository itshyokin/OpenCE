/*
ECHO_HUD.C

Echo Ops' HUD: the shield as an arc at the top, under it the health; the
weapon, its rounds and the grenades at the bottom right; and the ring about
the motion sensor's blips. Its shapes are white pictures (tools/echo_ops/
menu_theme.py draws them), which are colored here.
*/

#include "cseries.h"
#include "real_math.h"
#include "tag_files/tag_groups.h"
#include "objects/objects.h"
#include "units/units.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "interface/hud_definitions.h"
#include "interface/ui_widget.h"
#include "render/render.h"
#include "text/unicode.h"
#include "menu_map_vote.h"
#include "echo_hud.h"

#include <math.h>
#include <string.h>
#include <stdio.h>

char const *config_string(char const *name);
unsigned long config_changes(void);
long halo_screen_width(void);
void draw_quad(rectangle2d *rectangle, pixel32 color);
long hud_unit_port_script_flags(void);
char *tag_get_name(long tag_index);

/* ---------- constants */

#define ECHO_HUD_LINE 0xD8BFE6F7UL
#define ECHO_HUD_DIM 0x70A9CBDDUL
#define ECHO_HUD_SHIELD 0xF0A6E0FFUL
#define ECHO_HUD_OVERSHIELD 0xF0FFC860UL
#define ECHO_HUD_HEALTH 0xF0DDF2FBUL
#define ECHO_HUD_WARNING 0xFFFF5A3CUL
#define ECHO_HUD_AMBER 0xFFFFB03AUL

enum
{
	/* the arcs' picture, in the menus' units, and half of what fills */
	ARC_WIDTH = 384,
	ARC_HEIGHT = 48,
	SHIELD_HALF = 170,
	HEALTH_HALF = 78,
	HEALTH_SEGMENTS = 8,

	/* hud_unit.c's flags for the scripts */
	_health_hidden_bit = 0,
	_health_blinks_bit,
	_shield_hidden_bit,
	_shield_blinks_bit
};

/* ---------- structures */

/* (as hud_weapon.c has them) */
struct weapon_interface_magazine_state
{
	boolean reloading;
	boolean can_fire;
	short rounds_loaded;
	short rounds_loaded_maximum;
	short rounds_remaining;
	short rounds_remaining_maximum;
};

struct weapon_interface_state
{
	real heat;
	real age;
	boolean overheated;
	byte pad09;
	short magazine_count;
	struct weapon_interface_magazine_state magazines[2];
};

/* ---------- globals */

extern struct hud_globals_definition *hud_globals;


static struct
{
	long unit_index;
	/* what the arcs show: a hit's loss stays for a moment, and goes */
	real shield, lost, health;
	unsigned long time, hit_time;
	short sensor_x, sensor_y;
	boolean sensor;
} echo_hud = { NONE };

/* ---------- drawing */

static void picture(char const *name, real x0, real y0, real x1, real y1, real s0, real t0, real s1, real t1, pixel32 color)
{
	struct bitmap_data *bitmap = menu_panel_bitmap(name, 0);
	rectangle2d box, source;

	if (!bitmap || x1 <= x0 || y1 <= y0)
		return;
	set_rectangle2d(&box, (short)floor(x0 + .5f), (short)floor(y0 + .5f), (short)floor(x1 + .5f), (short)floor(y1 + .5f));
	set_rectangle2d(&source, (short)s0, (short)t0, (short)s1, (short)t1);
	draw_bitmap_part(bitmap, &box, &source, color);
}

/* the middle of an arc's picture, as far to each side as `half` */
static void arc(char const *name, real middle, real top, real half, pixel32 color)
{
	half = (real)floor(half + .5f);
	picture(name, middle - half, top, middle + half, top + ARC_HEIGHT,
		ARC_WIDTH / 2 - half, 0.f, ARC_WIDTH / 2 + half, ARC_HEIGHT, color);
}

/* a part of an arc on both sides, between two distances from its middle */
static void arc_ends(char const *name, real middle, real top, real from, real to, pixel32 color)
{
	from = (real)floor(from + .5f);
	to = (real)floor(to + .5f);
	picture(name, middle - to, top, middle - from, top + ARC_HEIGHT,
		ARC_WIDTH / 2 - to, 0.f, ARC_WIDTH / 2 - from, ARC_HEIGHT, color);
	picture(name, middle + from, top, middle + to, top + ARC_HEIGHT,
		ARC_WIDTH / 2 + from, 0.f, ARC_WIDTH / 2 + to, ARC_HEIGHT, color);
}

static void bar(real x0, real y0, real x1, real y1, pixel32 color)
{
	rectangle2d box;

	set_rectangle2d(&box, (short)floor(x0 + .5f), (short)floor(y0 + .5f), (short)floor(x1 + .5f), (short)floor(y1 + .5f));
	if (box.x1 > box.x0 && box.y1 > box.y0)
		draw_quad(&box, color);
}

static void words(real x0, real y0, real x1, real y1, char const *text, boolean large, short alignment, real scale,
	pixel32 color)
{
	wchar_t line[64];
	rectangle2d box;
	short index;

	for (index = 0; index < NUMBEROF(line) - 1 && text[index]; index++)
		line[index] = (byte)text[index];
	line[index] = 0;
	set_rectangle2d(&box, (short)x0, (short)y0, (short)x1, (short)y1);
	menu_panel_label(&box, line, large, alignment, scale, color);
}

static pixel32 blink(pixel32 color, pixel32 other)
{
	return system_milliseconds() / 160 % 2 ? color : other;
}

/* ---------- what is shown */

static void unit_draw(struct unit_datum const *unit, long player_index, real middle)
{
	long flags = hud_unit_port_script_flags();
	unsigned long now = system_milliseconds();
	real seconds = MIN((now - echo_hud.time) * .001f, .25f);
	real shield = MAX(unit->object.shield_vitality, 0.f), health = PIN(unit->object.body_vitality, 0.f, 1.f);
	real top = 12.f;
	short segment;

	echo_hud.time = now;
	if (shield < echo_hud.shield - .001f)
		echo_hud.hit_time = now;
	echo_hud.shield = shield;
	if (echo_hud.lost < MIN(shield, 1.f))
		echo_hud.lost = MIN(shield, 1.f);
	else if (now - echo_hud.hit_time > 350)
		echo_hud.lost = MAX(MIN(shield, 1.f), echo_hud.lost - seconds * .9f);

	if (game_engine_has_shield(player_index) && !TEST_FLAG(flags, _shield_hidden_bit))
	{
		boolean low = shield < .25f || TEST_FLAG(flags, _shield_blinks_bit);
		pixel32 frame = low ? blink(ECHO_HUD_WARNING, 0x90FF5A3C) : ECHO_HUD_LINE;

		arc("pc\\echo\\hud_shield_back", middle, top, ARC_WIDTH / 2, 0xFFFFFFFF);
		if (echo_hud.lost > MIN(shield, 1.f))
			arc_ends("pc\\echo\\hud_shield_fill", middle, top, SHIELD_HALF * MIN(shield, 1.f), SHIELD_HALF * echo_hud.lost, 0xE0FFFFFF);
		if (shield > 0.f)
			arc("pc\\echo\\hud_shield_fill", middle, top, SHIELD_HALF * MIN(shield, 1.f),
				low ? ECHO_HUD_WARNING : ECHO_HUD_SHIELD);
		if (shield > 1.f)
			arc("pc\\echo\\hud_shield_fill", middle, top, SHIELD_HALF * MIN((shield - 1.f) * .5f, 1.f), ECHO_HUD_OVERSHIELD);
		arc("pc\\echo\\hud_shield_frame", middle, top, ARC_WIDTH / 2, frame);
	}
	if (!TEST_FLAG(flags, _health_hidden_bit))
	{
		short full = (short)ceil(health * HEALTH_SEGMENTS - .01f);
		pixel32 color = full <= 2 || TEST_FLAG(flags, _health_blinks_bit) ? blink(ECHO_HUD_WARNING, 0x80FF5A3C) :
			full <= 4 ? ECHO_HUD_AMBER : ECHO_HUD_HEALTH;

		for (segment = 0; segment < HEALTH_SEGMENTS; segment++)
		{
			real width = 2.f * HEALTH_HALF / HEALTH_SEGMENTS;
			real x = -HEALTH_HALF + segment * width;

			picture("pc\\echo\\hud_health", middle + x, top, middle + x + width, top + ARC_HEIGHT,
				ARC_WIDTH / 2 + x, 0.f, ARC_WIDTH / 2 + x + width, ARC_HEIGHT, segment < full ? color : 0x50A9CBDD);
		}
	}
}

/* "weapons\assault rifle\assault rifle": ASSAULT RIFLE */
static void weapon_name(long weapon_index, char *name, short size)
{
	char const *path = tag_get_name(weapon_get(weapon_index)->definition_index);
	char const *base = path ? strrchr(path, '\\') : NULL;
	short index;

	base = base ? base + 1 : path ? path : "";
	for (index = 0; index < size - 1 && base[index]; index++)
		name[index] = base[index] == '_' ? ' ' : base[index] >= 'a' && base[index] <= 'z' ? base[index] - 'a' + 'A' : base[index];
	name[index] = 0;
}

static void weapon_draw(long unit_index, struct unit_datum const *unit, real right, real bottom)
{
	long weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
	char text[32];
	real y = bottom - 62.f;
	short index;

	picture("pc\\echo\\hud_plate", right - 200.f, y - 70.f, right + 50.f, bottom + 24.f, 0.f, 0.f, 128.f, 64.f, 0xFFFFFFFF);
	if (weapon_index != NONE)
	{
		struct weapon_interface_state state;
		struct weapon_definition const *definition = weapon_definition_get(weapon_get(weapon_index)->definition_index);

		weapon_build_weapon_interface_state(weapon_index, &state);
		weapon_name(weapon_index, text, sizeof(text));
		words(right - 170.f, y - 1.f, right, y + 13.f, text, FALSE, MENU_PANEL_RIGHT, .74f, ECHO_HUD_LINE);
		bar(right - 150.f, y + 15.f, right, y + 16.f, ECHO_HUD_DIM);
		bar(right - 26.f, y + 15.f, right, y + 17.f, ECHO_HUD_AMBER);
		if (state.magazine_count > 0)
		{
			short loaded = state.magazines[0].rounds_loaded, reserve = state.magazines[0].rounds_remaining;
			short most = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_loaded_maximum;
			boolean low = most > 0 && loaded * 4 <= most;
			pixel32 color = loaded == 0 ? blink(ECHO_HUD_WARNING, 0x80FF5A3C) : low ? ECHO_HUD_AMBER : 0xFFF2FAFFUL;
			short shown = most > 90 ? 30 : most > 30 ? (most + 1) / 2 : most;

			sprintf(text, "%d", loaded);
			words(right - 130.f, y + 18.f, right - 46.f, y + 46.f, text, TRUE, MENU_PANEL_RIGHT, 1.55f, color);
			sprintf(text, "%d", reserve);
			words(right - 40.f, y + 26.f, right, y + 45.f, text, TRUE, MENU_PANEL_RIGHT, .86f,
				reserve ? ECHO_HUD_LINE : ECHO_HUD_WARNING);
			/* a mark for each round, or for each two or more of a big magazine */
			for (index = 0; index < shown; index++)
			{
				real step = MIN(150.f / shown, 9.f), x = right - step * (index + 1);

				bar(x + (step > 3.f ? 1.f : 0.f), y + 50.f, x + step, y + 56.f,
					index < (loaded * shown + most - 1) / most ? low ? ECHO_HUD_AMBER : ECHO_HUD_LINE : 0x38A9CBDD);
			}
		}
		else
		{
			/* (a battery: how much is left, and under it the heat) */
			real left = PIN(1.f - state.age, 0.f, 1.f), heat = PIN(state.heat, 0.f, 1.f);

			sprintf(text, "%d", (int)(left * 100.f + .5f));
			words(right - 130.f, y + 18.f, right - 22.f, y + 46.f, text, TRUE, MENU_PANEL_RIGHT, 1.55f,
				left <= .1f ? blink(ECHO_HUD_WARNING, 0x80FF5A3C) : 0xFFF2FAFFUL);
			words(right - 20.f, y + 26.f, right, y + 45.f, "%", TRUE, MENU_PANEL_RIGHT, .86f, ECHO_HUD_LINE);
			bar(right - 150.f, y + 50.f, right, y + 56.f, 0x38A9CBDD);
			bar(right - 150.f * heat, y + 50.f, right, y + 56.f,
				state.overheated ? blink(ECHO_HUD_WARNING, 0x80FF5A3C) : heat > .7f ? ECHO_HUD_AMBER : ECHO_HUD_LINE);
		}
	}
	/* the weapon on the back */
	for (index = 0; index < MAXIMUM_WEAPONS_PER_UNIT; index++)
	{
		long other = unit->unit.weapon_object_indices[index];

		if (other == NONE || other == weapon_index || index == unit->unit.current_weapon_index)
			continue;
		weapon_name(other, text, sizeof(text));
		words(right - 170.f, y - 16.f, right, y - 5.f, text, FALSE, MENU_PANEL_RIGHT, .60f, 0xD0A9CBDD);
		break;
	}
}

static void grenades_draw(struct unit_datum const *unit, real right, real top)
{
	static char const *const pictures[] = { "pc\\echo\\hud_frag", "pc\\echo\\hud_plasma" };
	short index;

	for (index = 0; index < NUMBEROF(pictures); index++)
	{
		boolean chosen = unit->unit.current_grenade_index == index;
		short count = unit->unit.grenade_counts[index];
		real x = right - (NUMBEROF(pictures) - index) * 42.f;
		pixel32 color = !count ? 0x40A9CBDD : chosen ? 0xFFF2FAFFUL : 0xD0A9CBDD;
		char text[8];

		picture(pictures[index], x, top, x + 18.f, top + 18.f, 0.f, 0.f, 32.f, 32.f, color);
		sprintf(text, "%d", count);
		words(x + 19.f, top + 1.f, x + 38.f, top + 17.f, text, TRUE, MENU_PANEL_LEFT, .82f, color);
		if (chosen && count)
			bar(x, top + 20.f, x + 34.f, top + 22.f, ECHO_HUD_AMBER);
	}
}

/* ---------- code */

boolean echo_hud_active(
	void)
{
	static unsigned long changes = (unsigned long)-1;
	static boolean chosen = FALSE;

	if (changes != config_changes())
	{
		changes = config_changes();
		chosen = !strcmp(config_string("display.hud"), "echo");
	}
	return chosen && local_player_count() == 1 && menu_panel_bitmap("pc\\echo\\hud_shield_frame", 0) != NULL;
}

void echo_hud_motion_sensor(
	short x,
	short y)
{
	echo_hud.sensor_x = x;
	echo_hud.sensor_y = y;
	echo_hud.sensor = TRUE;
}

void echo_hud_draw(
	struct player_datum *player)
{
	struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	real width = halo_screen_width(), right = width - 30.f, bottom = 480.f - 16.f;

	if (!unit)
		return;
	if (echo_hud.unit_index != player->unit_index)
	{
		echo_hud.unit_index = player->unit_index;
		echo_hud.shield = echo_hud.lost = 0.f;
		echo_hud.time = system_milliseconds();
	}
	/* the visor's edges */
	picture("pc\\echo\\hud_visor", 0.f, 0.f, 128.f, 480.f, 0.f, 0.f, 128.f, 512.f, 0x58BFE6F7);
	picture("pc\\echo\\hud_visor_right", width - 128.f, 0.f, width, 480.f, 0.f, 0.f, 128.f, 512.f, 0x58BFE6F7);
	unit_draw(unit, local_player_get_player_index(player->local_player_index), width * .5f);
	if (unit->object.parent_object_index == NONE)
	{
		weapon_draw(player->unit_index, unit, right, bottom);
		grenades_draw(unit, right, bottom - 106.f);
	}
	if (echo_hud.sensor)
	{
		real radius = hud_globals->defaults.motion_sensor_scale * 1.28f;

		picture("pc\\echo\\hud_tracker", echo_hud.sensor_x - radius, echo_hud.sensor_y - radius, echo_hud.sensor_x + radius,
			echo_hud.sensor_y + radius, 0.f, 0.f, 128.f, 128.f, 0xFFFFFFFF);
	}
	echo_hud.sensor = FALSE;
}
