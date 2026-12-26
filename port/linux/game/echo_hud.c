/*
ECHO_HUD.C

Echo Ops' HUD, seen from inside a helmet: the shield at the top with the
health in it, the grenades at the top left, the weapon in hand and its rounds
at the top right, and the motion sensor at the bottom left. Its shapes are
white pictures (tools/echo_ops/hud_theme.py draws them), which are colored
here, and the weapons' are weapon_schematic.c's.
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
#include "echo_tuning.h"
#include "weapon_schematic.h"
#include "smart_scope.h"

#include <math.h>
#include <string.h>
#include <stdio.h>

char const *config_string(char const *name);
int config_boolean(char const *name);
double config_real(char const *name);
unsigned long config_changes(void);
long halo_screen_width(void);
void draw_quad(rectangle2d *rectangle, pixel32 color);
long hud_unit_port_script_flags(void);
char *tag_get_name(long tag_index);

/* ---------- constants */

#define ECHO_HUD_BLUE ECHO_TUNING_COLOR(_echo_tune_hud_main, 0xFF)
#define ECHO_HUD_PALE ECHO_TUNING_COLOR(_echo_tune_hud_pale, 0xFF)
#define ECHO_HUD_HEALTH ECHO_TUNING_COLOR(_echo_tune_hud_health, 0xF0)
#define ECHO_HUD_OVERSHIELD ECHO_TUNING_COLOR(_echo_tune_hud_overshield, 0xF0)
#define ECHO_HUD_WARNING ECHO_TUNING_COLOR(_echo_tune_hud_warning, 0xFF)
#define ECHO_HUD_AMBER ECHO_TUNING_COLOR(_echo_tune_hud_amber, 0xFF)

enum
{
	/* the shield's pictures, in the menus' units, and from their middle to
	where the shield and the health end (hud_theme.py's) */
	BAR_WIDTH = 256,
	BAR_HEIGHT = 64,
	BAR_TOP = 24,
	SHIELD_HALF = 105,
	HEALTH_HALF = 65,

	/* the motion sensor */
	TRACKER_X = 95,
	TRACKER_FROM_BOTTOM = 95,
	TRACKER_RADIUS = 52,
	MAXIMUM_BLIPS = 192,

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

struct echo_hud_blip
{
	real x, y, size;
	pixel32 color;
	boolean objective;
	short level; /* -1 a floor below, 1 above */
};

/* ---------- globals */

extern struct hud_globals_definition *hud_globals;

static struct
{
	long unit_index;
	/* what the shield shows: a hit's loss stays for a moment, and goes */
	real shield, lost;
	unsigned long time, hit_time;
	boolean sensor;
	short blip_count, blip_level;
	struct echo_hud_blip blips[MAXIMUM_BLIPS];
	/* the settings */
	boolean chosen, aberration;
	real helmet, lines;
} echo_hud = { NONE };

/* ---------- drawing */

static pixel32 faded(pixel32 color, real by)
{
	return (color & 0x00FFFFFF) | (pixel32)((color >> 24) * by) << 24;
}

static void bitmap_part(struct bitmap_data *bitmap, real x0, real y0, real x1, real y1, real s0, real t0, real s1, real t1,
	pixel32 color)
{
	rectangle2d box, source;

	if (!bitmap || x1 <= x0 || y1 <= y0)
		return;
	set_rectangle2d(&box, (short)floor(x0 + .5f), (short)floor(y0 + .5f), (short)floor(x1 + .5f), (short)floor(y1 + .5f));
	set_rectangle2d(&source, (short)s0, (short)t0, (short)s1, (short)t1);
	draw_bitmap_part(bitmap, &box, &source, color);
}

/* the same with the glass's fringes: red towards the screen's middle and blue
away from it */
static void fringes(struct bitmap_data *bitmap, real x0, real y0, real x1, real y1, real s0, real t0, real s1, real t1,
	pixel32 color)
{
	real middle = halo_screen_width() * .5f, away = (x0 + x1) * .5f - middle;
	real side = away < -4.f ? -1.f : 1.f;

	if (!echo_hud.aberration)
		return;
	bitmap_part(bitmap, x0 - side, y0, x1 - side, y1, s0, t0, s1, t1, faded(0x00FF5028 | (color & 0xFF000000), .32f));
	bitmap_part(bitmap, x0 + side, y0, x1 + side, y1, s0, t0, s1, t1, faded(0x000090FF | (color & 0xFF000000), .60f));
}

static void through_glass(struct bitmap_data *bitmap, real x0, real y0, real x1, real y1, real s0, real t0, real s1, real t1,
	pixel32 color)
{
	fringes(bitmap, x0, y0, x1, y1, s0, t0, s1, t1, color);
	bitmap_part(bitmap, x0, y0, x1, y1, s0, t0, s1, t1, color);
}

static void bar(real x0, real y0, real x1, real y1, pixel32 color)
{
	rectangle2d box;

	set_rectangle2d(&box, (short)floor(x0 + .5f), (short)floor(y0 + .5f), (short)floor(x1 + .5f), (short)floor(y1 + .5f));
	if (box.x1 > box.x0 && box.y1 > box.y0)
		draw_quad(&box, color);
}

/* digits, '%' and 'm' (the picture's cells are 16 by 28), and where they end */
static real number(real x, real y, real height, char const *text, pixel32 color)
{
	struct bitmap_data *bitmap = menu_panel_bitmap("pc\\echo\\hud_digits", 0);
	real scale = height / 18.f;

	for (; *text; text++)
	{
		short cell = *text == '%' ? 10 : *text == 'm' ? 11 : *text == 'x' ? 12 : *text == '.' ? 13 : *text - '0';

		if (cell >= 0 && cell < 14)
			bitmap_part(bitmap, x, y - 5.f * scale, x + 16.f * scale, y + 23.f * scale, cell * 16.f, 0.f, cell * 16.f + 16.f,
				28.f, color);
		x += (*text == '.' ? 6.f : 14.f) * scale;
	}
	return x;
}

static pixel32 blink(pixel32 color, pixel32 other)
{
	return system_milliseconds() / 160 % 2 ? color : other;
}

/* ---------- what is shown */

static void helmet_draw(real width)
{
	struct bitmap_data *edge = menu_panel_bitmap("pc\\echo\\hud_helmet", 0);
	struct bitmap_data *lines = menu_panel_bitmap("pc\\echo\\hud_lines", 0);
	real middle = (real)floor(width * .5f);
	pixel32 dark = faded(0xFFFFFFFF, echo_hud.helmet), blue = faded(ECHO_HUD_BLUE, echo_hud.lines);

	/* (the right half is the left's, turned over) */
	bitmap_part(edge, 0.f, 0.f, middle, 480.f, 0.f, 0.f, 512.f, 512.f, dark);
	bitmap_part(edge, middle, 0.f, width, 480.f, 512.f, 0.f, 0.f, 512.f, dark);
	if (echo_hud.lines <= 0.f)
		return;
	/* (its fringes stop at the middle, where the halves meet) */
	fringes(lines, 0.f, 0.f, middle * .75f, 480.f, 0.f, 0.f, 384.f, 512.f, faded(ECHO_HUD_BLUE, .72f));
	fringes(lines, width - middle * .75f, 0.f, width, 480.f, 384.f, 0.f, 0.f, 512.f, faded(ECHO_HUD_BLUE, .72f));
	bitmap_part(lines, 0.f, 0.f, middle, 480.f, 0.f, 0.f, 512.f, 512.f, faded(ECHO_HUD_BLUE, .72f));
	bitmap_part(lines, middle, 0.f, width, 480.f, 512.f, 0.f, 0.f, 512.f, faded(ECHO_HUD_BLUE, .72f));
}

/* a part of one of the shield's pictures, from one place to another */
static void across(char const *name, real middle, real from, real to, boolean glass, pixel32 color)
{
	struct bitmap_data *bitmap = menu_panel_bitmap(name, 0);

	from = (real)floor(from + .5f);
	to = (real)floor(to + .5f);
	(glass ? through_glass : bitmap_part)(bitmap, middle + from, BAR_TOP, middle + to, BAR_TOP + BAR_HEIGHT,
		BAR_WIDTH / 2 + from, 0.f, BAR_WIDTH / 2 + to, BAR_HEIGHT, color);
}

static void unit_draw(struct unit_datum const *unit, long player_index, real middle)
{
	long flags = hud_unit_port_script_flags();
	unsigned long now = system_milliseconds();
	real seconds = MIN((now - echo_hud.time) * .001f, .25f);
	real shield = MAX(unit->object.shield_vitality, 0.f), health = PIN(unit->object.body_vitality, 0.f, 1.f);
	real part = MIN(shield, 1.f);
	boolean has_shield = game_engine_has_shield(player_index) && !TEST_FLAG(flags, _shield_hidden_bit);
	boolean has_health = !TEST_FLAG(flags, _health_hidden_bit);
	boolean low = has_shield && (shield < .25f || TEST_FLAG(flags, _shield_blinks_bit));

	echo_hud.time = now;
	if (shield < echo_hud.shield - .001f)
		echo_hud.hit_time = now;
	echo_hud.shield = shield;
	if (echo_hud.lost < part)
		echo_hud.lost = part;
	else if (now - echo_hud.hit_time > 350)
		echo_hud.lost = MAX(part, echo_hud.lost - seconds * .9f);
	if (!has_shield && !has_health)
		return;

	across("pc\\echo\\hud_shield_back", middle, -BAR_WIDTH / 2, BAR_WIDTH / 2, FALSE, 0xFFFFFFFF);
	if (has_shield)
	{
		if (echo_hud.lost > part)
			across("pc\\echo\\hud_shield_fill", middle, -SHIELD_HALF + 2 * SHIELD_HALF * part,
				-SHIELD_HALF + 2 * SHIELD_HALF * echo_hud.lost, FALSE, 0xE0FFFFFF);
		if (part > 0.f)
			across("pc\\echo\\hud_shield_fill", middle, -SHIELD_HALF, -SHIELD_HALF + 2 * SHIELD_HALF * part, FALSE,
				low ? ECHO_HUD_WARNING : ECHO_HUD_BLUE);
		if (shield > 1.f)
			across("pc\\echo\\hud_shield_fill", middle, -SHIELD_HALF,
				-SHIELD_HALF + SHIELD_HALF * MIN(shield - 1.f, 2.f), FALSE, ECHO_HUD_OVERSHIELD);
	}
	if (has_health && health > 0.f)
		across("pc\\echo\\hud_health_fill", middle, -HEALTH_HALF, -HEALTH_HALF + 2 * HEALTH_HALF * health, FALSE,
			health <= .25f || TEST_FLAG(flags, _health_blinks_bit) ? blink(ECHO_HUD_WARNING, 0x80FF5430) :
			health <= .5f ? ECHO_HUD_AMBER : ECHO_HUD_HEALTH);
	across("pc\\echo\\hud_shield_frame", middle, -BAR_WIDTH / 2, BAR_WIDTH / 2, TRUE,
		low ? blink(ECHO_HUD_WARNING, 0x90FF5430) : ECHO_HUD_PALE);
	if (echo_hud.lines > 0.f)
		bitmap_part(menu_panel_bitmap("pc\\echo\\hud_text", 0), middle - 80.f, 58.f, middle + 80.f, 68.f, 0.f, 0.f, 256.f,
			16.f, faded(ECHO_HUD_BLUE, echo_hud.lines * .7f));
}

/* a weapon's drawing, as large as it can be in a box and up against its right
side; its left side */
static real schematic_draw(long weapon_index, real right, real middle, real width, real height, pixel32 color, boolean large)
{
	rectangle2d part;
	struct bitmap_data *bitmap = weapon_schematic(weapon_index, !large, &part);
	real scale;

	if (!bitmap || part.x1 <= part.x0 || part.y1 <= 0)
		return right;
	scale = MIN(width / (part.x1 - part.x0), height / part.y1);
	width = (part.x1 - part.x0) * scale;
	height = part.y1 * scale;
	(large ? through_glass : bitmap_part)(bitmap, right - width, middle - height * .5f, right, middle + height * .5f, part.x0, 0.f,
		part.x1, part.y1, color);
	return right - width;
}

/* (the magazine of a weapon with a battery holds no rounds) */
static boolean has_rounds(long weapon_index, struct weapon_interface_state const *state)
{
	struct weapon_definition const *definition = weapon_definition_get(weapon_get(weapon_index)->definition_index);
	struct weapon_magazine_definition const *magazine;

	if (state->magazine_count <= 0 || definition->weapon.magazines.count <= 0)
		return FALSE;
	magazine = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition);
	return magazine->rounds_loaded_maximum > 0;
}

/* what a weapon has besides what is loaded: rounds, or its battery */
static pixel32 reserve(long weapon_index, struct weapon_interface_state *state, char *text)
{
	weapon_build_weapon_interface_state(weapon_index, state);
	if (has_rounds(weapon_index, state))
	{
		sprintf(text, "%d", state->magazines[0].rounds_remaining);
		return state->magazines[0].rounds_remaining ? ECHO_HUD_PALE : ECHO_HUD_WARNING;
	}
	{
		long left = (long)(PIN(1.f - state->age, 0.f, 1.f) * 100.f + .5f);

		sprintf(text, "%ld%%", left);
		return left <= 10 ? ECHO_HUD_WARNING : ECHO_HUD_PALE;
	}
}

/* the rounds in the weapon: a mark for each, in rows, as a battery's heat is a
bar */
static void rounds_draw(long weapon_index, struct weapon_interface_state const *state, real right, real top)
{
	struct weapon_definition const *definition = weapon_definition_get(weapon_get(weapon_index)->definition_index);
	short most, loaded, rows, row, across_row, index;
	real step, height;
	boolean low;

	if (!has_rounds(weapon_index, state))
	{
		real heat = PIN(state->heat, 0.f, 1.f);

		bar(right - 62.f, top, right, top + 4.f, faded(ECHO_HUD_BLUE, .22f));
		bar(right - 62.f, top, right - 62.f + 62.f * heat, top + 4.f,
			state->overheated ? blink(ECHO_HUD_WARNING, 0x80FF5430) : heat > .7f ? ECHO_HUD_AMBER : ECHO_HUD_BLUE);
		return;
	}
	most = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0, struct weapon_magazine_definition)->rounds_loaded_maximum;
	loaded = state->magazines[0].rounds_loaded;
	if (most <= 0)
		return;
	low = loaded * 4 <= most;
	/* (one mark for each two or more of a magazine of hundreds) */
	if (most > 120)
	{
		loaded = (short)((loaded * 60L + most - 1) / most);
		most = 60;
	}
	rows = most > 80 ? 4 : most > 40 ? 3 : most > 8 ? 2 : 1;
	across_row = (most + rows - 1) / rows;
	step = PIN((real)floor(66.f / across_row), 3.f, 8.f);
	height = rows > 2 ? 4.f : 6.f;
	/* (the last are the first to go: the marks empty from the left) */
	for (index = 0; index < most; index++)
	{
		real x;

		row = index / across_row;
		x = right - step * (index % across_row + 1);
		bar(x, top + row * (height + 1.f), x + step - 1.f, top + row * (height + 1.f) + height,
			index >= loaded ? faded(ECHO_HUD_BLUE, .20f) : low ? ECHO_HUD_AMBER : faded(ECHO_HUD_BLUE, .92f));
	}
	if (!state->magazines[0].rounds_loaded)
		bar(right - step * across_row, top + rows * (height + 1.f) + 1.f, right, top + rows * (height + 1.f) + 3.f,
			blink(ECHO_HUD_WARNING, 0x40FF5430));
}

static void weapon_draw(long unit_index, struct unit_datum const *unit, real right)
{
	long weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
	struct weapon_interface_state state;
	char text[32];
	pixel32 color;
	short index;

	bitmap_part(menu_panel_bitmap("pc\\echo\\hud_shade", 0), right - 175.f, 2.f, right + 25.f, 108.f, 0.f, 0.f, 128.f, 64.f,
		0xFFFFFFFF);
	if (weapon_index != NONE)
	{
		color = reserve(weapon_index, &state, text);
		schematic_draw(weapon_index, right - 46.f, 58.f, 92.f, 32.f, ECHO_HUD_PALE, TRUE);
		number(right - 40.f, 52.f, 12.f, text, color);
		rounds_draw(weapon_index, &state, right - 48.f, 78.f);
	}
	/* the weapon on the back */
	for (index = 0; index < MAXIMUM_WEAPONS_PER_UNIT; index++)
	{
		long other = unit->unit.weapon_object_indices[index];

		if (other == NONE || other == weapon_index || index == unit->unit.current_weapon_index)
			continue;
		color = reserve(other, &state, text);
		schematic_draw(other, right - 28.f, 30.f, 50.f, 18.f, faded(ECHO_HUD_PALE, .80f), FALSE);
		number(right - 24.f, 26.f, 8.f, text, faded(color, .75f));
		break;
	}
}

static void grenades_draw(struct unit_datum const *unit, real left)
{
	static char const *const pictures[] = { "pc\\echo\\hud_frag", "pc\\echo\\hud_plasma" };
	short index;
	char text[8];

	bitmap_part(menu_panel_bitmap("pc\\echo\\hud_shade", 0), left - 52.f, 22.f, left + 92.f, 92.f, 0.f, 0.f, 128.f, 64.f,
		0xC0FFFFFF);
	for (index = 0; index < NUMBEROF(pictures); index++)
	{
		struct bitmap_data *bitmap = menu_panel_bitmap(pictures[index], 0);
		short count = unit->unit.grenade_counts[index];

		sprintf(text, "%d", count);
		if (unit->unit.current_grenade_index == index)
		{
			pixel32 color = count ? ECHO_HUD_PALE : faded(ECHO_HUD_PALE, .4f);

			through_glass(bitmap, left + 10.f, 45.f, left + 30.f, 65.f, 0.f, 0.f, 32.f, 32.f, color);
			number(left + 33.f, 50.f, 12.f, text, color);
			through_glass(menu_panel_bitmap("pc\\echo\\hud_shelf", 0), left - 4.f, 46.f, left + 60.f, 78.f, 0.f, 0.f, 64.f, 32.f,
				count ? ECHO_HUD_BLUE : faded(ECHO_HUD_BLUE, .45f));
		}
		else if (count)
		{
			bitmap_part(bitmap, left - 28.f, 52.f, left - 14.f, 66.f, 0.f, 0.f, 32.f, 32.f, faded(ECHO_HUD_PALE, .62f));
			number(left - 13.f, 56.f, 8.f, text, faded(ECHO_HUD_PALE, .70f));
		}
	}
}

static void tracker_draw(void)
{
	struct bitmap_data *dot = menu_panel_bitmap("pc\\echo\\hud_blip", 0);
	real x = TRACKER_X, y = 480.f - TRACKER_FROM_BOTTOM;
	char text[16];
	short index;

	through_glass(menu_panel_bitmap("pc\\echo\\hud_tracker", 0), x - 64.f, y - 64.f, x + 64.f, y + 64.f, 0.f, 0.f, 128.f, 128.f,
		0xF0FFFFFF);
	for (index = 0; index < echo_hud.blip_count; index++)
	{
		struct echo_hud_blip const *blip = &echo_hud.blips[index];
		real bx = x + blip->x * (TRACKER_RADIUS - 3.f), by = y + blip->y * (TRACKER_RADIUS - 3.f);

		bitmap_part(dot, bx - blip->size, by - blip->size, bx + blip->size, by + blip->size, 0.f, 0.f, 16.f, 16.f, blip->color);
		/* (a mark over one that is a floor up) */
		if (blip->level > 0)
			bitmap_part(menu_panel_bitmap("pc\\echo\\hud_blip_up", 0), bx - 4.f, by - blip->size - 6.5f, bx + 4.f, by - blip->size + 1.5f,
				0.f, 0.f, 16.f, 16.f, blip->color);
		if (blip->objective)
			bar(bx - 1.f, by - blip->size - 2.f, bx + 1.f, by + blip->size + 2.f, blip->color);
	}
	/* (how far its edge is: a world unit is ten feet) */
	sprintf(text, "%dm", (int)(hud_globals->defaults.motion_sensor_range * 3.048f + .5f));
	number(x - TRACKER_RADIUS - 2.f, y + TRACKER_RADIUS - 5.f, 7.f, text, faded(ECHO_HUD_PALE, .8f));
}

/* the smart scope's lines, which come in from the sides */
static void scope_draw(short local_player_index, real middle)
{
	struct bitmap_data *half = menu_panel_bitmap("pc\\echo\\hud_scope", 0);
	real amount = smart_scope_amount(local_player_index), away;
	pixel32 color;
	char text[16];

	if (amount <= 0.f)
		return;
	away = (1.f - amount) * 26.f;
	color = faded(ECHO_HUD_BLUE, amount * .85f);
	fringes(half, middle - 128.f - away, 176.f, middle - away, 304.f, 0.f, 0.f, 128.f, 128.f, color);
	fringes(half, middle + away, 176.f, middle + 128.f + away, 304.f, 128.f, 0.f, 0.f, 128.f, color);
	bitmap_part(half, middle - 128.f - away, 176.f, middle - away, 304.f, 0.f, 0.f, 128.f, 128.f, color);
	bitmap_part(half, middle + away, 176.f, middle + 128.f + away, 304.f, 128.f, 0.f, 0.f, 128.f, color);
	sprintf(text, "%.1fx", SMART_SCOPE_MAGNIFICATION);
	number(middle + 84.f + away, 290.f, 7.f, text, faded(ECHO_HUD_PALE, amount * .8f));
}

/* ---------- code */

boolean echo_hud_active(
	void)
{
	static unsigned long changes = (unsigned long)-1;

	if (changes != config_changes())
	{
		changes = config_changes();
		echo_hud.chosen = !strcmp(config_string("display.hud"), "echo");
		echo_hud.helmet = (real)PIN(config_real("display.hud_helmet_opacity"), 0., 1.);
		echo_hud.lines = (real)PIN(config_real("display.hud_line_opacity"), 0., 1.);
		echo_hud.aberration = config_boolean("display.hud_aberration") != 0;
	}
	return echo_hud.chosen && local_player_count() == 1 && menu_panel_bitmap("pc\\echo\\hud_shield_frame", 0) != NULL;
}

void echo_hud_motion_sensor(
	void)
{
	echo_hud.sensor = TRUE;
	echo_hud.blip_count = 0;
}

void echo_hud_blip(
	real x,
	real y,
	real size,
	real fade,
	real_rgb_color const *color,
	boolean objective,
	boolean own)
{
	struct echo_hud_blip *blip = &echo_hud.blips[echo_hud.blip_count];
	real_rgb_color tinted;

	if (echo_hud.blip_count == MAXIMUM_BLIPS || fade <= .02f)
		return;
	echo_hud.blip_count++;
	blip->x = x;
	blip->y = y;
	blip->size = PIN(3.f + size * .5f, 3.f, 8.f);
	blip->objective = objective;
	{
		/* (the player's own is blue, and one below is darker) */
		static real_rgb_color const self = { .45f, .75f, 1.f };
		real shade = !own && echo_hud.blip_level < 0 ? .42f : 1.f;

		if (own)
			color = &self;
		tinted.red = color->red * shade;
		tinted.green = color->green * shade;
		tinted.blue = color->blue * shade;
		color = &tinted;
	}
	blip->level = own ? 0 : echo_hud.blip_level;
	blip->color = (pixel32)(PIN(fade, 0.f, 1.f) * 255.f) << 24 | (pixel32)(PIN(color->red, 0.f, 1.f) * 255.f) << 16 |
		(pixel32)(PIN(color->green, 0.f, 1.f) * 255.f) << 8 | (pixel32)(PIN(color->blue, 0.f, 1.f) * 255.f);
}

void echo_hud_blip_height(
	long unit_index,
	short local_player_index)
{
	struct unit_datum const *unit = unit_try_and_get(unit_index);
	long player_index = unit ? local_player_get_player_index(local_player_index) : NONE;
	struct unit_datum const *own = player_index != NONE ? unit_try_and_get(player_get(player_index)->unit_index) : NULL;

	echo_hud.blip_level = 0;
	if (own)
	{
		real up = unit->object.bounding_sphere_center.z - own->object.bounding_sphere_center.z;

		/* (about a floor: three meters) */
		echo_hud.blip_level = up > 1.f ? 1 : up < -1.f ? -1 : 0;
	}
}

void echo_hud_draw(
	struct player_datum *player)
{
	struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	real width = halo_screen_width();

	if (!unit)
		return;
	if (echo_hud.unit_index != player->unit_index)
	{
		echo_hud.unit_index = player->unit_index;
		echo_hud.shield = echo_hud.lost = 0.f;
		echo_hud.time = system_milliseconds();
	}
	if (echo_hud.helmet > 0.f || echo_hud.lines > 0.f)
		helmet_draw(width);
	scope_draw(player->local_player_index, (real)floor(width * .5f));
	if (echo_hud.sensor)
		tracker_draw();
	echo_hud.sensor = FALSE;
	unit_draw(unit, local_player_get_player_index(player->local_player_index), (real)floor(width * .5f));
	if (unit->object.parent_object_index == NONE)
	{
		weapon_draw(player->unit_index, unit, width - 34.f);
		grenades_draw(unit, 100.f);
	}
}
